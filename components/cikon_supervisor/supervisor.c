#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "bits_helper.h"
#include "cJSON.h"
#include "cmnd.h"
#include "config_manager.h"
#include "enum_helpers.h"
#include "json_parser.h"
#include "nvs.h"
#include "platform_services.h"
#include "supervisor.h"
#include "tele.h"

#define TAG "cikon:supervisor"

#define SUPERVISOR_NVS_NAMESPACE "supervisor"
#define SUPERVISOR_NVS_KEY_BOOT_COUNTER "boot_counter"

static QueueHandle_t supervisor_queue;
static EventGroupHandle_t supervisor_event_group;

static supervisor_platform_adapter_t *registered_adapters[CONFIG_SUPERVISOR_MAX_ADAPTERS];
static uint8_t adapter_count = 0;

// OTA rollback validation
static bool firmware_validated = false;

// Safe mode state
static bool safe_mode_active = false;
static uint32_t s_boot_counter = 0;

// Forward declarations for readability - handlers/appenders defined at end of file
static const command_entry_t core_commands[];
static const tele_entry_t core_tele[];

// Interval timing configuration
static const uint32_t supervisor_intervals_ms[SUPERVISOR_INTERVAL_COUNT] = {
    [SUPERVISOR_INTERVAL_1S] = 1000,
    [SUPERVISOR_INTERVAL_2S] = 2000,
    [SUPERVISOR_INTERVAL_5S] = 5000,
    [SUPERVISOR_INTERVAL_10S] = 10000,
    [SUPERVISOR_INTERVAL_30S] = 30000,
    [SUPERVISOR_INTERVAL_60S] = 60000,
    [SUPERVISOR_INTERVAL_5M] = 5 * 60 * 1000,
    [SUPERVISOR_INTERVAL_10M] = 10 * 60 * 1000,
    [SUPERVISOR_INTERVAL_2H] = 2 * 60 * 60 * 1000,
    [SUPERVISOR_INTERVAL_12H] = 12 * 60 * 60 * 1000};

QueueHandle_t supervisor_get_queue(void) { return supervisor_queue; }

EventGroupHandle_t supervisor_get_event_group(void) { return supervisor_event_group; }

void supervisor_notify_event(EventBits_t bits) {
    if (supervisor_event_group) {
        xEventGroupSetBits(supervisor_event_group, bits);
    }
}

esp_err_t supervisor_adapter_init(supervisor_platform_adapter_t *adapter) {

    if (!adapter->init) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Initializing adapter: %s", adapter->name);
    esp_err_t ret = adapter->init();

    if (ret == ESP_OK) {
        if (adapter->tele_group) {
            tele_register_group(adapter->tele_group);
        }

        if (adapter->tele_on_demand_group) {
            tele_register_group_on_demand(adapter->tele_on_demand_group);
        }

        if (adapter->cmnd_group) {
            cmnd_register_group(adapter->cmnd_group);
        }

        ESP_LOGI(TAG, "Adapter initialized: %s", adapter->name);
    } else if (ret == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Adapter already started: %s", adapter->name);
    }
    return ret;
}

esp_err_t supervisor_adapter_shutdown(supervisor_platform_adapter_t *adapter) {

    if (!adapter->shutdown) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = adapter->shutdown();

    if (ret == ESP_OK) {
        if (adapter->cmnd_group) {
            cmnd_unregister_group(adapter->cmnd_group);
        }

        if (adapter->tele_group) {
            tele_unregister_group(adapter->tele_group);
        }

        if (adapter->tele_on_demand_group) {
            tele_unregister_group(adapter->tele_on_demand_group);
        }

        ESP_LOGI(TAG, "Adapter shut down: %s", adapter->name);
    } else if (ret == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Adapter already shut down: %s", adapter->name);
    }
    return ret;
}

esp_err_t supervisor_register_adapter(supervisor_platform_adapter_t *adapter) {
    if (adapter_count >= CONFIG_SUPERVISOR_MAX_ADAPTERS) {
        ESP_LOGE(TAG, "Maximum number of adapters (%d) reached!", CONFIG_SUPERVISOR_MAX_ADAPTERS);
        return ESP_ERR_NO_MEM;
    }

    if (!adapter) {
        ESP_LOGE(TAG, "Null adapter provided!");
        return ESP_ERR_INVALID_ARG;
    }

    // Kept in the start order: after those of a lower or the same order
    uint8_t i = adapter_count;
    while (i > 0 && registered_adapters[i - 1]->order > adapter->order) {
        registered_adapters[i] = registered_adapters[i - 1];
        i--;
    }
    registered_adapters[i] = adapter;
    adapter_count++;

    return ESP_OK;
}

