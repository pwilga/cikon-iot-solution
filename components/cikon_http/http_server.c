#include "http_server.h"
#include "certs.h"
#include "esp_http_server.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#if CONFIG_HTTP_ENABLE_WEBDAV
#include "webdav.h"
#endif

#define TAG "cikon:http"
#define WWW_ROOT CONFIG_VFS_LITTLEFS_MOUNT_POINT "/www"
#define HTTP_MAX_JSON_ENDPOINTS 8

static httpd_handle_t s_server = NULL;

// JSON endpoints outlive the server: registered once, (re)applied on every http_init()
static httpd_uri_t s_json_endpoints[HTTP_MAX_JSON_ENDPOINTS];
static uint8_t s_json_endpoint_count = 0;
static const char *s_not_found_redirect = NULL; // NULL = missing files get 404
static bool s_secure = false;
static char s_path[sizeof(WWW_ROOT) + CONFIG_HTTPD_MAX_URI_LEN];
static char gz_path[sizeof(s_path) + 4]; /* + ".gz\0" */
static char s_etag[16];                  /* "xxxxxxxx" of the file being served */

static void http_log(const char *method, int status, const char *path, size_t bytes) {
    if (status >= 500)
        ESP_LOGE(TAG, "%s %s %d", method, path, status);
    else if (status >= 400)
        ESP_LOGW(TAG, "%s %s %d", method, path, status);
    else
        ESP_LOGI(TAG, "%s %s %d %zu B", method, path, status, bytes);
}

static void set_keepalive_timeout(httpd_req_t *req) {
    static char hdr[32];
    snprintf(hdr, sizeof(hdr), "timeout=%d", CONFIG_HTTP_SESSION_TIMEOUT);
    httpd_resp_set_hdr(req, "Keep-Alive", hdr);
}

/* Registered as the 404 error handler instead of a wildcard URI handler.
 * Wildcard would have to be registered last to not shadow other routes — which
 * is impossible to guarantee when JSON endpoints are added dynamically after
 * http_init().  The 404 path fires only after all registered handlers fail to
 * match, so dynamic endpoints always take priority regardless of order.
 * Also doubles as an SPA fallback: "/" → index.html. */
static esp_err_t static_file_handler(httpd_req_t *req, httpd_err_code_t err) {
    const char *uri = req->uri;
    if (strcmp(uri, "/") == 0)
        uri = "/index.html";

    snprintf(s_path, sizeof(s_path), WWW_ROOT "%s", uri);

    const char *ct = "text/html";
    if (strstr(s_path, ".css"))
        ct = "text/css";
    else if (strstr(s_path, ".js"))
        ct = "application/javascript";

    FILE *f = fopen(s_path, "r");
    bool gzipped = false;
    if (!f) {
        char enc_hdr[32] = "";
        httpd_req_get_hdr_value_str(req, "Accept-Encoding", enc_hdr, sizeof(enc_hdr));
        if (strstr(enc_hdr, "gzip")) {
            snprintf(gz_path, sizeof(gz_path), "%s.gz", s_path);
            f = fopen(gz_path, "r");
            gzipped = (f != NULL);
        }
    }
    if (!f) {
        // Read once: it may be switched off from another task meanwhile
        const char *redirect = s_not_found_redirect;
        if (redirect) {
            // Path part of a full URL - a missing target must not redirect to itself forever
            const char *scheme_end = strstr(redirect, "://");
            const char *target_path = scheme_end ? strchr(scheme_end + 3, '/') : redirect;
            if (target_path && strcmp(req->uri, target_path) != 0) {
                http_log("GET", 302, s_path, 0);
                httpd_resp_set_status(req, "302 Found");
                httpd_resp_set_hdr(req, "Location", redirect);
                return httpd_resp_send(req, NULL, 0);
            }
        }
        http_log("GET", 404, s_path, 0);
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, NULL);
        return ESP_FAIL;
    }

    // Validator of the bytes we would send. LittleFS keeps no timestamps, and the size alone would
    // miss an edit that keeps the length, so it is a CRC32 of the file.
    char buf[1024];
    size_t n;
    uint32_t crc = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        crc = esp_rom_crc32_le(crc, (const uint8_t *)buf, n);
    }
    snprintf(s_etag, sizeof(s_etag), "\"%08" PRIx32 "\"", crc);

    set_keepalive_timeout(req);
    httpd_resp_set_hdr(req, "ETag", s_etag);
    // no-cache = the browser may keep the file but must ask first, so a freshly deployed
    // dashboard shows at once, while an unchanged one costs a 304 instead of the whole file
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");

    char if_none_match[sizeof(s_etag)] = "";
    if (httpd_req_get_hdr_value_str(req, "If-None-Match", if_none_match, sizeof(if_none_match)) ==
            ESP_OK &&
        strcmp(if_none_match, s_etag) == 0) {
        fclose(f);
        httpd_resp_set_status(req, "304 Not Modified");
        httpd_resp_send(req, NULL, 0);
        http_log("GET", 304, s_path, 0);
        return ESP_OK;
    }

    rewind(f);
    httpd_resp_set_type(req, ct);
    if (gzipped)
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");

    size_t total = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        httpd_resp_send_chunk(req, buf, n);
        total += n;
    }
    fclose(f);
    httpd_resp_send_chunk(req, NULL, 0);
    http_log("GET", 200, s_path, total);
    return ESP_OK;
}

