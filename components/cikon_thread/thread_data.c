#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/semphr.h"

#include "esp_openthread.h"
#include "esp_openthread_lock.h"
#include "openthread/border_agent.h"
#include "openthread/border_routing.h" // IWYU pragma: keep
#include "openthread/dataset.h"
#include "openthread/ip6.h"
#include "openthread/link.h"
#include "openthread/message.h" // IWYU pragma: keep
#include "openthread/netdata.h"
#include "openthread/platform/radio.h"
#include "openthread/srp_client.h" // IWYU pragma: keep
#include "openthread/srp_server.h" // IWYU pragma: keep
#include "openthread/thread.h"

#include "thread_data.h"

static thread_data_t s_data = {.tx_power = THREAD_DATA_DBM_INVALID};

static bool s_data_valid = false;
static SemaphoreHandle_t s_data_mutex = NULL;

// What the address is for - OpenThread only tells where it came from ("thread" for most of them)
static const char *thread_data_address_type(const otNetifAddress *addr) {
    const uint8_t *bytes = addr->mAddress.mFields.m8;

    // fe80::/10
    if (bytes[0] == 0xfe && (bytes[1] & 0xc0) == 0x80) {
        return "link-local";
    }

    // RLOC and ALOC end with 0000:00ff:fe00:<locator>, anycast locators from 0xfc00 up
    static const uint8_t locator_iid[] = {0x00, 0x00, 0x00, 0xff, 0xfe, 0x00};
    if (memcmp(&bytes[8], locator_iid, sizeof(locator_iid)) == 0) {
        return bytes[14] >= 0xfc ? "aloc" : "rloc";
    }

    if (addr->mMeshLocal) {
        return "ml-eid";
    }

    if (addr->mAddressOrigin == OT_ADDRESS_ORIGIN_SLAAC) {
        return "omr";
    }

    return NULL;
}

// The entry of the network data whose on-mesh prefix the address is in: the prefix and the border
// router that publishes it
static bool thread_data_on_mesh_prefix(otInstance *instance, const otIp6Address *address,
                                       otBorderRouterConfig *config) {
    otNetworkDataIterator iterator = OT_NETWORK_DATA_ITERATOR_INIT;
    while (otNetDataGetNextOnMeshPrefix(instance, &iterator, config) == OT_ERROR_NONE) {
        if (otIp6PrefixMatch(&config->mPrefix.mPrefix, address) >= config->mPrefix.mLength) {
            return true;
        }
    }
    return false;
}

// Only copying under the OpenThread lock - formatting happens without it
void thread_data_update(void) {
    // Called from one task only, so the mutex is created here without a race - the readers see
    // NULL until then
    if (s_data_mutex == NULL) {
        s_data_mutex = xSemaphoreCreateMutex();
        if (s_data_mutex == NULL) {
            return;
        }
    }

    // Other tasks read the data - never while it's half written. The mutex comes first so the data
    // is filled in place, without a second buffer
    xSemaphoreTake(s_data_mutex, portMAX_DELAY);

    // The lock is not ready until the OpenThread stack has started. A busy one skips this refresh
    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(100))) {
        xSemaphoreGive(s_data_mutex);
        return;
    }

    otInstance *instance = esp_openthread_get_instance();

    otOperationalDatasetTlvs dataset;
    s_data.has_dataset = otDatasetGetActiveTlvs(instance, &dataset) == OT_ERROR_NONE;

    s_data.role = otThreadGetDeviceRole(instance);
    strlcpy(s_data.network, otThreadGetNetworkName(instance), sizeof(s_data.network));
    s_data.channel = otLinkGetChannel(instance);
    s_data.panid = otLinkGetPanId(instance);
    memcpy(s_data.ext_panid, otThreadGetExtendedPanId(instance)->m8, sizeof(s_data.ext_panid));
    s_data.partition_id = otThreadGetPartitionId(instance);
    otExtAddress eui64;
    otLinkGetFactoryAssignedIeeeEui64(instance, &eui64);
    memcpy(s_data.eui64, eui64.m8, sizeof(s_data.eui64));

    if (s_data.tx_power == THREAD_DATA_DBM_INVALID &&
        otPlatRadioGetTransmitPower(instance, &s_data.tx_power) != OT_ERROR_NONE) {
        s_data.tx_power = THREAD_DATA_DBM_INVALID;
    }

#if CONFIG_OPENTHREAD_BORDER_AGENT_ENABLE
    otBorderAgentId ba_id;
    s_data.has_ba_id = otBorderAgentGetId(instance, &ba_id) == OT_ERROR_NONE;
    if (s_data.has_ba_id) {
        memcpy(s_data.ba_id, ba_id.mId, sizeof(s_data.ba_id));
    }