const supervisor_platform_adapter_t **supervisor_get_adapters(void) {
    // Return NULL-terminated array
    static supervisor_platform_adapter_t
        *adapters_with_sentinel[CONFIG_SUPERVISOR_MAX_ADAPTERS + 1];

    for (uint8_t i = 0; i < adapter_count; i++) {
        adapters_with_sentinel[i] = registered_adapters[i];
    }
    adapters_with_sentinel[adapter_count] = NULL; // Sentinel

    return (const supervisor_platform_adapter_t **)adapters_with_sentinel;
}

bool supervisor_is_safe_mode_active(void) { return safe_mode_active; }

static void supervisor_boot_counter_set(uint32_t value) {
    s_boot_counter = value;
    nvs_handle_t nvs;
    if (nvs_open(SUPERVISOR_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return;
    }
    nvs_set_u32(nvs, SUPERVISOR_NVS_KEY_BOOT_COUNTER, value);
    nvs_commit(nvs);
    nvs_close(nvs);
}

static void supervisor_boot_counter_load(void) {
    nvs_handle_t nvs;
    if (nvs_open(SUPERVISOR_NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        s_boot_counter = 0;
        return;
    }
    if (nvs_get_u32(nvs, SUPERVISOR_NVS_KEY_BOOT_COUNTER, &s_boot_counter) != ESP_OK) {
        s_boot_counter = 0;
    }
    nvs_close(nvs);
}

// Safe mode implementation - inspired by ESPHome safe mode mechanism
// https://github.com/esphome/esphome/blob/dev/esphome/components/safe_mode/safe_mode.cpp
// Detects repeated crashes/panics and automatically clears after stable operation
static bool safe_mode_check(void) {

    esp_reset_reason_t reason = esp_reset_reason();
    uint32_t boot_counter = s_boot_counter;

    if (is_abnormal_reset(reason)) {

        boot_counter++;
        ESP_LOGW(TAG, "Crash detected (%s), boot counter: %" PRIu32 "/%" PRIu32,
                 esp_reset_reason_to_string(reason), boot_counter,
                 (uint32_t)CONFIG_SUPERVISOR_SAFE_MODE_THRESHOLD);
        supervisor_boot_counter_set(boot_counter);
    }

    if (boot_counter >= CONFIG_SUPERVISOR_SAFE_MODE_THRESHOLD) {
        ESP_LOGE(TAG, "Safe mode active: %" PRIu32 " crashes detected", boot_counter);
        ESP_LOGE(TAG, "Hardware adapters DISABLED - network uplink, OTA and monitor only");
        ESP_LOGE(TAG, "Auto-clear after %ds stable operation",
                 CONFIG_SUPERVISOR_SAFE_MODE_STABLE_TIME_S);
        return true;
    }

    ESP_LOGI(TAG, "Boot counter: %" PRIu32 "/%" PRIu32 " (reset reason: %s)", boot_counter,
             (uint32_t)CONFIG_SUPERVISOR_SAFE_MODE_THRESHOLD, esp_reset_reason_to_string(reason));
    return false;
}

static void supervisor_on_restart(void) {
    if (safe_mode_active) {
        supervisor_boot_counter_set(0);
        ESP_LOGI(TAG, "Boot counter cleared before restart (exiting safe mode)");
    }
}

static void safe_mode_clear(void) {
    supervisor_boot_counter_set(0);

    if (safe_mode_active) {
        ESP_LOGI(TAG, "Boot counter cleared - restart to exit safe mode");
    } else {
        ESP_LOGI(TAG, "Boot counter cleared after stable operation");
    }
}

static void supervisor_validate_firmware(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state;

    if (esp_ota_get_state_partition(running, &ota_state) != ESP_OK) {
        ESP_LOGD(TAG, "Failed to get OTA state");
        firmware_validated = true;
        return;
    }

    ESP_LOGI(TAG, "OTA state: %s (%d)", esp_ota_state_to_string(ota_state), ota_state);

    if (ota_state != ESP_OTA_IMG_PENDING_VERIFY) {
        // ESP_LOGI(TAG, "Firmware validation not required (state: %s)", state_str);
        firmware_validated = true;
        return;
    }

    if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) {
        ESP_LOGE(TAG, "Failed to validate firmware!");
        return;
    }

    esp_app_desc_t app_desc;
    if (esp_ota_get_partition_description(running, &app_desc) == ESP_OK) {
        ESP_LOGI(TAG, "✅ Firmware validated: %s v%s", app_desc.project_name, app_desc.version);
        ESP_LOGI(TAG, "   Compiled: %s %s (IDF %s)", app_desc.date, app_desc.time,
                 app_desc.idf_ver);
    }
    firmware_validated = true;
}

static void supervisor_on_interval(supervisor_interval_stage_t stage) {

    if (stage == SUPERVISOR_INTERVAL_10S && !firmware_validated) {
        supervisor_validate_firmware();
    }

    // Auto-clear boot counter after stable operation (check every 5s)
    // This prevents false positives from sporadic crashes spread over time
    if (stage == SUPERVISOR_INTERVAL_5S && s_boot_counter > 0 &&
        (esp_timer_get_time() / 1000000ULL) > CONFIG_SUPERVISOR_SAFE_MODE_STABLE_TIME_S) {
        safe_mode_clear();
    }
}

#if CONFIG_SUPERVISOR_TELE_TASKS
static TaskStatus_t *get_task_status_array(UBaseType_t *out_count) {
    UBaseType_t num_tasks = uxTaskGetNumberOfTasks();
    TaskStatus_t *task_array = malloc(num_tasks * sizeof(TaskStatus_t));
    if (!task_array)
        return NULL;
    *out_count = uxTaskGetSystemState(task_array, num_tasks, NULL);
    return task_array;
}

static void tele_tasks_dict_appender(const char *tele_id, cJSON *json_root) {
    UBaseType_t task_count = 0;
    TaskStatus_t *task_array = get_task_status_array(&task_count);
    if (!task_array)
        return;

    cJSON *task_dict = cJSON_CreateObject();
    if (!task_dict) {
        free(task_array);
        return;
    }

    for (UBaseType_t i = 0; i < task_count; i++) {
        cJSON *json_task = cJSON_CreateObject();
        if (!json_task)
            continue;

        cJSON_AddNumberToObject(json_task, "prio", task_array[i].uxCurrentPriority);
        cJSON_AddNumberToObject(json_task, "stack", task_array[i].usStackHighWaterMark);
        cJSON_AddNumberToObject(json_task, "runtime_ticks", task_array[i].ulRunTimeCounter);
        cJSON_AddNumberToObject(json_task, "task_number", task_array[i].xTaskNumber);

        const char *state_str = "unknown";
        switch (task_array[i].eCurrentState) {
        case eRunning:
            state_str = "running";
            break;
        case eReady:
            state_str = "ready";
            break;
        case eBlocked:
            state_str = "blocked";
            break;
        case eSuspended:
            state_str = "suspended";
            break;
        case eDeleted:
            state_str = "deleted";
            break;
        default:
            break;
        }
        cJSON_AddStringToObject(json_task, "state", state_str);

#if (INCLUDE_xTaskGetAffinity == 1)
        cJSON_AddNumberToObject(json_task, "core", task_array[i].xCoreID);
#endif
        cJSON_AddItemToObject(task_dict, task_array[i].pcTaskName, json_task);
    }

    free(task_array);
    cJSON_AddItemToObject(json_root, tele_id, task_dict);
}
#endif

// cJSON memory goes to PSRAM where there is some, as a plain malloc of these sizes stays in
// internal RAM. Without PSRAM it is internal RAM, as before
static void *supervisor_json_malloc(size_t size) {
    return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_INTERNAL);
}