static esp_err_t json_get_handler(httpd_req_t *req) {
    http_json_get_fn_t fn = req->user_ctx;
    char *body = fn ? fn() : NULL;
    if (!body) {
        http_log("GET", 500, req->uri, 0);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, NULL);
        return ESP_FAIL;
    }
    set_keepalive_timeout(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t ret = httpd_resp_sendstr(req, body);
    free(body);
    return ret;
}

static esp_err_t http_json_get_by_name_handler(httpd_req_t *req) {
    http_json_get_by_name_fn_t fn = req->user_ctx;
    size_t path_len = strcspn(req->uri, "?");
    const char *name_start = req->uri;
    for (size_t i = 0; i < path_len; i++) {
        if (req->uri[i] == '/') {
            name_start = req->uri + i + 1;
        }
    }
    size_t name_len = req->uri + path_len - name_start;

    char name[32];
    char *body = NULL;
    if (fn && name_len > 0 && name_len < sizeof(name)) {
        memcpy(name, name_start, name_len);
        name[name_len] = '\0';
        body = fn(name);
    }
    if (!body) {
        http_log("GET", 404, req->uri, 0);
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, NULL);
        return ESP_FAIL;
    }
    set_keepalive_timeout(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t ret = httpd_resp_sendstr(req, body);
    free(body);
    return ret;
}

static esp_err_t json_post_handler(httpd_req_t *req) {
    http_json_post_fn_t fn = req->user_ctx;
    int len = req->content_len;
    char *buf = malloc(len + 1);
    if (!buf) {
        http_log("POST", 500, req->uri, 0);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, NULL);
        return ESP_FAIL;
    }
    int received = 0;
    while (received < len) {
        int r = httpd_req_recv(req, buf + received, len - received);
        if (r <= 0) {
            http_log("POST", 500, req->uri, 0);
            free(buf);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, NULL);
            return ESP_FAIL;
        }
        received += r;
    }
    buf[received] = '\0';
    if (fn)
        fn(buf);
    free(buf);
    http_log("POST", 200, req->uri, len);
    set_keepalive_timeout(req);
    return httpd_resp_sendstr(req, "OK");
}

static void register_common_handlers(void) {
    httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, static_file_handler);
#if CONFIG_HTTP_ENABLE_WEBDAV
    http_webdav_init(s_server);
#endif
}

