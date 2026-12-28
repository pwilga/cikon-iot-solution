#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_check.h"
#include "esp_log.h"

#include "cmnd.h"
#include "config_manager.h"
#include "display.h"
#include "esp_lv_adapter.h"
#include "lv_demos.h" // IWYU pragma: keep
#include "lvgl.h"
#include "lvgl_adapter.h"
#if CONFIG_ENABLE_SUPERVISOR_NETWORK
#include "network_adapter.h"
#endif
#include "platform_services.h"
#if CONFIG_OPENTHREAD_ENABLED
#include "thread_data.h"
#endif
#include "ui.h"
#ifndef CONFIG_TOUCH_NONE
#include "touch.h"
#endif
#if CONFIG_ENABLE_SUPERVISOR_WEATHER
#include "weather_adapter.h"
#endif

#define TAG "cikon:adapter:lvgl"

// A clock before this has not been set yet
#define LVGL_ADAPTER_TIME_VALID 1600000000

static lv_display_t *lvgl_display = NULL;
static bool first_frame_done = false;
static const ui_subjects_t *lvgl_adapter_subjects = NULL;
// The weather knows the offset of local time, no time zone is set on the device
static int32_t lvgl_adapter_utc_offset = 0;
// The update of the weather on the screen
static time_t lvgl_adapter_weather_shown = 0;
// The least free DRAM since boot and when it dropped to it, 0 when that is not known
static size_t lvgl_adapter_dram_min = 0;
static time_t lvgl_adapter_dram_min_at = 0;

// A string subject notifies on every set, so it is set only when the text changes
static void lvgl_adapter_set_string(lv_subject_t *subject, const char *text) {
    if (strcmp(lv_subject_get_string(subject), text) != 0) {
        lv_subject_set_string(subject, text);
    }
}

#if CONFIG_ENABLE_SUPERVISOR_WEATHER
static void lvgl_adapter_show_weather(void) {
    weather_t weather;
    if (!weather_adapter_get(&weather) || weather.updated == lvgl_adapter_weather_shown) {
        return;
    }
    lvgl_adapter_weather_shown = weather.updated;
    lvgl_adapter_utc_offset = weather.utc_offset;

    const ui_subjects_t *s = lvgl_adapter_subjects;
    lv_subject_set_string(s->weather_text, weather.text ? weather.text : "");
    // Both enums go from the mildest to the worst in the same order
    lv_subject_set_int(s->weather_kind, (int32_t)weather.kind);
    lv_subject_set_int(s->night, weather.night);
    lv_subject_set_int(s->temp, weather.temp);
    lv_subject_set_int(s->feels, weather.feels);
    lv_subject_set_int(s->wind, weather.wind_kmh);
    lv_subject_set_int(s->wind_dir, weather.wind_deg);
    lv_subject_set_int(s->humidity, weather.humidity);
    lv_subject_set_int(s->pressure, weather.pressure);
    lv_subject_set_int(s->rain, weather.rain_pct);
    lv_subject_set_int(s->rain_mm, weather.rain_mm10);
    lv_subject_set_int(s->sunrise, weather.sunrise);
    lv_subject_set_int(s->sunset, weather.sunset);
    lv_subject_set_int(s->aqi, weather.aqi);
    lv_subject_set_int(s->pm25, weather.pm25);
    for (int i = 0; i < UI_FORECAST_DAYS && i < WEATHER_DAYS; i++) {
        if (!weather.days[i].valid) {
            continue;
        }
        // Both enums go from the mildest to the worst in the same order
        lv_subject_set_int(s->forecast_kind[i], (int32_t)weather.days[i].kind);
        lv_subject_set_int(s->forecast_max[i], weather.days[i].max);
        lv_subject_set_int(s->forecast_min[i], weather.days[i].min);
    }
    lv_subject_set_int(s->weather_ready, 1);
}
#endif