static void supervisor_core_init(void) {
    ESP_LOGI(TAG, "Initializing supervisor core");

    // Set once, before anything uses cJSON: the hooks are global and not guarded
    cJSON_InitHooks(&(cJSON_Hooks){.malloc_fn = supervisor_json_malloc, .free_fn = free});

    core_system_init();
    config_manager_init();
    supervisor_boot_counter_load();
    register_restart_callback(supervisor_on_restart);

    static StaticQueue_t supervisor_queue_storage;
    static uint8_t
        supervisor_queue_buffer[CONFIG_SUPERVISOR_QUEUE_LENGTH * sizeof(command_job_t *)];

    supervisor_queue = xQueueCreateStatic(CONFIG_SUPERVISOR_QUEUE_LENGTH, sizeof(command_job_t *),
                                          supervisor_queue_buffer, &supervisor_queue_storage);

    if (!supervisor_queue) {
        ESP_LOGE(TAG, "Failed to create supervisor dispatcher queue!");
        return;
    }

    static StaticEventGroup_t supervisor_event_group_storage;

    if (supervisor_event_group == NULL) {
        supervisor_event_group = xEventGroupCreateStatic(&supervisor_event_group_storage);
    }

    if (!supervisor_event_group) {
        ESP_LOGE(TAG, "Failed to create supervisor event group!");
        return;
    }

    cmnd_init(supervisor_queue);
    cmnd_register_group(core_commands);

    tele_init();
    tele_register_group(core_tele);

#if CONFIG_SUPERVISOR_TELE_TASKS
    tele_register_on_demand("tasks_dict", tele_tasks_dict_appender);
#endif

    ESP_LOGI(TAG, "Supervisor core initialized successfully");
}