#endif
    s_data.omr_length = 0;
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    otIp6Prefix omr;
    otIp6Prefix own;
    otRoutePreference preference;
    if (otBorderRoutingGetFavoredOmrPrefix(instance, &omr, &preference) == OT_ERROR_NONE) {
        memcpy(s_data.omr.bytes, omr.mPrefix.mFields.m8, sizeof(s_data.omr.bytes));
        s_data.omr_length = omr.mLength;
    }
    s_data.omr_own = s_data.omr_length != 0 &&
                     otBorderRoutingGetOmrPrefix(instance, &own) == OT_ERROR_NONE &&
                     otIp6ArePrefixesEqual(&own, &omr);
#endif

    s_data.addresses_num = 0;
    s_data.br_rloc16 = THREAD_DATA_RLOC16_INVALID;
    bool omr_seen = false;
    for (const otNetifAddress *addr = otIp6GetUnicastAddresses(instance);
         addr && s_data.addresses_num < THREAD_DATA_MAX_ADDRESSES; addr = addr->mNext) {
        memcpy(s_data.addresses[s_data.addresses_num].bytes, addr->mAddress.mFields.m8,
               sizeof(s_data.addresses[0].bytes));
        const char *type = thread_data_address_type(addr);
        s_data.address_types[s_data.addresses_num] = type;
        s_data.addresses_num++;

        if (!omr_seen && type && strcmp(type, "omr") == 0) {
            omr_seen = true;
            otBorderRouterConfig config;
            if (thread_data_on_mesh_prefix(instance, &addr->mAddress, &config)) {
                s_data.br_rloc16 = config.mRloc16;
                // A border router's routing stops when its uplink goes down and then gives no
                // favored prefix, while the network still uses another border router's
                if (s_data.omr_length == 0) {
                    memcpy(s_data.omr.bytes, config.mPrefix.mPrefix.mFields.m8,
                           sizeof(s_data.omr.bytes));
                    s_data.omr_length = config.mPrefix.mLength;
                }
            }
        }
    }

#if CONFIG_THREAD_TELE_COUNTERS
    const otMacCounters *mac = otLinkGetCounters(instance);
    s_data.mac.tx_total = mac->mTxTotal;
    s_data.mac.tx_retry = mac->mTxRetry;
    s_data.mac.tx_err_cca = mac->mTxErrCca;
    s_data.mac.tx_err_busy = mac->mTxErrBusyChannel;
    s_data.mac.tx_max_retry = mac->mTxDirectMaxRetryExpiry;
    s_data.mac.rx_total = mac->mRxTotal;
    s_data.mac.rx_err_fcs = mac->mRxErrFcs;
    s_data.mac.cca_fail = otLinkGetCcaFailureRate(instance);

    const otMleCounters *mle = otThreadGetMleCounters(instance);
    s_data.mle.detached = mle->mDetachedRole;
    s_data.mle.child = mle->mChildRole;
    s_data.mle.router = mle->mRouterRole;
    s_data.mle.leader = mle->mLeaderRole;
    s_data.mle.attach_attempts = mle->mAttachAttempts;
    s_data.mle.partition_changes = mle->mPartitionIdChanges;
    s_data.mle.parent_changes = mle->mParentChanges;

    const otIpCounters *ip = otThreadGetIp6Counters(instance);
    s_data.ip.tx_ok = ip->mTxSuccess;
    s_data.ip.tx_fail = ip->mTxFailure;
    s_data.ip.rx_ok = ip->mRxSuccess;
    s_data.ip.rx_fail = ip->mRxFailure;

    otBufferInfo buffer_info;
    otMessageGetBufferInfo(instance, &buffer_info);
    s_data.buffers.total = buffer_info.mTotalBuffers;
    s_data.buffers.free = buffer_info.mFreeBuffers;
    s_data.buffers.max_used = buffer_info.mMaxUsedBuffers;
    s_data.buffers.send = buffer_info.m6loSendQueue.mNumBuffers;
    s_data.buffers.reassembly = buffer_info.m6loReassemblyQueue.mNumBuffers;

    // Fails on a device that has no parent (a router, a leader, or not attached)
    if (otThreadGetParentAverageRssi(instance, &s_data.parent_rssi) != OT_ERROR_NONE) {
        s_data.parent_rssi = THREAD_DATA_DBM_INVALID;
    }
#endif

#if !CONFIG_OPENTHREAD_BORDER_ROUTER
#if CONFIG_OPENTHREAD_SRP_CLIENT
    s_data.srp.running = otSrpClientIsRunning(instance);
    s_data.srp.state = otSrpClientGetHostInfo(instance)->mState;
    memcpy(s_data.srp.server.bytes, otSrpClientGetServerAddress(instance)->mAddress.mFields.m8,
           sizeof(s_data.srp.server.bytes));
    const otSrpClientService *service = otSrpClientGetServices(instance);
    s_data.srp.service = service ? service->mName : NULL;
    s_data.srp.service_port = service ? service->mPort : 0;
