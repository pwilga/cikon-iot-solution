#include <time.h>

#include "mock.h"

#if CONFIG_OPENTHREAD_ENABLED
// What the Thread page shows. Building with another SIMULATOR_THREAD shows the others, with
// SIMULATOR_THREAD_ETHERNET 1 a border router has Ethernet for its LAN
enum {
    SIMULATOR_THREAD_NO_DATASET,
    SIMULATOR_THREAD_DETACHED,
    SIMULATOR_THREAD_CHILD,
    SIMULATOR_THREAD_CHILD_OF_BR,
    SIMULATOR_THREAD_ROUTER,
};
#ifndef SIMULATOR_THREAD
#if CONFIG_OPENTHREAD_BORDER_ROUTER
#define SIMULATOR_THREAD SIMULATOR_THREAD_ROUTER
#else
#define SIMULATOR_THREAD SIMULATOR_THREAD_CHILD
#endif
#endif
#ifndef SIMULATOR_THREAD_ETHERNET
#define SIMULATOR_THREAD_ETHERNET 0
#endif

// A border router, or a device in a network: the numbers of real ones
static void simulator_mock_thread(const ui_subjects_t *subjects) {
    int scenario = SIMULATOR_THREAD;
    bool joined = scenario != SIMULATOR_THREAD_NO_DATASET;
    bool attached = scenario >= SIMULATOR_THREAD_CHILD;
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    lv_subject_set_string(subjects->thread_role, attached ? "Leader" : "Detached");
#else
    bool child = scenario == SIMULATOR_THREAD_CHILD || scenario == SIMULATOR_THREAD_CHILD_OF_BR;
    lv_subject_set_string(subjects->thread_role,
                          child ? "Child" : (attached ? "Router" : "Detached"));
#endif
    lv_subject_set_string(subjects->thread_network, "cikon-thread");
    lv_subject_set_int(subjects->thread_channel, 16);
    lv_subject_set_int(subjects->thread_panid, 0x4f6c);
    lv_subject_set_string(subjects->thread_xpan, "d31d6ee3235cc5cc");
    lv_subject_set_int(subjects->thread_partition, 584151820);
    lv_subject_set_string(subjects->thread_eui64, "744dbdfffe64a7ee");
    lv_subject_set_string(subjects->thread_tx_power, "+20 dBm");
    lv_subject_set_string(subjects->thread_omr, "fd69:ed26:f62a:1::");
    lv_subject_set_int(subjects->thread_mac_tx, 12340);
    lv_subject_set_int(subjects->thread_mac_retry, 382);
    lv_subject_set_string(subjects->thread_mac_retry_pct, "\xC2\xB7 3.0 %");
    lv_subject_set_int(subjects->thread_mac_no_ack, 3);
    lv_subject_set_int(subjects->thread_mac_cca, 12);
    lv_subject_set_string(subjects->thread_mac_cca_pct, "\xC2\xB7 0.0 %");
    lv_subject_set_int(subjects->thread_mac_busy, 0);
    lv_subject_set_string(subjects->thread_mac_busy_pct, "\xC2\xB7 0.0 %");
    lv_subject_set_int(subjects->thread_mac_rx, 15112);
    lv_subject_set_int(subjects->thread_mac_fcs, 41);
    lv_subject_set_int(subjects->thread_ip_tx_ok, 8210);
    lv_subject_set_int(subjects->thread_ip_tx_fail, 3);
    lv_subject_set_int(subjects->thread_ip_rx_ok, 9004);
    lv_subject_set_int(subjects->thread_ip_rx_fail, 0);
    lv_subject_set_int(subjects->thread_mle_detached, 1);
    lv_subject_set_int(subjects->thread_mle_partitions, 0);
    lv_subject_set_int(subjects->thread_mle_router, 1);
    lv_subject_set_int(subjects->thread_mle_leader, 1);
    lv_subject_set_int(subjects->thread_buffers_free, 112);
    lv_subject_set_int(subjects->thread_buffers_peak, 38);
    lv_subject_set_int(subjects->thread_buffers_used_pct, 20);
    lv_subject_set_int(subjects->thread_buffers_peak_pct, 27);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    lv_subject_set_int(subjects->thread_mle_parent_changes, 0);
    lv_subject_set_string(subjects->thread_traffic,
                          "\xE2\x86\x92 2.1 KB/s \xC2\xB7 \xE2\x86\x90 0.4 KB/s");
    lv_subject_set_int(subjects->thread_ethernet, SIMULATOR_THREAD_ETHERNET);
    lv_subject_set_int(subjects->thread_omr_own, 1);
    lv_subject_set_int(subjects->thread_routing, 1);
    lv_subject_set_string(subjects->thread_routing_text, "running");
    lv_subject_set_int(subjects->thread_srp, 0);
    lv_subject_set_string(subjects->thread_srp_text, "standby");
    lv_subject_set_string(subjects->thread_in_bytes, "1.2 MB");
    lv_subject_set_string(subjects->thread_out_bytes, "340.0 KB");
    lv_subject_set_int(subjects->thread_in_pkts, 3410);
    lv_subject_set_int(subjects->thread_out_pkts, 1204);
    lv_subject_set_int(subjects->thread_ra_rx, 37);
    lv_subject_set_int(subjects->thread_ra_tx, 412);
    lv_subject_set_int(subjects->thread_ra_fail, 0);
    lv_subject_set_int(subjects->thread_rs_rx, 12);
    lv_subject_set_int(subjects->thread_rs_tx, 3);
    lv_subject_set_int(subjects->thread_rs_fail, 0);
    lv_subject_set_int(subjects->thread_lan_routers, 3);
#else
    lv_subject_set_int(subjects->thread_mle_parent_changes, 2);
    bool separate = scenario == SIMULATOR_THREAD_CHILD;
    lv_subject_set_int(subjects->thread_radio, !attached || child);
    lv_subject_set_int(subjects->thread_parent, !attached || separate);
    lv_subject_set_int(subjects->thread_mesh, !child || separate);
    lv_subject_set_string(subjects->thread_parent_rssi, child ? "-61 dBm" : "");
    lv_subject_set_string(subjects->thread_parent_rloc16, child ? "0x6400" : "");
    lv_subject_set_int(subjects->thread_br, attached);
    lv_subject_set_int(subjects->thread_no_br, 0);
    lv_subject_set_int(subjects->thread_srp_client, attached);
    lv_subject_set_string(subjects->thread_srp_client_text, attached ? "registered" : "off");
    lv_subject_set_string(subjects->thread_srp_service, "_http._tcp \xC2\xB7 port 80");
    lv_subject_set_string(subjects->thread_srp_server,
                          attached ? "fd8e:1c3a:5b20:0:9a4f:21ff:fe7c:5d10" : "");
    lv_subject_set_int(subjects->thread_nat64, attached);
    lv_subject_set_string(subjects->thread_nat64_text, attached ? "available" : "none");
    lv_subject_set_string(subjects->thread_nat64_prefix, attached ? "64:ff9b::/96" : "");
#endif
    lv_subject_set_int(subjects->thread_joined, joined);
    lv_subject_set_int(subjects->thread_attached, attached);
    lv_subject_set_int(subjects->thread_known, 1);
}
#endif