static void supervisor_adapters_init(void) {

    // The start order in one line, so an adapter missing from the build shows
    char names[CONFIG_SUPERVISOR_MAX_ADAPTERS * 24] = "";
    size_t used = 0;
    for (int i = 0; i < adapter_count && used < sizeof(names); i++) {
        used += snprintf(names + used, sizeof(names) - used, "%s%s", i ? ", " : "",
                         registered_adapters[i]->name ? registered_adapters[i]->name : "unnamed");
    }
    ESP_LOGI(TAG, "Initializing %d platform adapter(s): %s", adapter_count, names);

    // Check safe mode before initializing adapters
    safe_mode_active = safe_mode_check();

    // Safe mode: Validate firmware immediately to allow OTA recovery
    if (safe_mode_active) {
        ESP_LOGW(TAG, "Safe mode: force validating firmware to enable OTA");
        supervisor_validate_firmware();
    }

    for (int i = 0; i < adapter_count; i++) {
        // Safe mode: Skip adapters not enabled for safe mode
        if (safe_mode_active && !registered_adapters[i]->enable_in_safe_mode) {
            ESP_LOGW(TAG, "Safe mode: skipping adapter: %s",
                     registered_adapters[i]->name ? registered_adapters[i]->name : "unnamed");
            continue;
        }

        supervisor_adapter_init(registered_adapters[i]);
        vTaskDelay(1); // Yield to IDLE task to reset watchdog
    }
}

// Supervisor task - core event loop
static void supervisor_task(void *args) {
    // Everything the supervisor does runs on its own stack: the core, the adapters, then the loop
    supervisor_core_init();
    supervisor_adapters_init();
    xTaskNotifyGive((TaskHandle_t)args); // the caller goes on once the adapters are up

    // Notify all adapters that platform initialization is complete
    supervisor_notify_event(SUPERVISOR_EVENT_PLATFORM_INITIALIZED);

    ESP_LOGI(TAG, "Supervisor task started with %d adapter(s)", adapter_count);

    TickType_t last_stage[SUPERVISOR_INTERVAL_COUNT];
    for (int i = 0; i < SUPERVISOR_INTERVAL_COUNT; ++i) {
        last_stage[i] = xTaskGetTickCount();
    }

    command_job_t *job;

    // Super loop
    while (1) {
        if (xQueueReceive(supervisor_queue, &job, pdMS_TO_TICKS(100))) {
            ESP_LOGI(TAG, "Received command: %s", job->cmnd->command_id);

            job->cmnd->handler(job->args_json_str);
            supervisor_notify_event(SUPERVISOR_EVENT_CMND_COMPLETED);

            free(job->args_json_str);
            free(job);
        }

        // Forward events to all registered adapters
        EventBits_t bits = xEventGroupGetBits(supervisor_event_group);
        if (bits) {
            xEventGroupClearBits(supervisor_event_group, bits);

            for (int i = 0; i < adapter_count; i++) {
                if (registered_adapters[i]->on_event) {
                    registered_adapters[i]->on_event(bits);
                }
            }

            if (bits & SUPERVISOR_EVENT_PLATFORM_INITIALIZED) {
                size_t command_count = 0, tele_count = 0;
                cmnd_get_registry(&command_count);
                tele_get_registry(&tele_count);
                ESP_LOGI(TAG, "Platform initialized: %zu commands, %zu telemetry sources",
                         command_count, tele_count);
            }
        }

        // Execute cyclic intervals for all registered adapters
        TickType_t now = xTaskGetTickCount();
        for (int stage = 0; stage < SUPERVISOR_INTERVAL_COUNT; stage++) {
            if (now - last_stage[stage] >= pdMS_TO_TICKS(supervisor_intervals_ms[stage])) {

                supervisor_on_interval((supervisor_interval_stage_t)stage);

                last_stage[stage] = now;

                // Safe mode: Skip forwarding intervals to adapters
                if (safe_mode_active) {
                    continue;
                }

                // Forward interval to all adapters
                for (int i = 0; i < adapter_count; i++) {
                    if (registered_adapters[i]->on_interval) {
                        registered_adapters[i]->on_interval((supervisor_interval_stage_t)stage);
                    }
                }
            }
        }

        vTaskDelay(1);
    }
}