static void lvgl_adapter_show_time(void) {
    time_t now = time(NULL);
    if (now < LVGL_ADAPTER_TIME_VALID) {
        return;
    }
    now += lvgl_adapter_utc_offset;
    struct tm local;
    gmtime_r(&now, &local);

    const ui_subjects_t *s = lvgl_adapter_subjects;
    char clock[UI_PAGE_HOME_CLOCK_TEXT_SIZE];
    char date[UI_PAGE_HOME_DATE_TEXT_SIZE];
    ui_page_home_clock_text(clock, sizeof(clock), &local);
    ui_page_home_date_text(date, sizeof(date), &local);
    lvgl_adapter_set_string(s->clock, clock);
    lvgl_adapter_set_string(s->date, date);
    lv_subject_set_int(s->weekday, local.tm_wday);
}

#if CONFIG_ENABLE_SUPERVISOR_NETWORK
// The screen and the network adapter number the links the same way
_Static_assert(UI_NET_WIFI == ACTIVE_LINK_WIFI && UI_NET_ETHERNET == ACTIVE_LINK_ETHERNET &&
                   UI_NET_THREAD == ACTIVE_LINK_THREAD,
               "UI_NET_* and ACTIVE_LINK_* differ");

static void lvgl_adapter_show_networks(void) {
    network_adapter_links_t links;
    network_adapter_get_links(&links);
    lv_subject_set_int(lvgl_adapter_subjects->wifi_rssi, links.wifi_rssi);
    lv_subject_set_int(lvgl_adapter_subjects->net, links.active_links);
    lv_subject_set_int(lvgl_adapter_subjects->uplink, links.uplink);
    lv_subject_set_int(lvgl_adapter_subjects->uplink_up, (links.active_links & links.uplink) != 0);

    // The uplink stays while it is down, crossed out, so the Thread network of a border router is
    // not taken for it
    int32_t net = links.active_links;
    int32_t down = links.uplink & ~net;
    const ui_subjects_t *s = lvgl_adapter_subjects;
    lv_subject_set_int(s->net_none, net == 0 && down == 0);
    lv_subject_set_int(s->net_wifi, (net & UI_NET_WIFI) != 0);
    lv_subject_set_int(s->net_wifi_down, (down & UI_NET_WIFI) != 0);
    lv_subject_set_int(s->net_ethernet, (net & UI_NET_ETHERNET) != 0);
    lv_subject_set_int(s->net_ethernet_down, (down & UI_NET_ETHERNET) != 0);
    lv_subject_set_int(s->net_thread, (net & UI_NET_THREAD) != 0);
    lv_subject_set_int(s->net_thread_down, (down & UI_NET_THREAD) != 0);

    lvgl_adapter_set_string(lvgl_adapter_subjects->ssid, links.wifi_ssid);
    lvgl_adapter_set_string(lvgl_adapter_subjects->ip, links.ip);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    lv_subject_set_int(lvgl_adapter_subjects->thread_ethernet,
                       links.uplink == ACTIVE_LINK_ETHERNET);
#endif
}
#endif

static int32_t lvgl_adapter_radios(void) {
    static const struct {
        const char *feature;
        int32_t radio;
    } radios[] = {
        {"wifi", UI_RADIO_WIFI}, {"wifi6", UI_RADIO_WIFI_6}, {"bt", UI_RADIO_BT_CLASSIC},
        {"ble", UI_RADIO_BLE},   {"ble5", UI_RADIO_BLE_5},   {"ieee802154", UI_RADIO_IEEE802154},
    };
    int32_t bits = 0;
    for (const char **feature = get_chip_features(); *feature; feature++) {
        for (size_t i = 0; i < sizeof(radios) / sizeof(radios[0]); i++) {
            if (strcmp(*feature, radios[i].feature) == 0) {
                bits |= radios[i].radio;
            }
        }
    }
    return bits;
}

