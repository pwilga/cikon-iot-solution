#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_netif.h"

#include "bits_helper.h"
#include "cmnd.h"
#include "config_manager.h"
#include "metadata.h"
#include "mqtt.h"
#include "network_adapter.h"
#include "network_services.h"
#include "platform_services.h"
#include "supervisor.h"
#include "tcp_monitor.h"
#include "tcp_ota.h"
#include "tele.h"
#include "uplink.h"
#if CONFIG_NETWORK_UPLINK_WIFI
#include "wifi.h"
#endif
#if CONFIG_NETWORK_UPLINK_THREAD
#include "ipv6_helpers.h"
#include "thread_data.h"
#endif

#define TAG "cikon:adapter:network"

// Only the first one starts - Ethernet, then Thread, then WiFi
static const uplink_t *const uplinks[] = {
#if CONFIG_NETWORK_UPLINK_ETHERNET
    &uplink_ethernet,
#endif
#if CONFIG_NETWORK_UPLINK_THREAD
    &uplink_thread,
#endif
#if CONFIG_NETWORK_UPLINK_WIFI
    &uplink_wifi,
#endif
};

_Static_assert(sizeof(uplinks) / sizeof(uplinks[0]) > 0, "network adapter: no uplink enabled");

static const uplink_t *uplink = NULL;
static bool initialized = false;

static volatile bool network_servers_running = false; // OTA, monitor, mDNS, HTTP - work on AP alone
static volatile bool network_clients_running = false; // SNTP, MQTT - connect out, need the uplink

static volatile uint8_t network_active_links = 0; // read by other tasks

static void network_stop_services(void) {
    ESP_LOGI(TAG, "Stopping network services");

    // CRITICAL: Shutdown tcp_monitor FIRST before network stack resets
    tcp_monitor_shutdown();

    mqtt_publish_offline_state();
    network_services_mqtt_shutdown();
    network_services_http_shutdown();
    // Keep mDNS running - it works for both STA and AP interfaces
    // mdns_free();
    network_services_sntp_shutdown();

    if (!restart_pending()) {
        tcp_ota_shutdown();
    }

    network_servers_running = false;
    network_clients_running = false;
}

static esp_err_t network_adapter_init(void) {

    if (initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uplink = uplinks[0];
    ESP_LOGI(TAG, "Initializing network adapter, uplink: %s", uplink->name);

    esp_err_t err = uplink->start();
    if (err != ESP_OK) {
        return err;
    }

    if (uplink->commands) {
        cmnd_register_group(uplink->commands);
    }
    if (uplink->tele) {
        tele_register_group(uplink->tele);
    }
    if (uplink->tele_on_demand) {
        tele_register_group_on_demand(uplink->tele_on_demand);
    }

    register_restart_callback(network_services_on_restart);

    initialized = true;
    return ESP_OK;
}

static esp_err_t network_adapter_shutdown(void) {

    if (!initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Shutting down network adapter");

    network_stop_services();
    network_services_mdns_shutdown();

    unregister_restart_callback(network_services_on_restart);

    if (uplink->commands) {
        cmnd_unregister_group(uplink->commands);
    }
    if (uplink->tele) {
        tele_unregister_group(uplink->tele);
    }
    if (uplink->tele_on_demand) {
        tele_unregister_group(uplink->tele_on_demand);
    }

    uplink->stop();
    network_active_links = 0;

    initialized = false;
    return ESP_OK;
}

#if CONFIG_LWIP_IPV6_AUTOCONFIG
// ESP-IDF makes no IPv6 link-local address on a WiFi or Ethernet netif by itself, and without one
// there is no SLAAC and no routes from router advertisements. Called when the uplink is ready, so
// the netif is up (creating it earlier fails silently)
static void network_ensure_ip6_linklocal(void) {
#if CONFIG_NETWORK_UPLINK_THREAD
    if (uplink == &uplink_thread) {
        return; // OpenThread makes its own
    }
#endif
    esp_netif_t *netif = esp_netif_get_default_netif();
    esp_ip6_addr_t link_local;
    if (netif == NULL || esp_netif_get_ip6_linklocal(netif, &link_local) == ESP_OK) {
        return;
    }
    esp_err_t err = esp_netif_create_ip6_linklocal(netif);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "IPv6 link-local: %s", esp_err_to_name(err));
    }
}
#endif

static network_adapter_active_link_t network_uplink_active_link(void) {
    if (strcmp(uplink->name, "ethernet") == 0) {
        return ACTIVE_LINK_ETHERNET;
    }
    if (strcmp(uplink->name, "thread") == 0) {
        return ACTIVE_LINK_THREAD;
    }
    return ACTIVE_LINK_WIFI;
}

static void network_adapter_track_links(EventBits_t bits) {
    if (bits & NETWORK_UPLINK_READY) {
        network_active_links |= network_uplink_active_link();
    }
    if (bits & NETWORK_UPLINK_LOST) {
        network_active_links &= ~network_uplink_active_link();
    }
    // Thread of a border router, run by its own adapter beside the uplink
    if (bits & THREAD_BORDER_ROUTER_READY) {
        network_active_links |= ACTIVE_LINK_THREAD;
    }
}

