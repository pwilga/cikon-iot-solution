#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "openthread/border_agent.h"
#include "openthread/border_routing.h" // IWYU pragma: keep
#include "openthread/ip6.h"
#include "openthread/platform/radio.h"
#include "openthread/srp_server.h" // IWYU pragma: keep
#include "openthread/thread.h"

#include "thread_commissioner.h" // IWYU pragma: keep
#include "thread_data.h"
#include "thread_scan.h"
#include "thread_tele.h"

#define TAG "cikon:thread:tele"

static void thread_tele_hex_appender(cJSON *json, const char *key, const uint8_t *bytes,
                                     size_t len) {
    char hex[2 * OT_BORDER_AGENT_ID_LENGTH + 1];
    for (size_t i = 0; i < len && i < OT_BORDER_AGENT_ID_LENGTH; i++) {
        snprintf(&hex[2 * i], 3, "%02x", bytes[i]);
    }
    cJSON_AddStringToObject(json, key, hex);
}

#if CONFIG_THREAD_TELE_COUNTERS
#if CONFIG_OPENTHREAD_BORDER_ROUTER
static const char *thread_tele_routing_state(otBorderRoutingState state) {
    switch (state) {
    case OT_BORDER_ROUTING_STATE_UNINITIALIZED:
        return "uninitialized";
    case OT_BORDER_ROUTING_STATE_DISABLED:
        return "disabled";
    case OT_BORDER_ROUTING_STATE_STOPPED:
        return "stopped";
    case OT_BORDER_ROUTING_STATE_RUNNING:
        return "running";
    }
    return "unknown";
}

static const char *thread_tele_srp_state(otSrpServerState state) {
    switch (state) {
    case OT_SRP_SERVER_STATE_DISABLED:
        return "disabled";
    case OT_SRP_SERVER_STATE_RUNNING:
        return "running";
    case OT_SRP_SERVER_STATE_STOPPED:
        return "stopped";
    }
    return "unknown";
}
#endif
#endif // CONFIG_THREAD_TELE_COUNTERS

