#include "http_status.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "build_profile.h"
#include "command_execution.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "git_provenance.h"
#include "hex_format.h"
#include "system_diagnostics.h"

enum {
    STATUS_TIMEOUT_MS = 750,
    COMMAND_TIMEOUT_MS = 1500,
    COMMAND_START_TIMEOUT_US = 400000,
    BENCH_PA = 0x50,
    STATUS_JSON_SIZE = 96,
    REQUEST_ID_LENGTH = 32,
    RECENT_REQUESTS = 32,
};

typedef enum {
    HTTP_COMMAND_COMPLETED,
    HTTP_COMMAND_UNAVAILABLE,
    HTTP_COMMAND_PENDING,
} http_command_state_t;

static QueueHandle_t command_reply;
static StaticQueue_t command_reply_state;
static uint8_t command_reply_storage[sizeof(iohc_command_result_t)];
static bool command_pending;
static char recent_requests[RECENT_REQUESTS][REQUEST_ID_LENGTH + 1];
static size_t next_request_id;

static void complete_command(void *context, const iohc_command_result_t *result)
{
    xQueueOverwrite(context, result);
}

/* HTTP handlers run on the server task. A timeout leaves the mailbox in use
 * until the application task replies, even if the client has disconnected. */
static http_command_state_t dispatch(const iohc_command_t *command, unsigned timeout_ms,
                                     iohc_command_result_t *result)
{
    if (command_pending) {
        if (xQueueReceive(command_reply, result, 0) != pdPASS) return HTTP_COMMAND_UNAVAILABLE;
        command_pending = false;
    }
    if (!iohc_command_submit(command, complete_command, command_reply)) {
        return HTTP_COMMAND_UNAVAILABLE;
    }
    command_pending = true;
    if (xQueueReceive(command_reply, result, pdMS_TO_TICKS(timeout_ms)) != pdPASS) {
        return HTTP_COMMAND_PENDING;
    }
    command_pending = false;
    return HTTP_COMMAND_COMPLETED;
}

static esp_err_t send_json(httpd_req_t *request, const char *status, const char *json)
{
    httpd_resp_set_status(request, status);
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_sendstr(request, json);
}

static esp_err_t controller_unavailable(httpd_req_t *request)
{
    httpd_resp_set_status(request, "503 Service Unavailable");
    return httpd_resp_sendstr(request, "Controller status unavailable");
}

static unsigned read_channel(const char *query)
{
    if (strncmp(query, "channel=", 8) != 0 ||
        query[8] < '0' + IOHC_ONEWAY_FIRST_CHANNEL ||
        query[8] > '0' + IOHC_ONEWAY_LAST_CHANNEL) {
        return 0;
    }
    return (unsigned)(query[8] - '0');
}

static size_t write_status(char *response, size_t size, unsigned channel,
                           const iohc_command_status_t *status)
{
    if (!status->has_identity) {
        return (size_t)snprintf(response, size, "{\"channel\":%u,\"has_identity\":false}", channel);
    }
    return (size_t)snprintf(response, size,
                            "{\"channel\":%u,\"has_identity\":true,\"source\":\"%02x%02x%02x\","
                            "\"last_reserved_sequence\":%u}",
                            channel, (unsigned)status->source[0], (unsigned)status->source[1],
                            (unsigned)status->source[2], (unsigned)status->last_reserved_sequence);
}

static esp_err_t get_status(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    char query[sizeof("channel=1")];
    unsigned channel;
    if (request->content_len || httpd_req_get_url_query_len(request) != sizeof(query) - 1 ||
        httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        !(channel = read_channel(query))) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Use channel=1 through channel=5");
        return ESP_FAIL;
    }

    const iohc_command_t command = {.type = IOHC_COMMAND_STATUS, .status_channel = channel};
    iohc_command_result_t result;
    if (dispatch(&command, STATUS_TIMEOUT_MS, &result) != HTTP_COMMAND_COMPLETED ||
        result.status.error != ESP_OK) return controller_unavailable(request);

    char response[STATUS_JSON_SIZE];
    write_status(response, sizeof(response), channel, &result.status);
    return send_json(request, "200 OK", response);
}

static esp_err_t get_channels(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    if (request->content_len || httpd_req_get_url_query_len(request)) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Use /api/channels without arguments");
        return ESP_FAIL;
    }

    const iohc_command_t command = {.type = IOHC_COMMAND_CHANNELS};
    iohc_command_result_t result;
    if (dispatch(&command, STATUS_TIMEOUT_MS, &result) != HTTP_COMMAND_COMPLETED ||
        result.channels.error != ESP_OK) return controller_unavailable(request);

    char response[sizeof("{\"channels\":[]}") + IOHC_COMMAND_CHANNEL_COUNT * STATUS_JSON_SIZE] =
        "{\"channels\":[";
    size_t length = strlen(response);
    for (unsigned i = 0; i < IOHC_COMMAND_CHANNEL_COUNT; ++i) {
        if (i) response[length++] = ',';
        length += write_status(response + length, sizeof(response) - length,
                               IOHC_ONEWAY_FIRST_CHANNEL + i, &result.channels.channels[i]);
    }
    memcpy(response + length, "]}", sizeof("]}"));
    return send_json(request, "200 OK", response);
}

