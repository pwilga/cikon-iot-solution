#include "thread_border_router_adapter.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/task.h"

#include "esp_coexist.h" // IWYU pragma: keep
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_openthread.h"
#include "esp_openthread_border_router.h"
#include "esp_openthread_lock.h"
#include "esp_openthread_netif_glue.h" // IWYU pragma: keep
#include "esp_openthread_types.h"
#include "lwip/ip6_addr.h"
#include "lwip/nd6.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "openthread/border_routing.h"
#include "openthread/error.h"
#include "openthread/netdata.h"
#include "openthread/srp_server.h"
#include "openthread/thread.h"

#include "bits_helper.h"
#include "cmnd.h"
#include "config_manager.h"
#include "json_parser.h"
#include "platform_services.h"
#include "supervisor.h"
#include "tele.h"
#include "thread_common.h"
#include "thread_data.h"
#include "thread_network.h"
#include "thread_radio_config.h"
#include "thread_tele.h"

#define TAG "cikon:adapter:thread_border_router"

static esp_event_handler_instance_t s_ip6_handler =
    NULL; // one-shot: fires once backbone IPv6 link-local is up, then unregisters itself
static esp_event_handler_instance_t s_role_handler =
    NULL; // one-shot: fires once Thread attaches as Leader/Router, then unregisters itself
static esp_event_handler_instance_t s_ip6_back_handler =
    NULL; // stays: backbone IPv6 address back after an outage
static esp_netif_t *s_backbone_netif = NULL;

static bool initialized = false;
static bool s_ot_started = false;

static const esp_openthread_config_t s_ot_config = THREAD_DEFAULT_OT_CONFIG();

// thread_br_pref <low|med|high>: saves the setting, the next start applies it
static void thread_border_router_adapter_pref_handler(const char *args_json_str) {
    char pref[5] = "";
    json_str_as_string_buf(args_json_str, pref, sizeof(pref));
    config_set_thread_br_pref(pref);
    esp_safe_restart();
}

static esp_err_t thread_border_router_adapter_init(void) {
    if (initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    // esp_netif_init() already called by the network adapter (uplink) before us
    ESP_LOGI(TAG, "Starting OpenThread stack");
    esp_err_t err = esp_openthread_start(&s_ot_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_openthread_start failed: %s", esp_err_to_name(err));
        return err;
    }
    s_ot_started = true;

#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE && CONFIG_OPENTHREAD_RADIO_NATIVE
    // Wi-Fi and the chip's own 802.15.4 radio share one RF path
    ESP_ERROR_CHECK(esp_coex_wifi_i154_enable());
#endif

    // Thread starts without waiting for the backbone, border routing joins later
    thread_network_start(get_device_info()->id);

    cmnd_register("thread_br_pref", "Border router preference (low/med/high), restarts",
                  thread_border_router_adapter_pref_handler);

    ESP_LOGI(TAG, "OpenThread stack started, waiting for backbone IP");
    // The state from the start, not after the first 10 s
    thread_data_update();
    return ESP_OK;
}

static esp_err_t thread_border_router_adapter_shutdown(void) {
    if (!initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (initialized) {
        esp_openthread_lock_acquire(portMAX_DELAY);
        esp_openthread_border_router_deinit();
        esp_openthread_lock_release();
        initialized = false;
    }
    initialized = false;
    return ESP_OK;
}

// After an OBR restart, backbone hosts miss the OMR prefix because the first RA can be delayed by
// minutes. Cycling border routing here triggers an immediate RA so hosts get the prefix right after
// attach.
static void on_thread_role_changed(void *arg, esp_event_base_t base, int32_t id, void *data) {
    esp_openthread_lock_acquire(portMAX_DELAY);
    otDeviceRole role = otThreadGetDeviceRole(esp_openthread_get_instance());
    if (role == OT_DEVICE_ROLE_LEADER || role == OT_DEVICE_ROLE_ROUTER) {
        // Unregister first — one-shot, we only need to force RA after the initial attach
        // post-restart
        esp_openthread_lock_release();
        if (s_role_handler) {
            esp_event_handler_instance_unregister(OPENTHREAD_EVENT, OPENTHREAD_EVENT_ROLE_CHANGED,
                                                  s_role_handler);
            s_role_handler = NULL;
        }

        // Re-cycle border routing to trigger an immediate RA on backbone.
        esp_openthread_lock_acquire(portMAX_DELAY);
        (void)otBorderRoutingSetEnabled(esp_openthread_get_instance(), false);
        (void)otBorderRoutingSetEnabled(esp_openthread_get_instance(), true);
        esp_openthread_lock_release();
        ESP_LOGI(TAG, "Thread %s — border routing RA refreshed on backbone",
                 otThreadDeviceRoleToString(role));
    } else {
        esp_openthread_lock_release();
    }
}

// Called with the OpenThread lock held, after the border router's own init
static void thread_border_router_adapter_configure(void) {
    otInstance *instance = esp_openthread_get_instance();

    // The SRP server follows border routing: off while the backbone is down, so Thread devices
    // register with another border router
    otSrpServerSetAutoEnableMode(instance, true);

    // thread_br_pref: "low", "med" (default) or "high". Hosts and Thread devices pick the router
    // with the higher preference. For "med" nothing is set and OpenThread chooses it itself
    const char *pref = config_get()->thread_br_pref;
    otRoutePreference preference;
    if (strcmp(pref, "low") == 0) {
        preference = OT_ROUTE_PREFERENCE_LOW;
    } else if (strcmp(pref, "high") == 0) {
        preference = OT_ROUTE_PREFERENCE_HIGH;
    } else {
        return;
    }
    otBorderRoutingSetRouteInfoOptionPreference(instance, preference);
    otBorderRoutingSetRoutePreference(instance, preference);
}

static void border_router_start_task(void *arg) {

    esp_openthread_lock_acquire(portMAX_DELAY);

    esp_openthread_set_backbone_netif(s_backbone_netif);
    esp_err_t err = esp_openthread_border_router_init();
    if (err == ESP_OK) {
        thread_border_router_adapter_configure();
    }
    esp_openthread_lock_release();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Border router init failed: %s", esp_err_to_name(err));
        goto done;
    }

    esp_event_handler_instance_register(OPENTHREAD_EVENT, OPENTHREAD_EVENT_ROLE_CHANGED,
                                        on_thread_role_changed, NULL, &s_role_handler);
    // Thread may already be leader/router by now - then no role change comes, refresh right away
    on_thread_role_changed(NULL, NULL, 0, NULL);

    initialized = true;
    supervisor_notify_event(THREAD_BORDER_ROUTER_READY);
    ESP_LOGI(TAG, "Thread Border Router started");

done:
    vTaskDelete(NULL);
}

// The link-local address is made by the network adapter, here it is only waited for
static bool link_local_ready(void) {
    struct netif *lwip_netif = esp_netif_get_netif_impl(s_backbone_netif);
    return lwip_netif != NULL && ip6_addr_ispreferred(netif_ip6_addr_state(lwip_netif, 0));
}

// Reached when the address was already up and when its event comes. The handler is registered
// only while waiting, so once it is gone the start has been made
static void start_border_router(void) {
    if (s_ip6_handler == NULL) {
        return;
    }
    esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_GOT_IP6, s_ip6_handler);
    s_ip6_handler = NULL;
    ESP_LOGI(TAG, "Backbone IPv6 link-local ready, starting Border Router");
    xTaskCreate(border_router_start_task, "br_start", 6144, NULL, 5, NULL);
}