esp_err_t supervisor_init(void) {
    if (xTaskCreate(supervisor_task, "supervisor", CONFIG_SUPERVISOR_TASK_STACK_SIZE,
                    xTaskGetCurrentTaskHandle(), CONFIG_SUPERVISOR_TASK_PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create the supervisor task");
        return ESP_FAIL;
    }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    return ESP_OK;
}

static void supervisor_adapter_control_handler(const char *args_json_str) {

    cJSON *json = cJSON_Parse(args_json_str);
    if (!json) {
        ESP_LOGW(TAG, "Invalid JSON for adapter");
        return;
    }

    const char *adapter_name = cJSON_GetStringValue(cJSON_GetObjectItem(json, "name"));
    cJSON *state_item = cJSON_GetObjectItem(json, "state");

    if (!adapter_name || !state_item) {
        ESP_LOGW(TAG, "Missing required parameters");
        cJSON_Delete(json);
        return;
    }

    char *state_json_str = cJSON_Print(state_item);
    logic_state_t state = json_str_as_logic_state(state_json_str);
    free(state_json_str);

    // Find adapter by name
    for (int i = 0; i < adapter_count; i++) {
        if (!registered_adapters[i]->name ||
            strcmp(registered_adapters[i]->name, adapter_name) != 0)
            continue;

        // Found adapter - execute state change
        if (state == STATE_ON && registered_adapters[i]->init) {

            supervisor_adapter_init(registered_adapters[i]);

        } else if (state == STATE_OFF && registered_adapters[i]->shutdown) {

            supervisor_adapter_shutdown(registered_adapters[i]);
        }

        cJSON_Delete(json);
        return;
    }

    ESP_LOGW(TAG, "Adapter not found: %s", adapter_name);
    cJSON_Delete(json);
}

static void restart_handler(const char *args_json_str) {
    (void)args_json_str;
    /* Allow TCP stack to flush the HTTP response before pulling the rug out. */
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_safe_restart();
}

static void help_handler(const char *args_json_str) {
    (void)args_json_str;

    size_t total = 0;
    const command_t *reg = cmnd_get_registry(&total);

    for (size_t i = 0; i < total; i++) {
        ESP_LOGI(TAG, "  %-15s - %s", reg[i].command_id, reg[i].description);
    }
    ESP_LOGI(TAG, "=======================================");
}

static void set_conf_handler(const char *args_json_str) {
    cJSON *json_args = json_str_as_object(args_json_str);
    if (!json_args) {
        ESP_LOGW(TAG, "Command aborted: invalid JSON arguments: %s", args_json_str);
        return;
    }

    config_manager_set_from_json(json_args);
    cJSON_Delete(json_args);
}

static void show_conf_handler(const char *args_json_str) {
    (void)args_json_str;
    config_manager_print_summary();
}

static void reset_conf_handler(const char *args_json_str) {
    (void)args_json_str;
    reset_nvs_partition();
    esp_safe_restart();
}

static void tele_uptime_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_uptime_s());
}

static void tele_startup_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_boot_time());
}

static void tele_dram_size_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_dram_size());
}

static void tele_dram_free_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_dram_free_size());
}

static void tele_dram_min_free_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_dram_min_free_size());
}

static void tele_name_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, config_get()->dev_name);
}

static void tele_version_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->app_version);
}

static void tele_idf_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->idf_version);
}

static void tele_chip_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->chip);
}

static void tele_chip_rev_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_device_info()->chip_rev);
}

static void tele_cores_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_device_info()->cores);
}

static void tele_id_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->id);
}

static void tele_app_build_time_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->app_build_time);
}

static void tele_bootloader_version_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_device_info()->bootloader_version);
}

static void tele_bootloader_idf_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->bootloader_idf_version);
}