static esp_err_t get_diagnostics(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    if (request->content_len || httpd_req_get_url_query_len(request)) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Use /api/diagnostics without arguments");
        return ESP_FAIL;
    }

    const iohc_command_t command = {.type = IOHC_COMMAND_DIAGNOSTICS};
    iohc_command_result_t result;
    if (dispatch(&command, STATUS_TIMEOUT_MS, &result) != HTTP_COMMAND_COMPLETED) {
        return controller_unavailable(request);
    }
    const iohc_command_diagnostics_t *status = &result.diagnostics;
    char radio[96] = "null";
    if (status->radio_available) {
        const char *standby = cc1101_standby_name(status->standby);
        if (standby) {
            snprintf(radio, sizeof(radio), "{\"frequency_hz\":%" PRIu32
                     ",\"marcstate\":null,\"standby\":\"%s\"}", status->frequency_hz, standby);
        } else {
            snprintf(radio, sizeof(radio), "{\"frequency_hz\":%" PRIu32 ",\"marcstate\":%u}",
                     status->frequency_hz, (unsigned)status->marcstate);
        }
    }
    char rssi[16] = "null";
    if (status->rssi_available) snprintf(rssi, sizeof(rssi), "%d", status->rssi_half_dbm);

    const esp_app_desc_t *app = esp_app_get_description();
    const char *version = app->version;
    if (strspn(version, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._+-") != strlen(version)) {
        version = "unknown";
    }
    char sha[sizeof(app->app_elf_sha256) * 2 + 1];
    encode_hex(sha, app->app_elf_sha256, sizeof(app->app_elf_sha256));

    char response[464 + sizeof(IOHC_PROFILE) + IOHC_SYSTEM_JSON_SIZE];
    const int prefix = snprintf(response, sizeof(response),
                                "{\"radio\":%s,\"rssi_half_dbm\":%s,\"capture\":{\"ready\":%s,\"active\":%s,"
                                "\"draining\":%s,\"dropped\":%" PRIu32 "},\"firmware\":\"%s\",\"elf_sha256\":\"%s\","
                                "\"profile\":\"" IOHC_PROFILE "\",\"git\":%s,\"system\":",
                                radio, rssi, status->capture_ready ? "true" : "false",
                                status->capture_active ? "true" : "false", status->capture_draining ? "true" : "false",
                                status->capture_dropped, version, sha, iohc_git_json);
    if (prefix < 0 || (size_t)prefix >= sizeof(response) - 1 ||
        !iohc_system_diagnostics_json(response + prefix, sizeof(response) - (size_t)prefix - 1,
                                      &status->last_command)) {
        return controller_unavailable(request);
    }
    const size_t length = strlen(response);
    response[length] = '}';
    response[length + 1] = '\0';
    return send_json(request, "200 OK", response);
}

static bool read_action(const char *name, iohc_oneway_action_t *action)
{
    static const struct {
        const char *name;
        iohc_oneway_action_t action;
    } actions[] = {
        {"up", IOHC_1W_UP}, {"down", IOHC_1W_DOWN}, {"stop", IOHC_1W_STOP},
        {"tilt-open", IOHC_1W_TILT_OPEN}, {"tilt-close", IOHC_1W_TILT_CLOSE},
    };
    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        if (strcmp(name, actions[i].name) == 0) {
            *action = actions[i].action;
            return true;
        }
    }
    return false;
}

static esp_err_t send_command_result(httpd_req_t *request, unsigned channel,
                                     const iohc_oneway_result_t *result)
{
    char response[192];
    switch (result->outcome) {
    case IOHC_ONEWAY_REQUEST_EXPIRED:
        return send_json(request, "503 Service Unavailable",
                         "{\"result\":\"not_sent\",\"error\":\"start_deadline_expired\"}");
    case IOHC_ONEWAY_RADIO_UNAVAILABLE:
        return send_json(request, "503 Service Unavailable",
                         "{\"result\":\"not_sent\",\"error\":\"radio_unavailable\"}");
    case IOHC_ONEWAY_CAPTURE_UNAVAILABLE:
        return send_json(request, "409 Conflict",
                         "{\"result\":\"not_sent\",\"error\":\"requires_idle_capture_at_868950000\"}");
    case IOHC_ONEWAY_REQUEST_UNAVAILABLE:
        return send_json(request, "503 Service Unavailable",
                         "{\"result\":\"not_sent\",\"error\":\"command_unavailable\"}");
    case IOHC_ONEWAY_COMPLETE:
    case IOHC_ONEWAY_RESTORE_FAILED:
        break;
    }
    const bool restored = result->outcome == IOHC_ONEWAY_COMPLETE;
    snprintf(response, sizeof(response),
             "{\"channel\":%u,\"result\":\"%s\",\"source\":\"%02x%02x%02x\","
             "\"copies_sent\":%u,\"last_reserved_sequence\":%u,\"rx_restored\":%s}",
             channel, iohc_oneway_send_status(result->send_result), (unsigned)result->source[0],
             (unsigned)result->source[1], (unsigned)result->source[2], result->copies_sent,
             (unsigned)result->last_reserved_sequence, restored ? "true" : "false");
    return send_json(request, restored ? "200 OK" : "500 Internal Server Error", response);
}

