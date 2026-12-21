#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// NOLINTNEXTLINE(readability-identifier-naming)
typedef struct cJSON cJSON;

typedef void (*tele_appender_t)(const char *tele_id, cJSON *json_root);

typedef struct {
    const char *tele_id;
    tele_appender_t fn;
} tele_t;

// Alias for telemetry entry (same structure, used for declaring telemetry groups)
typedef tele_t tele_entry_t;

void tele_init(void);
void tele_register(const char *tele_id, tele_appender_t fn);
void tele_register_group(const tele_entry_t *appenders);
void tele_unregister_group(const tele_entry_t *appenders);
const tele_t *tele_get_registry(size_t *out_count);
const tele_t *tele_find(const char *tele_id);

// An on-demand source is left out of tele_print_all(), which only names it in "on_demand", and is
// built by tele_print_one(). Unregistered like any other source
void tele_register_on_demand(const char *tele_id, tele_appender_t fn);
void tele_register_group_on_demand(const tele_entry_t *appenders);

// All the telemetry as one JSON string on the heap, to be freed by the caller. NULL when there is
// no memory for it
char *tele_print_all(void);

// One source, on demand or not, as {"<tele_id>": ...} on the heap, to be freed by the caller. NULL
// when there is no such source or no memory for it
char *tele_print_one(const char *tele_id);

#ifdef __cplusplus
}
#endif