// What does not change while the device runs
static void lvgl_adapter_show_device_info(void) {
    const ui_subjects_t *s = lvgl_adapter_subjects;
    const device_info_t *info = get_device_info();
    const char *name = config_get()->dev_name;
    const char *idf = info->idf_version;

    lv_subject_set_string(s->device_name, name[0] ? name : info->id);
    lv_subject_set_string(s->device_id, info->id);
    lv_subject_set_string(s->version, info->app_version);
    lv_subject_set_string(s->idf_version, idf[0] == 'v' ? idf + 1 : idf);
    lv_subject_set_string(s->chip, info->chip);
    lv_subject_set_int(s->chip_rev, info->chip_rev); // IDF gives it as major * 100 + minor too
    lv_subject_set_int(s->cores, info->cores);
    lv_subject_set_int(s->flash_size, get_flash_size());
    lv_subject_set_int(s->dram_size, get_dram_size());
    lv_subject_set_int(s->psram_size, get_psram_size());
    lv_subject_set_int(s->radios, lvgl_adapter_radios());
}

// The least free DRAM since boot and when it dropped there: read every second, a lower value than a
// second ago dropped within that second. The first reading is from before the screen, its time is
// not known
static void lvgl_adapter_show_dram_min(time_t now) {
    const ui_subjects_t *s = lvgl_adapter_subjects;
    size_t least = get_dram_min_free_size();
    if (least != lvgl_adapter_dram_min) {
        bool seen = lvgl_adapter_dram_min != 0 && now >= LVGL_ADAPTER_TIME_VALID;
        lvgl_adapter_dram_min_at = seen ? now : 0;
        lvgl_adapter_dram_min = least;
        lv_subject_set_int(s->dram_min, least);
    }

    char text[48] = "";
    if (lvgl_adapter_dram_min_at != 0) {
        time_t at = lvgl_adapter_dram_min_at + lvgl_adapter_utc_offset;
        time_t today = now + lvgl_adapter_utc_offset;
        struct tm local;
        struct tm local_today;
        gmtime_r(&at, &local);
        gmtime_r(&today, &local_today);
        if (local.tm_yday == local_today.tm_yday && local.tm_year == local_today.tm_year) {
            snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
        } else {
            snprintf(text, sizeof(text), "%02d.%02d, %02d:%02d", local.tm_mday, local.tm_mon + 1,
                     local.tm_hour, local.tm_min);
        }
    }
    lvgl_adapter_set_string(s->dram_min_at, text);
}

// Every second, and every 10 seconds what changes slowly
static void lvgl_adapter_show_device(void) {
    static uint8_t lvgl_adapter_device_seconds = 0;
    const ui_subjects_t *s = lvgl_adapter_subjects;
    uint32_t uptime = get_uptime_s();
    time_t now = time(NULL);

    lv_subject_set_int(s->uptime, uptime);
    lv_subject_set_int(s->dram_free, get_dram_free_size());
    lv_subject_set_int(s->psram_free, get_psram_free_size());
    lvgl_adapter_show_dram_min(now);

    if (now >= LVGL_ADAPTER_TIME_VALID) {
        time_t boot = now - uptime + lvgl_adapter_utc_offset;
        struct tm local;
        gmtime_r(&boot, &local);
        char text[48];
        snprintf(text, sizeof(text), "%02d.%02d, %02d:%02d", local.tm_mday, local.tm_mon + 1,
                 local.tm_hour, local.tm_min);
        lvgl_adapter_set_string(s->boot_time, text);
    }

    if (lvgl_adapter_device_seconds++ % 10 != 0) {
        return;
    }
    size_t used = 0;
    size_t total = 0;
    if (get_fs_info(&used, &total)) {
        lv_subject_set_int(s->fs_used, used);
        lv_subject_set_int(s->fs_size, total);
    }
    float temp = 0;
    if (get_chip_temp(&temp)) {
        lv_subject_set_int(s->chip_temp, lroundf(temp));
    }
    lv_subject_set_int(s->cpu_mhz, get_cpu_freq_mhz());
    // It walks the heap, no need every second
    lv_subject_set_int(s->dram_block, get_dram_largest_free_block());
}