static void on_backbone_ip6(void *arg, esp_event_base_t base, int32_t id, void *data) {
    ip_event_got_ip6_t *evt = (ip_event_got_ip6_t *)data;
    if (evt->esp_netif != s_backbone_netif || initialized) {
        return;
    }
    start_border_router();
}

static void clear_ip6_route_cache(void *arg) { nd6_clear_destination_cache(); }

// Global IPv6 address back on the backbone = its on-link prefix is known again. Hosts that sent
// traffic into Thread before that got cached as "via the default router", and lwIP keeps that
// after the prefix returns - their replies stay misrouted until the cache is cleared
static void on_backbone_ip6_back(void *arg, esp_event_base_t base, int32_t id, void *data) {
    ip_event_got_ip6_t *evt = (ip_event_got_ip6_t *)data;
    if (evt->esp_netif != s_backbone_netif ||
        esp_netif_ip6_get_addr_type(&evt->ip6_info.ip) == ESP_IP6_ADDR_IS_LINK_LOCAL) {
        return;
    }
    tcpip_callback(clear_ip6_route_cache, NULL);
    ESP_LOGI(TAG, "Backbone IPv6 address back, IPv6 route cache cleared");
}

static void on_backbone_ready(void) {
    if (initialized) {
        if (s_ip6_back_handler == NULL) {
            esp_event_handler_instance_register(IP_EVENT, IP_EVENT_GOT_IP6, on_backbone_ip6_back,
                                                NULL, &s_ip6_back_handler);
        }
        return;
    }

    if (!s_ot_started) {
        return;
    }

    s_backbone_netif = esp_netif_get_default_netif();
    if (!s_backbone_netif) {
        ESP_LOGE(TAG, "No backbone netif");
        return;
    }

    // Registered first and checked after, so an address that comes up in between is not missed
    if (s_ip6_handler == NULL) {
        esp_event_handler_instance_register(IP_EVENT, IP_EVENT_GOT_IP6, on_backbone_ip6, NULL,
                                            &s_ip6_handler);
    }
    if (link_local_ready()) {
        start_border_router();
    } else {
        ESP_LOGI(TAG, "Waiting for backbone IPv6 link-local...");
    }
}

static void thread_border_router_adapter_on_event(EventBits_t bits) {
    if (bits & NETWORK_UPLINK_READY) {
        on_backbone_ready();
    }
}

// The network changes rarely, so 10 s is plenty
static void thread_border_router_adapter_on_interval(supervisor_interval_stage_t stage) {
    if (stage == SUPERVISOR_INTERVAL_10S) {
        thread_data_update();
    }
}

static const tele_entry_t thread_border_router_tele[] = {{"thread", thread_tele_appender},
                                                         {NULL, NULL}};

supervisor_platform_adapter_t thread_border_router_adapter = {
    .name = "thread_border_router",
    .enable_in_safe_mode = false,
    // After the network adapter: its uplink calls esp_netif_init() before OpenThread starts here
    .order = SUPERVISOR_ORDER_LATE,
    .init = thread_border_router_adapter_init,
    .shutdown = thread_border_router_adapter_shutdown,
    .on_event = thread_border_router_adapter_on_event,
    .on_interval = thread_border_router_adapter_on_interval,
    .cmnd_group = thread_commands,
    .tele_on_demand_group = thread_border_router_tele,
};

SUPERVISOR_ADAPTER_REGISTER(thread_border_router_adapter)
