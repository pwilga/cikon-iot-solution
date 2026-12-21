#pragma once

#include "esp_err.h"

#include "cmnd.h"
#include "supervisor.h"
#include "tele.h"

// One way of getting the device onto the network. The uplink only brings its interface up and
// reports it through supervisor event bits; the network adapter starts the services on top.
typedef struct {
    const char *name; // reported as tele "link"
    esp_err_t (*start)(void);
    esp_err_t (*stop)(void);
    const command_entry_t *commands;                        // NULL-terminated, may be NULL
    const tele_entry_t *tele;                               // NULL-terminated, may be NULL
    const tele_entry_t *tele_on_demand;                     // NULL-terminated, may be NULL
    void (*on_interval)(supervisor_interval_stage_t stage); // may be NULL
} uplink_t;

#if CONFIG_NETWORK_UPLINK_WIFI
extern const uplink_t uplink_wifi;
#endif

#if CONFIG_NETWORK_UPLINK_ETHERNET
extern const uplink_t uplink_ethernet;
#endif

#if CONFIG_NETWORK_UPLINK_THREAD
extern const uplink_t uplink_thread;
#endif