#if CONFIG_OPENTHREAD_ENABLED
// Two hex digits for each byte
static void lvgl_adapter_hex(char *buf, const uint8_t *bytes, size_t len) {
    for (size_t i = 0; i < len; i++) {
        snprintf(&buf[i * 2], 3, "%02x", bytes[i]);
    }
}

#if !CONFIG_OPENTHREAD_BORDER_ROUTER
// A child's RLOC16 is its parent's with the child ID in the low bits, so the parent is known from
// the child's RLOC address. -1 without one
static int32_t lvgl_adapter_parent_rloc16(const thread_data_t *data) {
    for (uint8_t i = 0; i < data->addresses_num; i++) {
        const char *type = data->address_types[i];
        if (type && strcmp(type, "rloc") == 0) {
            const uint8_t *rloc = data->addresses[i].bytes;
            return ((rloc[14] << 8) | rloc[15]) & 0xfc00;
        }
    }
    return -1;
}
#endif

#if CONFIG_OPENTHREAD_BORDER_ROUTER && CONFIG_THREAD_TELE_COUNTERS
// "512 B", "12.4 KB", "77.8 MB"
static void lvgl_adapter_bytes_text(char *buf, size_t len, uint64_t bytes) {
    static const char *const units[] = {"KB", "MB", "GB"};
    if (bytes < 1024) {
        snprintf(buf, len, "%u B", (unsigned)bytes);
        return;
    }

    int unit = 0;
    uint64_t scale = 1024;
    while (unit < 2 && bytes >= scale * 1024) {
        scale *= 1024;
        unit++;
    }
    uint64_t tenths = bytes * 10 / scale;
    snprintf(buf, len, "%lu.%lu %s", (unsigned long)(tenths / 10), (unsigned long)(tenths % 10),
             units[unit]);
}

// "→ 2.1 KB/s · ← 0.4 KB/s": what went through the border router since the previous call. Empty
// the first time and when the counters went back
static void lvgl_adapter_rate_text(char *buf, size_t len, uint64_t out_bytes, uint64_t in_bytes) {
    static bool lvgl_adapter_rate_known = false;
    static uint64_t lvgl_adapter_rate_out = 0;
    static uint64_t lvgl_adapter_rate_in = 0;
    static uint32_t lvgl_adapter_rate_tick = 0;
    uint32_t ms = lv_tick_elaps(lvgl_adapter_rate_tick);

    buf[0] = '\0';
    if (lvgl_adapter_rate_known && ms > 0 && out_bytes >= lvgl_adapter_rate_out &&
        in_bytes >= lvgl_adapter_rate_in) {
        char out[16];
        char in[16];
        lvgl_adapter_bytes_text(out, sizeof(out), (out_bytes - lvgl_adapter_rate_out) * 1000 / ms);
        lvgl_adapter_bytes_text(in, sizeof(in), (in_bytes - lvgl_adapter_rate_in) * 1000 / ms);
        snprintf(buf, len, "\xE2\x86\x92 %s/s \xC2\xB7 \xE2\x86\x90 %s/s", out, in);
    }
    lvgl_adapter_rate_known = true;
    lvgl_adapter_rate_out = out_bytes;
    lvgl_adapter_rate_in = in_bytes;
    lvgl_adapter_rate_tick = lv_tick_get();
}
#endif

#if CONFIG_THREAD_TELE_COUNTERS
// "· 3.1 %", the share of a count in a total. Empty without a total
static void lvgl_adapter_share_text(lv_subject_t *subject, uint32_t part, uint32_t total) {
    char buf[16] = "";
    if (total > 0) {
        uint64_t tenths = (uint64_t)part * 1000 / total;
        snprintf(buf, sizeof(buf), "\xC2\xB7 %lu.%lu %%", (unsigned long)(tenths / 10),
                 (unsigned long)(tenths % 10));
    }
    lvgl_adapter_set_string(subject, buf);
}