#endif

    s_data.nat64_length = 0;
    otNetworkDataIterator route_it = OT_NETWORK_DATA_ITERATOR_INIT;
    otExternalRouteConfig route;
    while (otNetDataGetNextRoute(instance, &route_it, &route) == OT_ERROR_NONE) {
        if (route.mNat64) {
            memcpy(s_data.nat64.bytes, route.mPrefix.mPrefix.mFields.m8,
                   sizeof(s_data.nat64.bytes));
            s_data.nat64_length = route.mPrefix.mLength;
            break;
        }
    }
#endif

#if CONFIG_OPENTHREAD_BORDER_ROUTER
#if CONFIG_THREAD_TELE_COUNTERS
    const otBorderRoutingCounters *br = otIp6GetBorderRoutingCounters(instance);
    s_data.br.in_pkts = br->mInboundUnicast.mPackets;
    s_data.br.in_bytes = br->mInboundUnicast.mBytes;
    s_data.br.out_pkts = br->mOutboundUnicast.mPackets;
    s_data.br.out_bytes = br->mOutboundUnicast.mBytes;
    s_data.br.ra_rx = br->mRaRx;
    s_data.br.ra_tx = br->mRaTxSuccess;
    s_data.br.ra_tx_fail = br->mRaTxFailure;
    s_data.br.rs_rx = br->mRsRx;
    s_data.br.rs_tx = br->mRsTxSuccess;
    s_data.br.rs_tx_fail = br->mRsTxFailure;
    s_data.br.state = otBorderRoutingGetState(instance);
    s_data.br.srp = otSrpServerGetState(instance);

    s_data.br.routers = 0;
    otBorderRoutingPrefixTableIterator router_it;
    otBorderRoutingRouterEntry router;
    otBorderRoutingPrefixTableInitIterator(instance, &router_it);
    while (otBorderRoutingGetNextRouterEntry(instance, &router_it, &router) == OT_ERROR_NONE) {
        if (!router.mIsLocalDevice && s_data.br.routers < UINT8_MAX) {
            s_data.br.routers++;
        }
    }
#endif

    // Devices registered on the BR's SRP server, by the name they announce themselves with
    s_data.devices_num = 0;
    const otSrpServerHost *host = NULL;
    while ((host = otSrpServerGetNextHost(instance, host)) != NULL &&
           s_data.devices_num < THREAD_DATA_MAX_DEVICES) {
        if (otSrpServerHostIsDeleted(host)) {
            continue;
        }

        uint8_t i = s_data.devices_num++;
        memset(&s_data.devices[i], 0, sizeof(s_data.devices[i]));

        // "h2dev.default.service.arpa." - the device name is the first label
        const char *full_name = otSrpServerHostGetFullName(host);
        snprintf(s_data.devices[i].name, sizeof(s_data.devices[i].name), "%.*s",
                 (int)strcspn(full_name, "."), full_name);

        uint8_t addresses_num = 0;
        const otIp6Address *addresses = otSrpServerHostGetAddresses(host, &addresses_num);
        if (addresses_num > 0) {
            memcpy(s_data.devices[i].ip.bytes, addresses[0].mFields.m8,
                   sizeof(s_data.devices[i].ip.bytes));
        }
    }
#endif

    esp_openthread_lock_release();

    s_data_valid = true;
    xSemaphoreGive(s_data_mutex);
}

const thread_data_t *thread_data_lock(void) {
    if (s_data_mutex == NULL || xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return NULL;
    }

    if (!s_data_valid) {
        xSemaphoreGive(s_data_mutex);
        return NULL;
    }

    return &s_data;
}

void thread_data_unlock(void) { xSemaphoreGive(s_data_mutex); }

bool thread_data_get_ip(ipv6_address_t *out) {
    const thread_data_t *data = thread_data_lock();
    if (data == NULL) {
        return false;
    }

    // OMR is the address routed onto the LAN, the mesh-local EID is the fallback
    const ipv6_address_t *ip = NULL;
    for (uint8_t i = 0; i < data->addresses_num; i++) {
        const char *type = data->address_types[i];
        if (type && strcmp(type, "omr") == 0) {
            ip = &data->addresses[i];
            break;
        }
        if (type && strcmp(type, "ml-eid") == 0 && !ip) {
            ip = &data->addresses[i];
        }
    }

    if (ip) {
        *out = *ip;
    }

    thread_data_unlock();
    return ip != NULL;
}

#if !CONFIG_OPENTHREAD_BORDER_ROUTER && CONFIG_OPENTHREAD_SRP_CLIENT
const char *thread_data_srp_state_text(const thread_data_t *data) {
    static const char *const states[] = {"registering", "registering", "refreshing", "refreshing",
                                         "removing",    "removing",    "registered", "removed"};
    if (!data->srp.running) {
        return "off";
    }
    return data->srp.state < sizeof(states) / sizeof(states[0]) ? states[data->srp.state] : "";
}
#endif
