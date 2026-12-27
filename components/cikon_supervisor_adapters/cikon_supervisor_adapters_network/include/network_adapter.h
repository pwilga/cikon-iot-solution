#pragma once

#include <stdint.h>

#include "supervisor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Network platform adapter instance
 *
 * Brings the device onto the network over one uplink (WiFi) and runs the services that depend
 * on it: MQTT, HTTP, SNTP, mDNS, TCP OTA and TCP monitor.
 */
extern supervisor_platform_adapter_t network_adapter;

// ORed into a mask, not bits of the supervisor event group
typedef enum {
    ACTIVE_LINK_WIFI = 1 << 0,
    ACTIVE_LINK_ETHERNET = 1 << 1,
    ACTIVE_LINK_THREAD = 1 << 2, // the Thread uplink or the network of a border router
} network_adapter_active_link_t;

typedef struct {
    uint8_t active_links; // network_adapter_active_link_t that are up
    uint8_t uplink;     // the network_adapter_active_link_t the device is set up to use, up or not
    int8_t wifi_rssi;   // dBm, 0 without Wi-Fi
    char wifi_ssid[33]; // empty without Wi-Fi
    char ip[40];        // the address of the uplink, empty when it has none yet
} network_adapter_links_t;

/**
 * @brief The links that are up now, for a screen or a status LED
 */
void network_adapter_get_links(network_adapter_links_t *out);

#ifdef __cplusplus
}
#endif