// The counters of the radio, of the IP packets, of the mesh and of the message buffers
static void lvgl_adapter_show_thread_counters(const ui_subjects_t *s, const thread_data_t *data) {
    lv_subject_set_int(s->thread_mac_tx, (int32_t)data->mac.tx_total);
    lv_subject_set_int(s->thread_mac_retry, (int32_t)data->mac.tx_retry);
    lvgl_adapter_share_text(s->thread_mac_retry_pct, data->mac.tx_retry, data->mac.tx_total);
    lv_subject_set_int(s->thread_mac_no_ack, (int32_t)data->mac.tx_max_retry);
    lv_subject_set_int(s->thread_mac_cca, (int32_t)data->mac.tx_err_cca);
    lvgl_adapter_share_text(s->thread_mac_cca_pct, data->mac.cca_fail, UINT16_MAX);
    lv_subject_set_int(s->thread_mac_busy, (int32_t)data->mac.tx_err_busy);
    lvgl_adapter_share_text(s->thread_mac_busy_pct, data->mac.tx_err_busy, data->mac.tx_total);
    lv_subject_set_int(s->thread_mac_rx, (int32_t)data->mac.rx_total);
    lv_subject_set_int(s->thread_mac_fcs, (int32_t)data->mac.rx_err_fcs);

    lv_subject_set_int(s->thread_ip_tx_ok, (int32_t)data->ip.tx_ok);
    lv_subject_set_int(s->thread_ip_tx_fail, (int32_t)data->ip.tx_fail);
    lv_subject_set_int(s->thread_ip_rx_ok, (int32_t)data->ip.rx_ok);
    lv_subject_set_int(s->thread_ip_rx_fail, (int32_t)data->ip.rx_fail);

    lv_subject_set_int(s->thread_mle_detached, data->mle.detached);
    lv_subject_set_int(s->thread_mle_partitions, data->mle.partition_changes);
    lv_subject_set_int(s->thread_mle_parent_changes, data->mle.parent_changes);
    lv_subject_set_int(s->thread_mle_router, data->mle.router);
    lv_subject_set_int(s->thread_mle_leader, data->mle.leader);

    uint16_t total = data->buffers.total;
    lv_subject_set_int(s->thread_buffers_free, data->buffers.free);
    lv_subject_set_int(s->thread_buffers_peak, data->buffers.max_used);
    lv_subject_set_int(s->thread_buffers_used_pct,
                       total ? (total - data->buffers.free) * 100 / total : 0);
    lv_subject_set_int(s->thread_buffers_peak_pct,
                       total ? data->buffers.max_used * 100 / total : 0);

#if CONFIG_OPENTHREAD_BORDER_ROUTER
    static const char *const routing[] = {"off", "off", "stopped", "running"};
    char buf[48];
    lv_subject_set_int(s->thread_routing, data->br.state == 3);
    lvgl_adapter_set_string(s->thread_routing_text,
                            data->br.state < 4 ? routing[data->br.state] : "");
    lv_subject_set_int(s->thread_srp, data->br.srp == 1);
    if (data->br.srp == 1) {
        snprintf(buf, sizeof(buf), "%u %s", data->devices_num,
                 data->devices_num == 1 ? "host" : "hosts");
    } else {
        snprintf(buf, sizeof(buf), "%s", data->br.srp == 2 ? "standby" : "off");
    }
    lvgl_adapter_set_string(s->thread_srp_text, buf);

    lvgl_adapter_bytes_text(buf, sizeof(buf), data->br.in_bytes);
    lvgl_adapter_set_string(s->thread_in_bytes, buf);
    lvgl_adapter_bytes_text(buf, sizeof(buf), data->br.out_bytes);
    lvgl_adapter_set_string(s->thread_out_bytes, buf);
    lv_subject_set_int(s->thread_in_pkts, (int32_t)data->br.in_pkts);
    lv_subject_set_int(s->thread_out_pkts, (int32_t)data->br.out_pkts);
    lv_subject_set_int(s->thread_ra_rx, (int32_t)data->br.ra_rx);
    lv_subject_set_int(s->thread_ra_tx, (int32_t)data->br.ra_tx);
    lv_subject_set_int(s->thread_ra_fail, (int32_t)data->br.ra_tx_fail);
    lv_subject_set_int(s->thread_rs_rx, (int32_t)data->br.rs_rx);
    lv_subject_set_int(s->thread_rs_tx, (int32_t)data->br.rs_tx);
    lv_subject_set_int(s->thread_rs_fail, (int32_t)data->br.rs_tx_fail);
    lv_subject_set_int(s->thread_lan_routers, data->br.routers);
#endif
}
#endif

