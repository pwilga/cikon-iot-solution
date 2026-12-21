#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t port;
    uint16_t ctrl_port;
    uint8_t max_open_sockets;
    bool secure;
} http_config_t;

// Returns the JSON as a string on the heap, which the server frees after it is sent. NULL answers
// with 500
typedef char *(*http_json_get_fn_t)(void);
// Gets the last segment of the path, so "/tele/thread" gives "thread". NULL answers with 404
typedef char *(*http_json_get_by_name_fn_t)(const char *name);
typedef void (*http_json_post_fn_t)(const char *json_str);

void http_init(const http_config_t *cfg);
void http_shutdown(void);

// Can be called before http_init(): endpoints are kept and registered on every server start.
// uri must be a string literal (only the pointer is kept)
void http_register_json_get(const char *uri, http_json_get_fn_t fn);
void http_register_json_get_by_name(const char *uri, http_json_get_by_name_fn_t fn);
void http_register_json_post(const char *uri, http_json_post_fn_t fn);

// Missing files answer with 302 to location (path or full URL) instead of 404, NULL brings 404
// back. Can be called before http_init(), survives server restarts. Only the pointer is kept
void http_set_not_found_redirect(const char *location);

#ifdef __cplusplus
}
#endif
