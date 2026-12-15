// LVGL's memory functions, built with CONFIG_LV_USE_CUSTOM_MALLOC. The names are LVGL's.
//
// LVGL asks for many small pieces, and malloc() puts everything up to
// CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL bytes in internal RAM. These take PSRAM first.

#include "esp_heap_caps.h"
#include "lvgl.h"

#define LVGL_ADAPTER_MEM_FIRST (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define LVGL_ADAPTER_MEM_THEN (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)

void lv_mem_init(void) {}

void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes) {
    (void)mem;
    (void)bytes;
    return NULL; // there are no pools, everything comes from the heap
}

void lv_mem_remove_pool(lv_mem_pool_t pool) { (void)pool; }

void *lv_malloc_core(size_t size) {
    return heap_caps_malloc_prefer(size, 2, LVGL_ADAPTER_MEM_FIRST, LVGL_ADAPTER_MEM_THEN);
}

void *lv_realloc_core(void *p, size_t new_size) {
    return heap_caps_realloc_prefer(p, new_size, 2, LVGL_ADAPTER_MEM_FIRST, LVGL_ADAPTER_MEM_THEN);
}

void lv_free_core(void *p) { heap_caps_free(p); }

void lv_mem_monitor_core(lv_mem_monitor_t *mon_p) { (void)mon_p; }

lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }
