#pragma once

#include <time.h>

#include "lvgl.h"
#include "sdkconfig.h" // the Thread subjects come with Thread

#ifdef __cplusplus
extern "C" {
#endif

// Bits of the net subject: the networks the device is on
#define UI_NET_WIFI (1 << 0)
#define UI_NET_ETHERNET (1 << 1)
#define UI_NET_THREAD (1 << 2)

// Bits of the radios subject: the radios of the chip
#define UI_RADIO_WIFI (1 << 0)
#define UI_RADIO_WIFI_6 (1 << 1)
#define UI_RADIO_BT_CLASSIC (1 << 2)
#define UI_RADIO_BLE (1 << 3)
#define UI_RADIO_BLE_5 (1 << 4)
#define UI_RADIO_IEEE802154 (1 << 5)

// The forecast shows this many days after today
#define UI_FORECAST_DAYS 5

// Values of the forecast kind subjects, they pick the icon of the day
typedef enum {
    UI_WEATHER_CLEAR,
    UI_WEATHER_PARTLY,
    UI_WEATHER_CLOUDY,
    UI_WEATHER_RAIN,
    UI_WEATHER_SNOW,
} ui_weather_kind_t;

// What the screen shows. The caller sets the values, the screen follows. Until weather_ready is set
// the weather shows only grey icons and units.
typedef struct {
    lv_subject_t *clock;     // string, from ui_page_home_clock_text(), empty until the time
    lv_subject_t *date;      // string, from ui_page_home_date_text()
    lv_subject_t *weekday;   // int, 0 is Sunday like tm_wday, the forecast names its days by it
    lv_subject_t *net;       // int, UI_NET_* bits
    lv_subject_t *uplink;    // int, the UI_NET_* the device is set up to use, 0 without one
    lv_subject_t *uplink_up; // int, 1 while that uplink is up
    lv_subject_t *wifi_rssi; // int, dBm
    lv_subject_t *net_none;  // without a network and without an uplink down: "Brak sieci"
    lv_subject_t *net_wifi;
    lv_subject_t *net_wifi_down;
    lv_subject_t *net_ethernet;
    lv_subject_t *net_ethernet_down;
    lv_subject_t *net_thread;
    lv_subject_t *net_thread_down;
    lv_subject_t *weather_ready; // int, 0 until the first weather arrives
    lv_subject_t *weather_kind;  // int, ui_weather_kind_t of now
    lv_subject_t *night;         // int, 1 between sunset and sunrise
    lv_subject_t *weather_text;  // string, e.g. the condition
    lv_subject_t *temp;          // int, °C
    lv_subject_t *feels;         // int, °C
    lv_subject_t *wind;          // int, km/h
    lv_subject_t *wind_dir;      // int, degrees the wind comes from, 0 is north
    lv_subject_t *humidity;      // int, %
    lv_subject_t *pressure;      // int, hPa
    lv_subject_t *rain;          // int, % chance
    lv_subject_t *rain_mm;       // int, tenths of mm in the next hours
    lv_subject_t *sunrise;       // int, minutes after midnight
    lv_subject_t *sunset;        // int, minutes after midnight
    lv_subject_t *aqi;           // int, 1 good to 5 very poor, 0 unknown
    lv_subject_t *pm25;          // int, µg/m³
    // The days after today, the screen names them from the weekday
    lv_subject_t *forecast_kind[UI_FORECAST_DAYS]; // int, ui_weather_kind_t
    lv_subject_t *forecast_max[UI_FORECAST_DAYS];  // int, °C
    lv_subject_t *forecast_min[UI_FORECAST_DAYS];  // int, °C
    lv_subject_t *lamp;                            // int, 1 on. The buttons write the lights too
    lv_subject_t *ceiling;                         // int
    lv_subject_t *strip;                           // int
    // The device page, the sizes in bytes
    lv_subject_t *device_name; // string
    lv_subject_t *device_id;   // string, e.g. "A1B2C3D4E5F6", the PSKd of the Thread joiner
    lv_subject_t *version;     // string, of the firmware
    lv_subject_t *idf_version; // string
    lv_subject_t *uptime;      // int, seconds
    lv_subject_t *boot_time;   // string, when it started, e.g. "16.12, 08:12"
    lv_subject_t *dram_free;   // int
    lv_subject_t *dram_size;   // int
    lv_subject_t *dram_min;    // int, the least free since boot, 0 hides it
    lv_subject_t *dram_min_at; // string, e.g. "14:05" or "16.12, 14:05", empty when unknown
    lv_subject_t *dram_block;  // int, the largest free block, 0 hides it
    lv_subject_t *psram_free;  // int, the PSRAM line hides while the size is 0
    lv_subject_t *psram_size;  // int
    lv_subject_t *fs_used;     // int, the file system line hides while the size is 0
    lv_subject_t *fs_size;     // int
    lv_subject_t *chip;        // string, e.g. "ESP32-S31"
    lv_subject_t *chip_rev;    // int, major * 100 + minor
    lv_subject_t *cores;       // int, 0 hides it, like the two below
    lv_subject_t *cpu_mhz;     // int
    lv_subject_t *chip_temp;   // int, °C
    lv_subject_t *radios;      // int, UI_RADIO_* bits
    lv_subject_t *flash_size;  // int
    lv_subject_t *ssid;        // string, of the Wi-Fi the device is on
    lv_subject_t *ip;          // string, of the uplink
    lv_subject_t *restart;     // int, the screen sets 1 when the restart button is held
#if CONFIG_OPENTHREAD_ENABLED
    // The Thread page. The ints of 0 or 1 show and hide its parts
    lv_subject_t *thread_known; // int, 1 once the state is known, the page is empty until then
    lv_subject_t
        *thread_joined; // int, 1 with a network; without one only "Not joined" and the PSKd
    lv_subject_t *thread_attached;  // int, 1 while in the network; out of it its stops grey
    lv_subject_t *thread_leave;     // int, the screen sets 1 when leaving the network is confirmed
    lv_subject_t *thread_role;      // string, e.g. "Leader"
    lv_subject_t *thread_network;   // string, the network name
    lv_subject_t *thread_channel;   // int
    lv_subject_t *thread_panid;     // int
    lv_subject_t *thread_xpan;      // string, the extended PAN ID in 16 hex digits
    lv_subject_t *thread_partition; // int, the partition ID
    lv_subject_t *thread_eui64;     // string, 16 hex digits
    lv_subject_t *thread_tx_power;  // string, e.g. "+20 dBm", empty when unknown
    // string, the OMR prefix the network uses, without its length, e.g. "fd69:ed26:f62a:1::": the
    // addresses reachable from the LAN are in it. A border router adds " (other)" when the prefix
    // is another router's
    lv_subject_t *thread_omr;
    // The counters since the start of the device, ints unless said otherwise
    lv_subject_t *thread_mac_tx;    // frames sent
    lv_subject_t *thread_mac_retry; // frames sent again
    lv_subject_t
        *thread_mac_retry_pct;        // string, e.g. "· 3.1 %" of the frames sent, empty before one
    lv_subject_t *thread_mac_no_ack;  // frames given up after the last retry
    lv_subject_t *thread_mac_cca;     // failed checks of the channel, a frame may take several
    lv_subject_t *thread_mac_cca_pct; // string, e.g. "· 56.0 %" of the latest checks failed
    lv_subject_t *thread_mac_busy;    // frames not sent, the channel stayed busy
    lv_subject_t *thread_mac_busy_pct; // string, as thread_mac_retry_pct
    lv_subject_t *thread_mac_rx;       // frames received
    lv_subject_t *thread_mac_fcs;      // frames received with a bad checksum
    lv_subject_t *thread_ip_tx_ok;
    lv_subject_t *thread_ip_tx_fail;
    lv_subject_t *thread_ip_rx_ok;
    lv_subject_t *thread_ip_rx_fail;
    lv_subject_t *thread_mle_detached;       // times out of the network
    lv_subject_t *thread_mle_partitions;     // partition changes
    lv_subject_t *thread_mle_parent_changes; // parent changes
    lv_subject_t *thread_mle_router;         // times it became a router
    lv_subject_t *thread_mle_leader;         // times it became the leader
    lv_subject_t *thread_buffers_free;
    lv_subject_t *thread_buffers_peak;     // the most buffers taken at once
    lv_subject_t *thread_buffers_used_pct; // 0 to 100
    lv_subject_t *thread_buffers_peak_pct; // 0 to 100
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    lv_subject_t
        *thread_traffic; // string, e.g. "→ 2.1 KB/s · ← 0.4 KB/s": out to the LAN and in, now
    lv_subject_t *thread_ethernet;     // int, 1 when the LAN of the router is Ethernet, 0 Wi-Fi
    lv_subject_t *thread_omr_own;      // int, 1 when the OMR prefix is this router's own
    lv_subject_t *thread_routing;      // int, 1 while border routing runs
    lv_subject_t *thread_routing_text; // string, "running", "stopped" or "off"
    lv_subject_t *thread_srp;          // int, 1 while the SRP server serves the network
    // string, e.g. "2 hosts"; "standby" while other border routers serve, "off"
    lv_subject_t *thread_srp_text;
    lv_subject_t
        *thread_in_bytes; // string, e.g. "1.2 MB", from the LAN into Thread since the start
    lv_subject_t *thread_out_bytes; // string, from Thread out to the LAN
    lv_subject_t *thread_in_pkts;
    lv_subject_t *thread_out_pkts;
    lv_subject_t *thread_ra_rx; // router advertisements on the LAN, received, sent and not sent
    lv_subject_t *thread_ra_tx;
    lv_subject_t *thread_ra_fail;
    lv_subject_t *thread_rs_rx; // router solicitations, the same
    lv_subject_t *thread_rs_tx;
    lv_subject_t *thread_rs_fail;
    lv_subject_t *thread_lan_routers; // the other routers on the LAN
#else
    lv_subject_t *thread_radio;  // int, 1 while there is a radio link to a parent: not on a router
    lv_subject_t *thread_parent; // int, 1 while the parent shows: not when it is the border router
    lv_subject_t *thread_mesh; // int, 1 while the way over the mesh shows: the same, not on a child
                               // of the border router
    lv_subject_t *thread_br;   // int, 1 while in the network and a border router serves it
    lv_subject_t *thread_no_br;           // int, 1 while in the network without a border router
    lv_subject_t *thread_parent_rssi;     // string, e.g. "-61 dBm", empty when unknown
    lv_subject_t *thread_parent_rloc16;   // string, e.g. "0x6400", empty while the parent hides
    lv_subject_t *thread_srp_client;      // int, 1 while the name is registered
    lv_subject_t *thread_srp_client_text; // string, "registered", "registering", "off"...
    lv_subject_t *thread_srp_service;     // string, e.g. "_http._tcp · port 80"
    lv_subject_t *thread_srp_server;      // string, the address of the SRP server it uses
    lv_subject_t *thread_nat64;           // int, 1 while the network has a NAT64 prefix
    lv_subject_t *thread_nat64_text;      // string, "available" or "none"
    lv_subject_t *thread_nat64_prefix;    // string, e.g. "64:ff9b::/96"
#endif
#endif
} ui_subjects_t;

// Builds the pages on the active screen of the default display
const ui_subjects_t *ui_create(void);

// The texts of the clock and the date subjects, the sizes in bytes with the ending zero
#define UI_PAGE_HOME_CLOCK_TEXT_SIZE 6 // "23:59"
#define UI_PAGE_HOME_DATE_TEXT_SIZE 32 // "Poniedziałek, 30 października"
void ui_page_home_clock_text(char *buf, size_t len, const struct tm *local);
void ui_page_home_date_text(char *buf, size_t len, const struct tm *local);

#ifdef __cplusplus
}
#endif
