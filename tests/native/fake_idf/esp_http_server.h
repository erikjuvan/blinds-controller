#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

typedef void *httpd_handle_t;

typedef struct {
    const char *query;
    const char *confirmation;
    const char *request_id;
    size_t content_len;
} httpd_req_t;

typedef enum { HTTP_GET, HTTP_POST } httpd_method_t;
typedef enum { HTTPD_400_BAD_REQUEST } httpd_err_code_t;

typedef struct {
    const char *uri;
    httpd_method_t method;
    esp_err_t (*handler)(httpd_req_t *request);
} httpd_uri_t;

typedef struct {
    bool lru_purge_enable;
    unsigned recv_wait_timeout;
    unsigned send_wait_timeout;
} httpd_config_t;

#define HTTPD_DEFAULT_CONFIG() ((httpd_config_t){0})

esp_err_t httpd_start(httpd_handle_t *server, const httpd_config_t *config);
esp_err_t httpd_stop(httpd_handle_t server);
esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route);
size_t httpd_req_get_url_query_len(httpd_req_t *request);
esp_err_t httpd_req_get_url_query_str(httpd_req_t *request, char *out, size_t size);
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *request, const char *key, char *out, size_t size);
esp_err_t httpd_resp_set_hdr(httpd_req_t *request, const char *key, const char *value);
esp_err_t httpd_resp_set_status(httpd_req_t *request, const char *status);
esp_err_t httpd_resp_set_type(httpd_req_t *request, const char *type);
esp_err_t httpd_resp_sendstr(httpd_req_t *request, const char *body);
esp_err_t httpd_resp_send_err(httpd_req_t *request, httpd_err_code_t code, const char *message);