static void tele_bootloader_build_time_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, get_device_info()->bootloader_build_time);
}

static void tele_ota_state_appender(const char *tele_id, cJSON *json_root) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) == ESP_OK) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s: %s", running->label, esp_ota_state_to_string(state));
        cJSON_AddStringToObject(json_root, tele_id, buf);
    }
}

static void tele_features_appender(const char *tele_id, cJSON *json_root) {
    cJSON *arr = cJSON_CreateArray();
    for (const char **f = get_chip_features(); *f; f++)
        cJSON_AddItemToArray(arr, cJSON_CreateString(*f));
    cJSON_AddItemToObject(json_root, tele_id, arr);
}

static void tele_flash_size_appender(const char *tele_id, cJSON *json_root) {
    uint32_t size = get_flash_size();
    if (size > 0)
        cJSON_AddNumberToObject(json_root, tele_id, size);
}

static void tele_psram_size_appender(const char *tele_id, cJSON *json_root) {
    size_t size = get_psram_size();
    if (size > 0)
        cJSON_AddNumberToObject(json_root, tele_id, size);
}

static void tele_psram_free_appender(const char *tele_id, cJSON *json_root) {
    size_t size = get_psram_free_size();
    if (size > 0)
        cJSON_AddNumberToObject(json_root, tele_id, size);
}

static void tele_psram_min_free_appender(const char *tele_id, cJSON *json_root) {
    size_t size = get_psram_min_free_size();
    if (size > 0)
        cJSON_AddNumberToObject(json_root, tele_id, size);
}

static void tele_cpu_freq_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddNumberToObject(json_root, tele_id, get_cpu_freq_mhz());
}

static void tele_reset_reason_appender(const char *tele_id, cJSON *json_root) {
    cJSON_AddStringToObject(json_root, tele_id, esp_reset_reason_to_string(esp_reset_reason()));
}

static void tele_fs_used_appender(const char *tele_id, cJSON *json_root) {
    size_t used = 0, total = 0;
    if (get_fs_info(&used, &total))
        cJSON_AddNumberToObject(json_root, tele_id, used);
}

static void tele_fs_size_appender(const char *tele_id, cJSON *json_root) {
    size_t used = 0, total = 0;
    if (get_fs_info(&used, &total))
        cJSON_AddNumberToObject(json_root, tele_id, total);
}

static void tele_chip_temp_appender(const char *tele_id, cJSON *json_root) {
    float t = 0.0f;
    if (get_chip_temp(&t))
        cJSON_AddNumberToObject(json_root, tele_id, t);
}

static const command_entry_t core_commands[] = {
    {"restart", "Restart the device", restart_handler},
    {"help", "Show available commands", help_handler},
    {"setconf", "Set configuration from JSON", set_conf_handler},
    {"showconf", "Show configuration: value and source (nvs or default)", show_conf_handler},
    {"resetconf", "Reset configuration and restart", reset_conf_handler},
    {"adapter", "Enable/disable adapter by name", supervisor_adapter_control_handler},
    {NULL, NULL, NULL}};

static const tele_entry_t core_tele[] = {
    {"uptime", tele_uptime_appender},
    {"boot_time", tele_startup_appender},
    {"dram_size", tele_dram_size_appender},
    {"dram_free", tele_dram_free_appender},
    {"dram_min_free", tele_dram_min_free_appender},
    {"name", tele_name_appender},
    {"version", tele_version_appender},
    {"idf", tele_idf_appender},
    {"chip", tele_chip_appender},
    {"chip_rev", tele_chip_rev_appender},
    {"cores", tele_cores_appender},
    {"id", tele_id_appender},
    {"app_build_time", tele_app_build_time_appender},
    {"bootloader_version", tele_bootloader_version_appender},
    {"bootloader_idf", tele_bootloader_idf_appender},
    {"bootloader_build_time", tele_bootloader_build_time_appender},
    {"ota_state", tele_ota_state_appender},
    {"features", tele_features_appender},
    {"flash_size", tele_flash_size_appender},
    {"psram_size", tele_psram_size_appender},
    {"psram_free", tele_psram_free_appender},
    {"psram_min_free", tele_psram_min_free_appender},
    {"cpu_freq", tele_cpu_freq_appender},
    {"reset_reason", tele_reset_reason_appender},
    {"fs_used", tele_fs_used_appender},
    {"fs_size", tele_fs_size_appender},
    {"chip_temp", tele_chip_temp_appender},
    {NULL, NULL}};