void thread_tele_appender(const char *tele_id, cJSON *json_root) {
    const thread_data_t *data = thread_data_lock();
    if (data == NULL) {
        return;
    }

    // No network: only the result of the last scan
    if (!data->has_dataset) {
        thread_data_unlock();
        thread_scan_tele(cJSON_AddObjectToObject(json_root, tele_id));
        return;
    }

    cJSON *thread = cJSON_AddObjectToObject(json_root, tele_id);
    char buf[OT_IP6_PREFIX_STRING_SIZE];

    cJSON_AddStringToObject(thread, "role", otThreadDeviceRoleToString((otDeviceRole)data->role));
    cJSON_AddStringToObject(thread, "network", data->network);
    cJSON_AddNumberToObject(thread, "channel", data->channel);

    if (data->tx_power != THREAD_DATA_DBM_INVALID) {
        cJSON_AddNumberToObject(thread, "tx_power", data->tx_power);
    }

    snprintf(buf, sizeof(buf), "0x%04x", data->panid);
    cJSON_AddStringToObject(thread, "panid", buf);
    thread_tele_hex_appender(thread, "ext_panid", data->ext_panid, sizeof(data->ext_panid));
    cJSON_AddNumberToObject(thread, "partition_id", data->partition_id);
    thread_tele_hex_appender(thread, "eui64", data->eui64, sizeof(data->eui64));

#if CONFIG_OPENTHREAD_BORDER_AGENT_ENABLE
    if (data->has_ba_id) {
        thread_tele_hex_appender(thread, "ba_id", data->ba_id, sizeof(data->ba_id));
    }
#endif

    if (data->omr_length != 0) {
        ipv6_prefix_text(buf, sizeof(buf), &data->omr, data->omr_length);
        cJSON_AddStringToObject(thread, "omr", buf);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
        cJSON_AddBoolToObject(thread, "omr_own", data->omr_own);
#endif
    }

    cJSON *addresses = cJSON_AddArrayToObject(thread, "addresses");
    for (uint8_t i = 0; i < data->addresses_num; i++) {
        cJSON *address = cJSON_CreateObject();
        ipv6_address_text(buf, sizeof(buf), &data->addresses[i]);
        cJSON_AddStringToObject(address, "ip", buf);
        if (data->address_types[i]) {
            cJSON_AddStringToObject(address, "type", data->address_types[i]);
        }
        cJSON_AddItemToArray(addresses, address);
    }

#if CONFIG_OPENTHREAD_BORDER_ROUTER
    static const ipv6_address_t unspecified = {0};
    cJSON *devices = cJSON_AddArrayToObject(thread, "devices");
    for (uint8_t i = 0; i < data->devices_num; i++) {
        cJSON *device = cJSON_CreateObject();
        cJSON_AddStringToObject(device, "name", data->devices[i].name);
        if (memcmp(&data->devices[i].ip, &unspecified, sizeof(unspecified)) != 0) {
            ipv6_address_text(buf, sizeof(buf), &data->devices[i].ip);
            cJSON_AddStringToObject(device, "ip", buf);
        }
        cJSON_AddItemToArray(devices, device);
    }
#endif

#if CONFIG_THREAD_TELE_COUNTERS
    // Counters since the start of the device: the ratio of two of them is the lifetime average
    cJSON *mac = cJSON_AddObjectToObject(thread, "mac");
    cJSON_AddNumberToObject(mac, "tx_total", data->mac.tx_total);
    cJSON_AddNumberToObject(mac, "tx_retry", data->mac.tx_retry);
    cJSON_AddNumberToObject(mac, "tx_err_cca", data->mac.tx_err_cca);
    cJSON_AddNumberToObject(mac, "tx_err_busy", data->mac.tx_err_busy);
    cJSON_AddNumberToObject(mac, "tx_max_retry", data->mac.tx_max_retry);
    cJSON_AddNumberToObject(mac, "rx_total", data->mac.rx_total);
    cJSON_AddNumberToObject(mac, "rx_err_fcs", data->mac.rx_err_fcs);
    // Of the latest frames, not since the start
    cJSON_AddNumberToObject(mac, "cca_fail_pct", data->mac.cca_fail * 100.0 / UINT16_MAX);

    cJSON *mle = cJSON_AddObjectToObject(thread, "mle");
    cJSON_AddNumberToObject(mle, "detached", data->mle.detached);
    cJSON_AddNumberToObject(mle, "child", data->mle.child);
    cJSON_AddNumberToObject(mle, "router", data->mle.router);
    cJSON_AddNumberToObject(mle, "leader", data->mle.leader);
    cJSON_AddNumberToObject(mle, "attach_attempts", data->mle.attach_attempts);
    cJSON_AddNumberToObject(mle, "partition_changes", data->mle.partition_changes);
    cJSON_AddNumberToObject(mle, "parent_changes", data->mle.parent_changes);

    cJSON *ip = cJSON_AddObjectToObject(thread, "ip");
    cJSON_AddNumberToObject(ip, "tx_ok", data->ip.tx_ok);
    cJSON_AddNumberToObject(ip, "tx_fail", data->ip.tx_fail);
    cJSON_AddNumberToObject(ip, "rx_ok", data->ip.rx_ok);
    cJSON_AddNumberToObject(ip, "rx_fail", data->ip.rx_fail);

    cJSON *buffers = cJSON_AddObjectToObject(thread, "buffers");
    cJSON_AddNumberToObject(buffers, "total", data->buffers.total);
    cJSON_AddNumberToObject(buffers, "free", data->buffers.free);
    cJSON_AddNumberToObject(buffers, "max_used", data->buffers.max_used);
    cJSON_AddNumberToObject(buffers, "send", data->buffers.send);
    cJSON_AddNumberToObject(buffers, "reassembly", data->buffers.reassembly);

    if (data->parent_rssi != THREAD_DATA_DBM_INVALID) {
        cJSON_AddNumberToObject(thread, "parent_rssi", data->parent_rssi);
    }

#if CONFIG_OPENTHREAD_BORDER_ROUTER
    cJSON *br = cJSON_AddObjectToObject(thread, "br");
    cJSON_AddStringToObject(br, "state",
                            thread_tele_routing_state((otBorderRoutingState)data->br.state));
    cJSON_AddStringToObject(br, "srp", thread_tele_srp_state((otSrpServerState)data->br.srp));
    cJSON_AddNumberToObject(br, "in_pkts", data->br.in_pkts);
    cJSON_AddNumberToObject(br, "in_bytes", data->br.in_bytes);
    cJSON_AddNumberToObject(br, "out_pkts", data->br.out_pkts);
    cJSON_AddNumberToObject(br, "out_bytes", data->br.out_bytes);
    cJSON_AddNumberToObject(br, "ra_rx", data->br.ra_rx);
    cJSON_AddNumberToObject(br, "ra_tx", data->br.ra_tx);
    cJSON_AddNumberToObject(br, "ra_tx_fail", data->br.ra_tx_fail);
    cJSON_AddNumberToObject(br, "rs_rx", data->br.rs_rx);
    cJSON_AddNumberToObject(br, "rs_tx", data->br.rs_tx);
    cJSON_AddNumberToObject(br, "rs_tx_fail", data->br.rs_tx_fail);
    cJSON_AddNumberToObject(br, "routers", data->br.routers);
#endif
#endif

#if !CONFIG_OPENTHREAD_BORDER_ROUTER
#if CONFIG_OPENTHREAD_SRP_CLIENT
    cJSON *srp = cJSON_AddObjectToObject(thread, "srp");
    cJSON_AddStringToObject(srp, "state", thread_data_srp_state_text(data));
    if (data->srp.running) {
        ipv6_address_text(buf, sizeof(buf), &data->srp.server);
        cJSON_AddStringToObject(srp, "server", buf);
    }
    if (data->srp.service) {
        cJSON_AddStringToObject(srp, "service", data->srp.service);
        cJSON_AddNumberToObject(srp, "port", data->srp.service_port);
    }
#endif
    if (data->nat64_length != 0) {
        ipv6_prefix_text(buf, sizeof(buf), &data->nat64, data->nat64_length);
        cJSON_AddStringToObject(thread, "nat64", buf);
    }
#endif

    thread_commissioner_tele(thread);
    thread_scan_tele(thread);

    thread_data_unlock();
}

