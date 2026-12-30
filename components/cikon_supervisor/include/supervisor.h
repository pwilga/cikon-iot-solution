#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/event_groups.h"
#include "freertos/queue.h"

#include "cmnd.h"
#include "tele.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Supervisor interval stages
 */
typedef enum {
    SUPERVISOR_INTERVAL_1S,
    SUPERVISOR_INTERVAL_2S,
    SUPERVISOR_INTERVAL_5S,
    SUPERVISOR_INTERVAL_10S,
    SUPERVISOR_INTERVAL_30S,
    SUPERVISOR_INTERVAL_60S,
    SUPERVISOR_INTERVAL_5M,
    SUPERVISOR_INTERVAL_10M,
    SUPERVISOR_INTERVAL_2H,
    SUPERVISOR_INTERVAL_12H,
    SUPERVISOR_INTERVAL_COUNT
} supervisor_interval_stage_t;

/**
 * @brief Where an adapter starts among the others
 *
 * The adapters start, and get the events and the intervals, from EARLY to LAST, those of one
 * order as they were registered. An adapter that leaves the order out is NORMAL.
 */
typedef enum : int8_t {
    SUPERVISOR_ORDER_EARLY = -1, // before the rest, e.g. relays back in their state at once
    SUPERVISOR_ORDER_NORMAL = 0, // the default: nothing to wait for
    SUPERVISOR_ORDER_LATE,       // after the adapters it uses
    SUPERVISOR_ORDER_LAST,       // the glue of one device, after all it uses
} supervisor_order_t;

/**
 * @brief Platform adapter interface for supervisor
 *
 * Allows supervisor to work with different platforms (network, zigbee, thread, matter)
 * without knowing platform-specific details. Each platform implements this interface.
 */
typedef struct {

    const char *name;

    /**
     * @brief Enable this adapter in safe mode
     * If false (default), adapter is skipped when safe mode is active.
     * Only critical adapters (network) should set this to true.
     */
    bool enable_in_safe_mode;

    /**
     * @brief Where the adapter starts among the others, NORMAL when left out
     * Right after the bool, it takes a byte the struct already had as padding.
     */
    supervisor_order_t order;

    /**
     * @brief Initialize platform-specific resources
     * Called during supervisor startup or when adapter is enabled at runtime.
     * @return ESP_OK on success, ESP_ERR_INVALID_STATE if already initialized
     */
    esp_err_t (*init)(void);

    /**
     * @brief Shutdown platform gracefully
     * Called before restart, power down, or when adapter is disabled at runtime.
     * @return ESP_OK on success, ESP_ERR_INVALID_STATE if already shut down
     */
    esp_err_t (*shutdown)(void);

    /**
     * @brief Handle platform events
     * @param bits Event bits set by platform (TIME_SYNCED, NETWORK_READY, etc.)
     */
    void (*on_event)(EventBits_t bits);

    /**
     * @brief Handle cyclic intervals
     * @param stage Interval stage (1s, 5s, 60s, 5m, 10m, 2h, 12h)
     */
    void (*on_interval)(supervisor_interval_stage_t stage);

    /**
     * @brief Telemetry appenders group (NULL-terminated)
     * Array of tele_entry_t defining telemetry sources for this adapter.
     * Supervisor automatically registers these during adapter registration.
     */
    const tele_entry_t *tele_group;

    /**
     * @brief On-demand telemetry appenders group (NULL-terminated)
     * Like tele_group, but left out of the whole telemetry and built only when asked for by name.
     */
    const tele_entry_t *tele_on_demand_group;

    /**
     * @brief Command handlers group (NULL-terminated)
     * Array of command_entry_t defining commands for this adapter.
     * Supervisor automatically registers these during adapter registration.
     */
    const command_entry_t *cmnd_group;

    /**
     * @brief Optional metadata (NULL if unused)
     * Platform-specific metadata (e.g., HA entities, Zigbee endpoints).
     * Format determined by metadata magic signature.
     */
    const void *metadata;

} supervisor_platform_adapter_t;

/**
 * @brief Register platform adapter, in its place in the start order
 * @param adapter Pointer to adapter instance (must remain valid)
 * @return ESP_OK on success, ESP_ERR_NO_MEM if too many adapters
 */
esp_err_t supervisor_register_adapter(supervisor_platform_adapter_t *adapter);

/**
 * @brief Registers the adapter before app_main: an adapter in the build is a registered one
 *
 * It runs before FreeRTOS starts, so it only puts the adapter in the list; its init runs later in
 * the supervisor task. Nothing calls the adapter by name, so its CMakeLists.txt needs
 * target_link_libraries(${COMPONENT_LIB} INTERFACE "-u <adapter>"), or the linker leaves its
 * file out and the adapter is gone without a word.
 */
#define SUPERVISOR_ADAPTER_REGISTER(adapter)                                                       \
    static void __attribute__((constructor)) adapter##_register(void) {                            \
        supervisor_register_adapter(&adapter);                                                     \
    }

/**
 * @brief Start the supervisor: its task brings up the core and every registered adapter, then
 * runs the loop. Returns once the adapters are up. Register the adapters before.
 * @return ESP_OK on success, ESP_FAIL when the task cannot be created
 */
esp_err_t supervisor_init(void);

/**
 * @brief Get supervisor command queue handle
 * @return Queue handle for submitting commands
 */
QueueHandle_t supervisor_get_queue(void);

/**
 * @brief Get supervisor event group handle
 * @return Event group handle for platform events
 */
EventGroupHandle_t supervisor_get_event_group(void);

/**
 * @brief Notify supervisor of platform event
 * Platform adapters use this to signal events to supervisor.
 * @param bits Event bits to set
 */
void supervisor_notify_event(EventBits_t bits);

/**
 * @brief Get array of registered adapters (NULL-terminated)
 * @return Pointer to NULL-terminated array of adapter pointers
 */
const supervisor_platform_adapter_t **supervisor_get_adapters(void);

/**
 * @brief Check if safe mode is currently active
 * @return true if safe mode is active, false otherwise
 */
bool supervisor_is_safe_mode_active(void);

/**
 * @brief Initialize adapter and register its command/telemetry groups
 * @param adapter Adapter to initialize
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if no init function, adapter's init() return value
 * otherwise
 */
esp_err_t supervisor_adapter_init(supervisor_platform_adapter_t *adapter);

/**
 * @brief Shutdown adapter and unregister its command/telemetry groups
 * @param adapter Adapter to shutdown
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if no shutdown function, adapter's shutdown()
 * return value otherwise
 */
esp_err_t supervisor_adapter_shutdown(supervisor_platform_adapter_t *adapter);

#ifdef __cplusplus
}
#endif