typedef enum {
    REQUEST_NEW,
    REQUEST_INVALID,
    REQUEST_DUPLICATE,
} request_id_state_t;

static request_id_state_t remember_request(httpd_req_t *request)
{
    char id[REQUEST_ID_LENGTH + 1];
    const esp_err_t error = httpd_req_get_hdr_value_str(request, "X-IOHC-Request-ID", id, sizeof(id));
    if (error == ESP_ERR_NOT_FOUND) return REQUEST_NEW;
    if (error != ESP_OK || strlen(id) != REQUEST_ID_LENGTH ||
        strspn(id, "0123456789abcdef") != REQUEST_ID_LENGTH) {
        return REQUEST_INVALID;
    }
    for (size_t i = 0; i < RECENT_REQUESTS; ++i) {
        if (strcmp(id, recent_requests[i]) == 0) return REQUEST_DUPLICATE;
    }
    memcpy(recent_requests[next_request_id], id, sizeof(id));
    next_request_id = (next_request_id + 1) % RECENT_REQUESTS;
    return REQUEST_NEW;
}

static esp_err_t post_command(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    /* This header prevents ordinary cross-origin forms and simple requests from sending RF. */
    char confirmation[sizeof("1")];
    if (httpd_req_get_hdr_value_str(request, "X-IOHC-Command", confirmation,
                                   sizeof(confirmation)) != ESP_OK || strcmp(confirmation, "1")) {
        return send_json(request, "403 Forbidden",
                         "{\"result\":\"not_sent\",\"error\":\"command_header_required\"}");
    }

    char query[sizeof("channel=1&action=tilt-close")];
    const char delimiter[] = "&action=";
    const size_t action_offset = sizeof("channel=1") - 1;
    unsigned channel;
    iohc_oneway_action_t action;
    if (request->content_len ||
        httpd_req_get_url_query_len(request) <= action_offset + sizeof(delimiter) - 1 ||
        httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        !(channel = read_channel(query)) ||
        strncmp(query + action_offset, delimiter, sizeof(delimiter) - 1) != 0 ||
        !read_action(query + action_offset + sizeof(delimiter) - 1, &action)) {
        return send_json(request, "400 Bad Request",
                         "{\"result\":\"not_sent\",\"error\":\"invalid_command\"}");
    }

    switch (remember_request(request)) {
    case REQUEST_INVALID:
        return send_json(request, "400 Bad Request",
                         "{\"result\":\"not_sent\",\"error\":\"invalid_request_id\"}");
    case REQUEST_DUPLICATE:
        return send_json(request, "409 Conflict",
                         "{\"result\":\"unknown\",\"error\":\"duplicate_command\"}");
    case REQUEST_NEW:
        break;
    }

    const iohc_command_t command = {
        .type = IOHC_COMMAND_ONEWAY,
        .oneway = {
            .action = action, .channel = channel, .pa = BENCH_PA,
            .start_deadline_us = esp_timer_get_time() + COMMAND_START_TIMEOUT_US,
        },
    };
    iohc_command_result_t result;
    switch (dispatch(&command, COMMAND_TIMEOUT_MS, &result)) {
    case HTTP_COMMAND_UNAVAILABLE:
        return send_json(request, "503 Service Unavailable",
                         "{\"result\":\"not_sent\",\"error\":\"dispatcher_unavailable\"}");
    case HTTP_COMMAND_PENDING:
        return send_json(request, "504 Gateway Timeout",
                         "{\"result\":\"unknown\",\"error\":\"completion_pending\"}");
    case HTTP_COMMAND_COMPLETED:
        return send_command_result(request, channel, &result.oneway);
    }
    return ESP_FAIL;
}

extern const char _binary_blind_controls_html_start[];

static esp_err_t get_controls(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "X-Frame-Options", "DENY");
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_sendstr(request, _binary_blind_controls_html_start);
}

esp_err_t iohc_http_status_start(void)
{
    command_reply = xQueueCreateStatic(1, sizeof(iohc_command_result_t),
                                      command_reply_storage, &command_reply_state);
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 2;
    config.send_wait_timeout = 2;

    httpd_handle_t server = NULL;
    esp_err_t result = httpd_start(&server, &config);
    if (result != ESP_OK) return result;
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = get_controls},
        {.uri = "/api/status", .method = HTTP_GET, .handler = get_status},
        {.uri = "/api/channels", .method = HTTP_GET, .handler = get_channels},
        {.uri = "/api/diagnostics", .method = HTTP_GET, .handler = get_diagnostics},
        {.uri = "/api/command", .method = HTTP_POST, .handler = post_command},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        result = httpd_register_uri_handler(server, &routes[i]);
        if (result != ESP_OK) {
            httpd_stop(server);
            return result;
        }
    }
    return ESP_OK;
}