static void simulator_mock_clock_cb(lv_timer_t *timer) {
    const ui_subjects_t *subjects = lv_timer_get_user_data(timer);
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    char clock[UI_PAGE_HOME_CLOCK_TEXT_SIZE];
    char date[UI_PAGE_HOME_DATE_TEXT_SIZE];
    ui_page_home_clock_text(clock, sizeof(clock), &local);
    ui_page_home_date_text(date, sizeof(date), &local);
    lv_subject_set_string(subjects->clock, clock);
    lv_subject_set_string(subjects->date, date);
    lv_subject_set_int(subjects->weekday, local.tm_wday);
}

// Sample weather, networks and buttons, the screen starts empty
static void simulator_mock_samples(const ui_subjects_t *subjects) {
    static const int forecast[UI_FORECAST_DAYS][3] = {
        {UI_WEATHER_PARTLY, 4, -1}, {UI_WEATHER_CLOUDY, 2, -2}, {UI_WEATHER_SNOW, 0, -4},
        {UI_WEATHER_RAIN, 3, 0},    {UI_WEATHER_CLEAR, 5, -1},
    };
    lv_subject_set_int(subjects->net, UI_NET_WIFI | UI_NET_THREAD);
    lv_subject_set_int(subjects->uplink, UI_NET_WIFI);
    lv_subject_set_int(subjects->uplink_up, 1);
    lv_subject_set_int(subjects->wifi_rssi, -58);
    lv_subject_set_int(subjects->net_none, 0);
    lv_subject_set_int(subjects->net_wifi, 1);
    lv_subject_set_int(subjects->net_thread, 1);
    lv_subject_set_string(subjects->weather_text, "Częściowo pochmurno");
    lv_subject_set_int(subjects->weather_kind, UI_WEATHER_PARTLY);
    lv_subject_set_int(subjects->temp, 3);
    lv_subject_set_int(subjects->feels, -1);
    lv_subject_set_int(subjects->wind, 18);
    lv_subject_set_int(subjects->wind_dir, 225);
    lv_subject_set_int(subjects->humidity, 81);
    lv_subject_set_int(subjects->pressure, 1014);
    lv_subject_set_int(subjects->rain, 30);
    lv_subject_set_int(subjects->rain_mm, 12);
    lv_subject_set_int(subjects->sunrise, 7 * 60 + 42);
    lv_subject_set_int(subjects->sunset, 15 * 60 + 25);
    lv_subject_set_int(subjects->aqi, 3);
    lv_subject_set_int(subjects->pm25, 30);
    for (int i = 0; i < UI_FORECAST_DAYS; i++) {
        lv_subject_set_int(subjects->forecast_kind[i], forecast[i][0]);
        lv_subject_set_int(subjects->forecast_max[i], forecast[i][1]);
        lv_subject_set_int(subjects->forecast_min[i], forecast[i][2]);
    }
    lv_subject_set_int(subjects->weather_ready, 1);
    lv_subject_set_int(subjects->lamp, 1);
    lv_subject_set_int(subjects->strip, 1);

    lv_subject_set_string(subjects->device_name, "s31dev");
    lv_subject_set_string(subjects->device_id, "A1B2C3D4E5F6");
    lv_subject_set_string(subjects->version, "v1.4.2");
    lv_subject_set_string(subjects->idf_version, "6.1.1");
    lv_subject_set_string(subjects->boot_time, "16.12, 08:12");
    lv_subject_set_int(subjects->uptime, (3 * 24 + 4) * 3600 + 17 * 60);
    lv_subject_set_int(subjects->dram_size, 512 * 1024);
    lv_subject_set_int(subjects->dram_free, 182 * 1024);
    lv_subject_set_int(subjects->dram_min, 138 * 1024);
    lv_subject_set_string(subjects->dram_min_at, "14:05");
    lv_subject_set_int(subjects->dram_block, 110 * 1024);
    lv_subject_set_int(subjects->psram_size, 16 * 1024 * 1024);
    lv_subject_set_int(subjects->psram_free, 13002342);
    lv_subject_set_int(subjects->fs_size, 1536 * 1024);
    lv_subject_set_int(subjects->fs_used, 120 * 1024);
    lv_subject_set_string(subjects->chip, "ESP32-S31");
    lv_subject_set_int(subjects->chip_rev, 1);
    lv_subject_set_int(subjects->cores, 2);
    lv_subject_set_int(subjects->cpu_mhz, 320);
    lv_subject_set_int(subjects->chip_temp, 41);
    lv_subject_set_int(subjects->radios, UI_RADIO_WIFI | UI_RADIO_WIFI_6 | UI_RADIO_BT_CLASSIC |
                                             UI_RADIO_BLE | UI_RADIO_BLE_5 | UI_RADIO_IEEE802154);
    lv_subject_set_int(subjects->flash_size, 16 * 1024 * 1024);
    lv_subject_set_string(subjects->ssid, "jasnaiot");
    lv_subject_set_string(subjects->ip, "192.168.1.42");
}

void simulator_mock_start(const ui_subjects_t *subjects) {
    simulator_mock_samples(subjects);
    lv_timer_t *timer = lv_timer_create(simulator_mock_clock_cb, 1000, (void *)subjects);
    lv_timer_ready(timer);
#if CONFIG_OPENTHREAD_ENABLED
    simulator_mock_thread(subjects);
#endif
}