void network_adapter_get_links(network_adapter_links_t *out) {
    out->active_links = network_active_links;
    out->uplink = uplink != NULL ? network_uplink_active_link() : 0;
    out->wifi_rssi = 0;
    out->wifi_ssid[0] = '\0';
    out->ip[0] = '\0';
#if CONFIG_NETWORK_UPLINK_WIFI
    if (out->active_links & ACTIVE_LINK_WIFI) {
        out->wifi_rssi = wifi_get_rssi();
        wifi_get_ssid(out->wifi_ssid, sizeof(out->wifi_ssid)); // left empty when it fails
        wifi_get_interface_ip(out->ip, sizeof(out->ip));
    }
#endif
#if CONFIG_NETWORK_UPLINK_ETHERNET
    if (out->active_links & ACTIVE_LINK_ETHERNET) {
        network_services_get_netif_ip("ETH_DEF", out->ip, sizeof(out->ip));
    }
#endif
#if CONFIG_NETWORK_UPLINK_THREAD
    ipv6_address_t thread_ip;
    if ((out->active_links & ACTIVE_LINK_THREAD) && thread_data_get_ip(&thread_ip)) {
        ipv6_address_text(out->ip, sizeof(out->ip), &thread_ip);
    }
#endif
    if (strcmp(out->ip, "0.0.0.0") == 0) { // what wifi_get_interface_ip writes without an address
        out->ip[0] = '\0';
    }
}

static void network_adapter_on_event(EventBits_t bits) {

    network_adapter_track_links(bits);

#if CONFIG_LWIP_IPV6_AUTOCONFIG
    if (bits & NETWORK_UPLINK_READY) {
        network_ensure_ip6_linklocal();
    }
#endif

    network_services_on_event(bits);

    // Servers start once, on whichever comes first, and keep running: they listen on any address,
    // so the AP coming and going doesn't touch them
    if ((bits & (NETWORK_UPLINK_READY | NETWORK_AP_READY)) && !network_servers_running) {
        ESP_LOGI(TAG, "Uplink or AP ready, starting servers");
        if (NETWORK_OTA_ENABLED) {
            network_services_ota_start();
        }
        if (NETWORK_MONITOR_ENABLED) {
            network_services_monitor_start();
        }

        if (!supervisor_is_safe_mode_active()) {
            if (NETWORK_MDNS_ENABLED) {
                network_services_mdns_init();
            }
            if (NETWORK_HTTP_ENABLED) {
                network_services_http_init(config_get()->http_secure);
            }
        }

        network_servers_running = true;
    }

    // Clients wait for the uplink: started on the AP alone MQTT runs out of retries and shuts
    // itself down, racing with the uplink coming up
    if ((bits & NETWORK_UPLINK_READY) && !supervisor_is_safe_mode_active()) {
        if (network_clients_running) {
            if (NETWORK_MQTT_ENABLED) {
                mqtt_init();
            }
            return;
        }

        ESP_LOGI(TAG, "Uplink ready, starting clients");
        if (NETWORK_SNTP_ENABLED) {
            network_services_sntp_init();
        }
        if (NETWORK_MQTT_ENABLED) {
            network_services_mqtt_init();
        }

        network_clients_running = true;
    }
}

static void network_adapter_on_interval(supervisor_interval_stage_t stage) {
    network_services_on_interval(stage);

    if (uplink && uplink->on_interval) {
        uplink->on_interval(stage);
    }

    if (stage == SUPERVISOR_INTERVAL_10M && network_clients_running && NETWORK_MQTT_ENABLED) {
        mqtt_init();
    }
}

static void tele_network_link(const char *tele_id, cJSON *json_root) {
    if (uplink) {
        cJSON_AddStringToObject(json_root, tele_id, uplink->name);
    }
}

static const tele_entry_t network_tele[] = {{"link", tele_network_link}, {NULL, NULL}};

#ifdef CONFIG_MQTT_ENABLE_HA_DISCOVERY
static void build_link_attrs(cJSON *payload, const char *sanitized_name) {
    (void)sanitized_name;
    cJSON_AddStringToObject(payload, "json_attr_t", "~/tele");
    cJSON_AddStringToObject(payload, "json_attr_tpl",
                            "{{ {'rssi': value_json.rssi | default(0), "
                            "'ssid': value_json.ssid | default('')} "
                            "| tojson }}");
}

static const ha_metadata_t network_ha_metadata = {
    .magic = HA_METADATA_MAGIC,
    .entities = {{.type = HA_SENSOR,
                  .name = "Link",
                  .icon = "mdi:lan-connect",
                  .entity_category = "diagnostic",
                  .custom_builder = build_link_attrs},
                 {.type = HA_ENTITY_NONE}},
};
#endif

static const command_entry_t network_commands[] = {
    {"service", "Start or stop services, e.g. {\"ota\":\"on\",\"mdns\":\"off\"}",
     network_services_service_handler},
    {NULL, NULL, NULL}};

supervisor_platform_adapter_t network_adapter = {
    .enable_in_safe_mode = true, // Critical: always init network adapter
    .name = "network",
    .init = network_adapter_init,
    .shutdown = network_adapter_shutdown,
    .on_event = network_adapter_on_event,
    .on_interval = network_adapter_on_interval,
    .cmnd_group = network_commands,
    .tele_group = network_tele,
#ifdef CONFIG_MQTT_ENABLE_HA_DISCOVERY
    .metadata = &network_ha_metadata,
#endif
};