// The Thread page: the network state as it is now. Every second until the first state, then every
// 10 seconds
static void lvgl_adapter_show_thread(void) {
    static const char *const roles[] = {"Disabled", "Detached", "Child", "Router", "Leader"};
    static uint8_t lvgl_adapter_thread_wait = 0;
    if (lvgl_adapter_thread_wait > 0) {
        lvgl_adapter_thread_wait--;
        return;
    }

    const thread_data_t *data = thread_data_lock();
    if (data == NULL) {
        return;
    }
    lvgl_adapter_thread_wait = 9;

    const ui_subjects_t *s = lvgl_adapter_subjects;
    char buf[48];
    bool joined = data->has_dataset;
    bool attached = joined && data->role >= 2;

    lvgl_adapter_set_string(s->thread_role, data->role < 5 ? roles[data->role] : "");
    lvgl_adapter_set_string(s->thread_network, data->network);
    lv_subject_set_int(s->thread_channel, data->channel);
    lv_subject_set_int(s->thread_panid, data->panid);
    lvgl_adapter_hex(buf, data->ext_panid, sizeof(data->ext_panid));
    lvgl_adapter_set_string(s->thread_xpan, buf);
    lv_subject_set_int(s->thread_partition, (int32_t)data->partition_id);
    lvgl_adapter_hex(buf, data->eui64, sizeof(data->eui64));
    lvgl_adapter_set_string(s->thread_eui64, buf);
    buf[0] = '\0';
    if (data->tx_power != THREAD_DATA_DBM_INVALID) {
        snprintf(buf, sizeof(buf), "%+d dBm", data->tx_power);
    }
    lvgl_adapter_set_string(s->thread_tx_power, buf);
    buf[0] = '\0';
    if (data->omr_length != 0) {
        ipv6_address_text(buf, sizeof(buf), &data->omr);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
        if (!data->omr_own) {
            strlcat(buf, " (other)", sizeof(buf));
        }
#endif
    }
    lvgl_adapter_set_string(s->thread_omr, buf);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    lv_subject_set_int(s->thread_omr_own, data->omr_own);
#endif

#if CONFIG_THREAD_TELE_COUNTERS
    lvgl_adapter_show_thread_counters(s, data);
#endif

#if CONFIG_OPENTHREAD_BORDER_ROUTER
    buf[0] = '\0';
#if CONFIG_THREAD_TELE_COUNTERS
    lvgl_adapter_rate_text(buf, sizeof(buf), data->br.out_bytes, data->br.in_bytes);
#endif
    lvgl_adapter_set_string(s->thread_traffic, buf);
#else
    // A child of the border router itself shows no parent and no way over the mesh; a router has
    // no radio link to a parent. Out of the network all of them show, searching
    bool child = attached && data->role == 2;
    int32_t parent_rloc16 = child ? lvgl_adapter_parent_rloc16(data) : -1;
    bool separate = child && parent_rloc16 != data->br_rloc16;
    lv_subject_set_int(s->thread_radio, !attached || child);
    lv_subject_set_int(s->thread_parent, !attached || separate);
    lv_subject_set_int(s->thread_mesh, !child || separate);
    // A border router publishes the OMR prefix: without one the network has none
    bool br = attached && data->omr_length != 0;
    lv_subject_set_int(s->thread_br, br);
    lv_subject_set_int(s->thread_no_br, attached && !br);

    buf[0] = '\0';
#if CONFIG_THREAD_TELE_COUNTERS
    if (child && data->parent_rssi != THREAD_DATA_DBM_INVALID) {
        snprintf(buf, sizeof(buf), "%d dBm", data->parent_rssi);
    }
#endif
    lvgl_adapter_set_string(s->thread_parent_rssi, buf);
    buf[0] = '\0';
    if (separate && parent_rloc16 >= 0) {
        snprintf(buf, sizeof(buf), "0x%04x", (unsigned)parent_rloc16);
    }
    lvgl_adapter_set_string(s->thread_parent_rloc16, buf);

#if CONFIG_OPENTHREAD_SRP_CLIENT
    lv_subject_set_int(s->thread_srp_client, data->srp.running && data->srp.state == 6);
    lvgl_adapter_set_string(s->thread_srp_client_text, thread_data_srp_state_text(data));
    buf[0] = '\0';
    if (data->srp.service) {
        snprintf(buf, sizeof(buf), "%s \xC2\xB7 port %u", data->srp.service,
                 data->srp.service_port);
    }
    lvgl_adapter_set_string(s->thread_srp_service, buf);
    ipv6_address_text(buf, sizeof(buf), &data->srp.server);
    lvgl_adapter_set_string(s->thread_srp_server, buf);
#endif

    bool nat64 = data->nat64_length > 0;
    lv_subject_set_int(s->thread_nat64, nat64);
    lvgl_adapter_set_string(s->thread_nat64_text, nat64 ? "available" : "none");
    ipv6_prefix_text(buf, sizeof(buf), &data->nat64, data->nat64_length);
    lvgl_adapter_set_string(s->thread_nat64_prefix, buf);
#endif

    lv_subject_set_int(s->thread_joined, joined);
    lv_subject_set_int(s->thread_attached, attached);
    lv_subject_set_int(s->thread_known, 1);
    thread_data_unlock();
}
#endif