void http_init(const http_config_t *cfg) {
    if (s_server) {
        ESP_LOGW(TAG, "Already started");
        return;
    }
    s_secure = cfg->secure;

    if (cfg->secure) {
        if (!certs_available()) {
            ESP_LOGE(TAG, "Certificates not available");
            return;
        }
        httpd_ssl_config_t ssl_cfg = HTTPD_SSL_CONFIG_DEFAULT();
        ssl_cfg.servercert = (const uint8_t *)get_client_pem_start();
        ssl_cfg.servercert_len = get_client_pem_size();
        ssl_cfg.prvtkey_pem = (const uint8_t *)get_client_key_start();
        ssl_cfg.prvtkey_len = get_client_key_size();
        ssl_cfg.port_secure = cfg->port;
        ssl_cfg.httpd.stack_size = CONFIG_HTTPS_STACK_SIZE;
        ssl_cfg.httpd.recv_wait_timeout = CONFIG_HTTP_SESSION_TIMEOUT;
        ssl_cfg.httpd.send_wait_timeout = CONFIG_HTTP_SESSION_TIMEOUT;
        ssl_cfg.httpd.max_uri_handlers = CONFIG_HTTP_MAX_HANDLERS;
        ssl_cfg.httpd.max_open_sockets = cfg->max_open_sockets ? cfg->max_open_sockets : 1;
        ssl_cfg.httpd.lru_purge_enable = true;
        ssl_cfg.httpd.ctrl_port = cfg->ctrl_port;
        ssl_cfg.httpd.uri_match_fn = httpd_uri_match_wildcard;
        if (httpd_ssl_start(&s_server, &ssl_cfg) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to start HTTPS");
            s_server = NULL;
            return;
        }
    } else {
        httpd_config_t http_cfg = HTTPD_DEFAULT_CONFIG();
        http_cfg.server_port = cfg->port;
        http_cfg.stack_size = CONFIG_HTTP_STACK_SIZE;
        http_cfg.max_uri_handlers = CONFIG_HTTP_MAX_HANDLERS;
        http_cfg.max_open_sockets = cfg->max_open_sockets ? cfg->max_open_sockets : 1;
        http_cfg.recv_wait_timeout = CONFIG_HTTP_SESSION_TIMEOUT;
        http_cfg.send_wait_timeout = CONFIG_HTTP_SESSION_TIMEOUT;
        http_cfg.lru_purge_enable = true;
        http_cfg.ctrl_port = cfg->ctrl_port;
        http_cfg.uri_match_fn = httpd_uri_match_wildcard;
        if (httpd_start(&s_server, &http_cfg) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to start HTTP");
            s_server = NULL;
            return;
        }
    }

    esp_log_level_set("httpd_parse", ESP_LOG_ERROR);
    esp_log_level_set("httpd_txrx", ESP_LOG_ERROR);
    esp_log_level_set("httpd_uri", ESP_LOG_ERROR);
    ESP_LOGI(TAG, "Started on port %d (%s)", cfg->port, cfg->secure ? "https" : "http");
    register_common_handlers();

    for (uint8_t i = 0; i < s_json_endpoint_count; i++) {
        httpd_register_uri_handler(s_server, &s_json_endpoints[i]);
    }
}

void http_shutdown(void) {
    if (!s_server) {
        ESP_LOGW(TAG, "Already stopped");
        return;
    }
    if (s_secure)
        httpd_ssl_stop(s_server);
    else
        httpd_stop(s_server);
    s_server = NULL;
    ESP_LOGI(TAG, "Stopped");
}

// Remembers the endpoint (once per uri + method) and registers it right away if the server runs
static void http_register_json(const httpd_uri_t *endpoint) {
    bool already_listed = false;
    for (uint8_t i = 0; i < s_json_endpoint_count; i++) {
        if (s_json_endpoints[i].method == endpoint->method &&
            strcmp(s_json_endpoints[i].uri, endpoint->uri) == 0) {
            already_listed = true;
            break;
        }
    }

    if (!already_listed) {
        if (s_json_endpoint_count < HTTP_MAX_JSON_ENDPOINTS) {
            s_json_endpoints[s_json_endpoint_count++] = *endpoint;
        } else {
            ESP_LOGE(TAG, "Too many JSON endpoints, %s not kept across restarts", endpoint->uri);
        }
    }

    if (s_server) {
        httpd_register_uri_handler(s_server, endpoint);
    }
}

void http_register_json_get(const char *uri, http_json_get_fn_t fn) {
    httpd_uri_t endpoint = {
        .uri = uri, .method = HTTP_GET, .handler = json_get_handler, .user_ctx = fn};
    http_register_json(&endpoint);
}

void http_register_json_get_by_name(const char *uri, http_json_get_by_name_fn_t fn) {
    httpd_uri_t endpoint = {
        .uri = uri, .method = HTTP_GET, .handler = http_json_get_by_name_handler, .user_ctx = fn};
    http_register_json(&endpoint);
}

void http_register_json_post(const char *uri, http_json_post_fn_t fn) {
    httpd_uri_t endpoint = {
        .uri = uri, .method = HTTP_POST, .handler = json_post_handler, .user_ctx = fn};
    http_register_json(&endpoint);
}

void http_set_not_found_redirect(const char *location) { s_not_found_redirect = location; }
