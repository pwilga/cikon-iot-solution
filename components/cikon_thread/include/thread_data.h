#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "sdkconfig.h"

#include "ipv6_helpers.h"

#define THREAD_DATA_MAX_ADDRESSES 8
#define THREAD_DATA_MAX_DEVICES 16

// OpenThread's value of a TX power or an RSSI it does not know
#define THREAD_DATA_DBM_INVALID 127

// OpenThread's RLOC16 of no device
#define THREAD_DATA_RLOC16_INVALID 0xfffe

/**
 * @brief The Thread network state, copied from OpenThread so that whoever reads it never takes the
 * OpenThread lock. The types are plain C, the bytes are the ones OpenThread keeps.
 */
typedef struct {
    uint8_t role;     // 0 disabled, 1 detached, 2 child, 3 router, 4 leader
    bool has_dataset; // without one the device has no network
    char network[16 + 1];
    uint8_t channel;
    int8_t tx_power; // read once: asking the RCP goes over UART, and nothing changes it later
    uint16_t panid;
    uint8_t ext_panid[8];
    uint32_t partition_id;
    uint8_t eui64[8];
#if CONFIG_OPENTHREAD_BORDER_AGENT_ENABLE
    uint8_t ba_id[16];
    bool has_ba_id;
#endif
    // The OMR prefix the network uses: a border router's favored one, otherwise the one of the
    // first OMR address in the network data
    ipv6_address_t omr;
    uint8_t omr_length; // 0 when there is none
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    bool omr_own; // the prefix is this border router's own, not another's
#endif
    ipv6_address_t addresses[THREAD_DATA_MAX_ADDRESSES];
    const char *address_types[THREAD_DATA_MAX_ADDRESSES]; // NULL when none fits
    uint8_t addresses_num;
    // The border router that publishes the prefix of the first OMR address,
    // THREAD_DATA_RLOC16_INVALID when there is no such address
    uint16_t br_rloc16;

#if CONFIG_THREAD_TELE_COUNTERS
    // Counters since the start of the device, copied as they are
    struct {
        uint32_t tx_total;
        uint32_t tx_retry;
        uint32_t tx_err_cca;
        uint32_t tx_err_busy;
        uint32_t tx_max_retry;
        uint32_t rx_total;
        uint32_t rx_err_fcs;
        uint16_t cca_fail; // of the latest frames, 0xffff is 100%
    } mac;
    struct {
        uint16_t detached;
        uint16_t child;
        uint16_t router;
        uint16_t leader;
        uint16_t attach_attempts;
        uint16_t partition_changes;
        uint16_t parent_changes;
    } mle;
    struct {
        uint32_t tx_ok;
        uint32_t tx_fail;
        uint32_t rx_ok;
        uint32_t rx_fail;
    } ip;
    struct {
        uint16_t total;
        uint16_t free;
        uint16_t max_used; // the most buffers taken at once since the start
        uint16_t send;     // taken by the 6LoWPAN send queue
        uint16_t reassembly;
    } buffers;
    int8_t parent_rssi; // THREAD_DATA_DBM_INVALID when there is no parent or no measurement yet
#endif

#if CONFIG_OPENTHREAD_BORDER_ROUTER
#if CONFIG_THREAD_TELE_COUNTERS
    struct {
        uint8_t state;    // 0 uninitialized, 1 disabled, 2 stopped, 3 running
        uint8_t srp;      // 0 disabled, 1 running, 2 stopped
        uint64_t in_pkts; // unicast, Thread to the LAN and back
        uint64_t in_bytes;
        uint64_t out_pkts;
        uint64_t out_bytes;
        uint32_t ra_rx;
        uint32_t ra_tx;
        uint32_t ra_tx_fail;
        uint32_t rs_rx;
        uint32_t rs_tx;
        uint32_t rs_tx_fail;
        uint8_t routers; // other routers on the LAN
    } br;
#endif
    struct {
        char name[32];
        ipv6_address_t ip; // all zeros when the device registered none
    } devices[THREAD_DATA_MAX_DEVICES];
    uint8_t devices_num;
#else
#if CONFIG_OPENTHREAD_SRP_CLIENT
    struct {
        bool running;
        // Of the host: 0 to add, 1 adding, 2 to refresh, 3 refreshing, 4 to remove, 5 removing,
        // 6 registered, 7 removed
        uint8_t state;
        ipv6_address_t server; // all zeros while there is none
        const char *service;   // the type of the first service, e.g. "_http._tcp"; NULL without one
        uint16_t service_port;
    } srp;
#endif
    ipv6_address_t nat64;
    uint8_t nat64_length; // 0 when the network has no NAT64 prefix
#endif
} thread_data_t;

/**
 * @brief Copy the Thread network state from OpenThread.
 *
 * Always call it from the same task. Does nothing until the OpenThread stack has started.
 */
void thread_data_update(void);

/**
 * @brief Take the Thread network state for reading.
 *
 * @return The state, or NULL before the first thread_data_update() and when it cannot be taken
 * within 100 ms. Every state returned must be given back with thread_data_unlock().
 */
const thread_data_t *thread_data_lock(void);

/** @brief Give back the state taken with thread_data_lock(). */
void thread_data_unlock(void);

/**
 * @brief The address of this device: its OMR address, the one routed onto the LAN, else its
 * mesh-local EID.
 *
 * Takes the state itself, so it is not called while the state is taken.
 *
 * @param[out] out The address, left as it was when there is none
 * @return true when an address was found
 */
bool thread_data_get_ip(ipv6_address_t *out);

#if !CONFIG_OPENTHREAD_BORDER_ROUTER && CONFIG_OPENTHREAD_SRP_CLIENT
/**
 * @brief The state of the SRP client of a taken state as a word.
 *
 * @return "off" while the client does not run, else e.g. "registering" or "registered"
 */
const char *thread_data_srp_state_text(const thread_data_t *data);
#endif