// The page asks for it, the supervisor's command does it, as from the web page
static void lvgl_adapter_restart_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    if (lv_subject_get_int(subject) == 1) {
        cmnd_submit("restart", "{}");
    }
}

#if CONFIG_OPENTHREAD_ENABLED
// The page asks for it, the command of cikon_thread does it, as from the web page
static void lvgl_adapter_thread_leave_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    if (lv_subject_get_int(subject) == 1) {
        cmnd_submit("thread_forget", "{}");
    }
}
#endif

// The screen pulls what it shows, in the LVGL task
static void lvgl_adapter_tick(lv_timer_t *timer) {
    (void)timer;
    if (lvgl_adapter_subjects == NULL) { // a demo is on instead of the screen
        return;
    }
#if CONFIG_ENABLE_SUPERVISOR_WEATHER
    lvgl_adapter_show_weather();
#endif
    lvgl_adapter_show_time();
#if CONFIG_ENABLE_SUPERVISOR_NETWORK
    lvgl_adapter_show_networks();
#endif
    lvgl_adapter_show_device();
#if CONFIG_OPENTHREAD_ENABLED
    lvgl_adapter_show_thread();
#endif
}

// Runs in the LVGL task
static void lvgl_adapter_start_screen(void *arg) {
    (void)arg;
#if CONFIG_LV_USE_DEMO_BENCHMARK // turns the widgets demo on too, so it is checked first
    lv_demo_benchmark();
#elif CONFIG_LV_USE_DEMO_MUSIC
    lv_demo_music();
#elif CONFIG_LV_USE_DEMO_STRESS
    lv_demo_stress();
#elif CONFIG_LV_USE_DEMO_WIDGETS
    lv_demo_widgets();
#else
    lvgl_adapter_subjects = ui_create();
    lv_subject_add_observer(lvgl_adapter_subjects->restart, lvgl_adapter_restart_cb, NULL);
#if CONFIG_OPENTHREAD_ENABLED
    lv_subject_add_observer(lvgl_adapter_subjects->thread_leave, lvgl_adapter_thread_leave_cb,
                            NULL);
#endif
    lvgl_adapter_show_device_info();
#endif
    lvgl_adapter_tick(lv_timer_create(lvgl_adapter_tick, 1000, NULL));
}

