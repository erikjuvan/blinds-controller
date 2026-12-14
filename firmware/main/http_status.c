#include "http_status.h"

#include <stdio.h>
#include <string.h>

#include "command_execution.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/platform_util.h"

enum { MIN_KEY_LENGTH = 32, MAX_KEY_LENGTH = 64, STATUS_TIMEOUT_MS = 750 };

static QueueHandle_t status_reply;
static StaticQueue_t status_reply_state;
static uint8_t status_reply_storage[sizeof(iohc_command_status_t)];
static bool status_pending;

static bool authorized(httpd_req_t *request)
{
    const char prefix[] = "Bearer ";
    const char *key = request->user_ctx;
    const size_t key_length = strlen(key);
    char header[MAX_KEY_LENGTH + sizeof(prefix)];
    const bool match =
        httpd_req_get_hdr_value_len(request, "Authorization") == sizeof(prefix) - 1 + key_length &&
        httpd_req_get_hdr_value_str(request, "Authorization", header, sizeof(header)) == ESP_OK &&
        memcmp(header, prefix, sizeof(prefix) - 1) == 0 &&
        mbedtls_ct_memcmp(header + sizeof(prefix) - 1, key, key_length) == 0;
    mbedtls_platform_zeroize(header, sizeof(header));
    return match;
}

static void complete_status(void *context, const iohc_command_result_t *result)
{
    xQueueOverwrite(context, &result->status);
}

static esp_err_t controller_unavailable(httpd_req_t *request)
{
    httpd_resp_set_status(request, "503 Service Unavailable");
    return httpd_resp_sendstr(request, "Controller status unavailable");
}

static esp_err_t get_status(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    if (!authorized(request)) {
        httpd_resp_send_err(request, HTTPD_403_FORBIDDEN, "Invalid access key");
        return ESP_FAIL;
    }

    const char channel_parameter[] = "channel=";
    char query[sizeof(channel_parameter) + 1];
    if (request->content_len || httpd_req_get_url_query_len(request) != sizeof(query) - 1 ||
        httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        strncmp(query, channel_parameter, sizeof(channel_parameter) - 1) != 0 ||
        query[sizeof(channel_parameter) - 1] < '0' + IOHC_ONEWAY_FIRST_CHANNEL ||
        query[sizeof(channel_parameter) - 1] > '0' + IOHC_ONEWAY_LAST_CHANNEL) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Use channel=1 through channel=5");
        return ESP_FAIL;
    }

    iohc_command_status_t status;
    /* A timed-out request retains the mailbox until the application task replies. */
    if (status_pending) {
        if (xQueueReceive(status_reply, &status, 0) != pdPASS) return controller_unavailable(request);
        status_pending = false;
    }
    const unsigned channel = (unsigned)(query[sizeof(channel_parameter) - 1] - '0');
    const iohc_command_t command = {.type = IOHC_COMMAND_STATUS, .status_channel = channel};
    if (!iohc_command_submit(&command, complete_status, status_reply)) {
        return controller_unavailable(request);
    }
    status_pending = true;
    if (xQueueReceive(status_reply, &status, pdMS_TO_TICKS(STATUS_TIMEOUT_MS)) != pdPASS) {
        return controller_unavailable(request);
    }
    status_pending = false;
    if (status.error != ESP_OK) return controller_unavailable(request);

    char response[128];
    if (status.has_identity) {
        snprintf(response, sizeof(response),
                 "{\"channel\":%u,\"has_identity\":true,\"source\":\"%02x%02x%02x\","
                 "\"last_reserved_sequence\":%u}",
                 channel, (unsigned)status.source[0], (unsigned)status.source[1],
                 (unsigned)status.source[2], (unsigned)status.last_reserved_sequence);
    } else {
        snprintf(response, sizeof(response), "{\"channel\":%u,\"has_identity\":false}", channel);
    }
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_sendstr(request, response);
}

esp_err_t iohc_http_status_start(const char *access_key)
{
    const size_t key_length = strlen(access_key);
    if (!key_length) return ESP_ERR_NOT_FOUND;
    if (key_length < MIN_KEY_LENGTH || key_length > MAX_KEY_LENGTH ||
        strspn(access_key, "0123456789abcdefABCDEF") != key_length) {
        return ESP_ERR_INVALID_ARG;
    }
    status_reply = xQueueCreateStatic(1, sizeof(iohc_command_status_t),
                                     status_reply_storage, &status_reply_state);
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 2;
    config.send_wait_timeout = 2;

    httpd_handle_t server = NULL;
    esp_err_t result = httpd_start(&server, &config);
    if (result != ESP_OK) return result;
    const httpd_uri_t status_route = {
        .uri = "/api/status", .method = HTTP_GET, .handler = get_status, .user_ctx = (void *)access_key,
    };
    result = httpd_register_uri_handler(server, &status_route);
    if (result != ESP_OK) httpd_stop(server);
    return result;
}