void thread_tele_ip_appender(const char *tele_id, cJSON *json_root) {
    const thread_data_t *data = thread_data_lock();
    if (data == NULL) {
        return;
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
        char buf[IPV6_ADDRESS_TEXT_SIZE];
        ipv6_address_text(buf, sizeof(buf), ip);
        cJSON_AddStringToObject(json_root, tele_id, buf);
    }

    thread_data_unlock();
}

void thread_tele_log_network(void) {
    const thread_data_t *data = thread_data_lock();
    if (data == NULL) {
        return;
    }

    // The RLOC16 is the last two bytes of the RLOC address
    uint16_t rloc16 = OT_RADIO_INVALID_SHORT_ADDR;
    for (uint8_t i = 0; i < data->addresses_num; i++) {
        const char *type = data->address_types[i];
        if (type && strcmp(type, "rloc") == 0) {
            rloc16 = (data->addresses[i].bytes[14] << 8) | data->addresses[i].bytes[15];
            break;
        }
    }

    ESP_LOGI(TAG, "%s | %s | ch=%u | pan=0x%04X | rloc=0x%04X | part=%lu",
             otThreadDeviceRoleToString((otDeviceRole)data->role), data->network, data->channel,
             data->panid, rloc16, (unsigned long)data->partition_id);

    thread_data_unlock();
}