// The backlight goes on once there is a frame, so the screen does not light up with nothing on it
static void lvgl_adapter_on_first_frame(lv_event_t *event) {
    (void)event;
    if (first_frame_done) {
        return;
    }
    first_frame_done = true;

    const char *backlight = display_get_info()->backlight;
    if (backlight) {
        cmnd_submit(backlight, "{\"on\":true}");
    }
}

// The screen works without touch, so a failure is only logged
static void lvgl_adapter_init_touch(const display_info_t *info) {
#ifndef CONFIG_TOUCH_NONE
    if (touch_init(info->width, info->height) != ESP_OK) {
        ESP_LOGE(TAG, "Touch init failed");
        return;
    }

    esp_lv_adapter_touch_config_t touch_config =
        ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(lvgl_display, touch_get_handle());
    if (!esp_lv_adapter_register_touch(&touch_config)) {
        ESP_LOGE(TAG, "Touch registration failed");
        touch_shutdown();
    }
#else
    (void)info;
#endif
}

static esp_err_t lvgl_adapter_init(void) {
    if (lvgl_display) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = display_init();
    if (ret != ESP_OK) {
        return ret;
    }
    const display_info_t *info = display_get_info();

    esp_lv_adapter_config_t adapter_config = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    // ThorVG draws the Lottie icon in this task and needs a large stack, PSRAM keeps it out of
    // internal RAM
    adapter_config.task_stack_size = 32 * 1024;
    adapter_config.stack_in_psram = true;
    ESP_GOTO_ON_ERROR(esp_lv_adapter_init(&adapter_config), fail_display, TAG, "LVGL init failed");

    esp_lv_adapter_display_config_t display_config = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
        info->panel, NULL, info->width, info->height, ESP_LV_ADAPTER_ROTATE_0);
    // The library's mode decides how many frames it takes from the panel, so it follows
    // display.yaml: three with a draw buffer of its own, or two that LVGL draws into directly
    display_config.tear_avoid_mode = info->frame_buffers == 2
                                         ? ESP_LV_ADAPTER_TEAR_AVOID_MODE_DOUBLE_DIRECT
                                         : ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;
    // The draw buffer of the three frame mode holds the whole screen. The library tries internal
    // RAM first, logs that it failed and then takes PSRAM.
    display_config.profile.use_psram = true;
    display_config.profile.buffer_height = info->height;

    lvgl_display = esp_lv_adapter_register_display(&display_config);
    ESP_GOTO_ON_FALSE(lvgl_display, ESP_FAIL, fail_lvgl, TAG, "Display registration failed");

    first_frame_done = false;
    lv_display_add_event_cb(lvgl_display, lvgl_adapter_on_first_frame, LV_EVENT_RENDER_READY, NULL);
    lv_async_call(lvgl_adapter_start_screen, NULL);
    lvgl_adapter_init_touch(info);

    ESP_GOTO_ON_ERROR(esp_lv_adapter_start(), fail_lvgl, TAG, "LVGL task start failed");
    return ESP_OK;

fail_lvgl:
    esp_lv_adapter_deinit();
    lvgl_display = NULL;
#ifndef CONFIG_TOUCH_NONE
    touch_shutdown();
#endif
fail_display:
    display_shutdown();
    return ret;
}

static esp_err_t lvgl_adapter_shutdown(void) {
    if (!lvgl_display) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_RETURN_ON_ERROR(esp_lv_adapter_deinit(), TAG, "LVGL deinit failed");
    lvgl_display = NULL;
    lvgl_adapter_subjects = NULL;
    lvgl_adapter_weather_shown = 0;
#ifndef CONFIG_TOUCH_NONE
    touch_shutdown(); // LVGL is done with it, the deinit above unregistered it
#endif
    return display_shutdown();
}

supervisor_platform_adapter_t lvgl_adapter = {
    .name = "lvgl",
    .init = lvgl_adapter_init,
    .shutdown = lvgl_adapter_shutdown,
};
