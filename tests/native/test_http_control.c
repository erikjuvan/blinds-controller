#include "http_status.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "command_execution.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "wifi_station.h"
#include "freertos/queue.h"

const char _binary_blind_controls_html_start[] = "<html>Browser controls</html>";
const char iohc_git_json[] = "{\"commit\":\"0123456789abcdef0123456789abcdef01234567\",\"dirty\":true}";

static httpd_uri_t routes[5];
static size_t registered;
static unsigned response_code, submissions;
static char response[1024];
static bool frame_denied;
static const char *request_id;
static iohc_command_t submitted;
static iohc_command_result_t next_result;
static iohc_command_complete_t completion;
static void *completion_context;
static bool delay_reply, queue_full;

const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t description = {
        .version = "0.1.0", .app_elf_sha256 = {[0] = 0xab, [31] = 0xef},
    };
    return &description;
}

esp_err_t httpd_start(httpd_handle_t *server, const httpd_config_t *config)
{
    assert(config->lru_purge_enable);
    *server = routes;
    return ESP_OK;
}

esp_err_t httpd_stop(httpd_handle_t server)
{
    assert(server == routes);
    return ESP_OK;
}

esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route)
{
    assert(server == routes && registered < sizeof(routes) / sizeof(routes[0]));
    routes[registered++] = *route;
    return ESP_OK;
}

size_t httpd_req_get_url_query_len(httpd_req_t *request) { return strlen(request->query); }

static esp_err_t copy_if_fits(const char *text, char *out, size_t size)
{
    if (!text || strlen(text) >= size) return ESP_FAIL;
    strcpy(out, text);
    return ESP_OK;
}

esp_err_t httpd_req_get_url_query_str(httpd_req_t *request, char *out, size_t size)
{
    return copy_if_fits(request->query, out, size);
}

esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *request, const char *key, char *out, size_t size)
{
    if (!strcmp(key, "X-IOHC-Request-ID")) {
        if (!request->request_id) return ESP_ERR_NOT_FOUND;
        return copy_if_fits(request->request_id, out, size);
    }
    assert(!strcmp(key, "X-IOHC-Command"));
    return copy_if_fits(request->confirmation, out, size);
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *request, const char *key, const char *value)
{
    (void)request;
    if (!strcmp(key, "X-Frame-Options")) {
        assert(!strcmp(value, "DENY"));
        frame_denied = true;
    } else {
        assert(!strcmp(key, "Cache-Control") && !strcmp(value, "no-store"));
    }
    return ESP_OK;
}

esp_err_t httpd_resp_set_status(httpd_req_t *request, const char *status)
{
    (void)request;
    response_code = (unsigned)atoi(status);
    return ESP_OK;
}

esp_err_t httpd_resp_set_type(httpd_req_t *request, const char *type)
{
    (void)request;
    assert(!strcmp(type, "application/json") || !strcmp(type, "text/html; charset=utf-8"));
    return ESP_OK;
}

esp_err_t httpd_resp_sendstr(httpd_req_t *request, const char *body)
{
    (void)request;
    return copy_if_fits(body, response, sizeof(response));
}

esp_err_t httpd_resp_send_err(httpd_req_t *request, httpd_err_code_t code, const char *message)
{
    assert(code == HTTPD_400_BAD_REQUEST);
    response_code = 400;
    return httpd_resp_sendstr(request, message);
}

QueueHandle_t xQueueCreateStatic(size_t capacity, size_t item_size,
                                 uint8_t *storage, StaticQueue_t *queue)
{
    assert(capacity == 1 && item_size == sizeof(iohc_command_result_t));
    *queue = (StaticQueue_t){.storage = storage, .capacity = capacity, .item_size = item_size};
    return queue;
}

int xQueueOverwrite(QueueHandle_t queue, const void *item)
{
    memcpy(queue->storage, item, queue->item_size);
    queue->count = 1;
    return pdPASS;
}

int xQueueReceive(QueueHandle_t queue, void *item, unsigned wait)
{
    assert(wait == 0 || wait == 750 || wait == 1500);
    if (!queue->count) return 0;
    memcpy(item, queue->storage, queue->item_size);
    queue->count = 0;
    return pdPASS;
}

int64_t esp_timer_get_time(void) { return 10000000; }

static esp_reset_reason_t reset_reason = ESP_RST_BROWNOUT;
static iohc_wifi_diagnostics_t wifi = {
    .power_save = "min_modem", .connected_us = 2200000, .rssi_available = true,
    .rssi_dbm = -64, .disconnect_count = 2, .last_disconnect_reason = 200,
};

esp_reset_reason_t esp_reset_reason(void) { return reset_reason; }
uint32_t esp_get_free_heap_size(void) { return 80000; }
uint32_t esp_get_minimum_free_heap_size(void) { return 70000; }
iohc_wifi_diagnostics_t iohc_wifi_station_diagnostics(void) { return wifi; }


bool iohc_command_submit(const iohc_command_t *command, iohc_command_complete_t complete,
                         void *context)
{
    assert(!completion);
    if (queue_full) return false;
    submitted = *command;
    ++submissions;
    if (delay_reply) {
        completion = complete;
        completion_context = context;
    } else {
        complete(context, &next_result);
    }
    return true;
}

static void request(httpd_method_t method, const char *path, const char *query,
                    const char *confirmation, size_t body_size, unsigned expected)
{
    httpd_req_t req = {
        .query = query, .confirmation = confirmation, .request_id = request_id, .content_len = body_size,
    };
    response_code = 200;
    response[0] = 0;
    for (size_t i = 0; i < registered; ++i) {
        if (routes[i].method == method && !strcmp(routes[i].uri, path)) {
            routes[i].handler(&req);
            assert(response_code == expected);
            return;
        }
    }
    assert(expected == 405);
}

int main(void)
{
    assert(iohc_http_status_start() == ESP_OK && registered == 5);
    request(HTTP_GET, "/", "", NULL, 0, 200);
    assert(frame_denied && !strcmp(response, _binary_blind_controls_html_start) && submissions == 0);

    request(HTTP_GET, "/api/command", "channel=1&action=up", "1", 0, 405);
    request(HTTP_POST, "/api/command", "channel=1&action=up", NULL, 0, 403);
    request(HTTP_POST, "/api/command", "channel=1&action=up", "1", 1, 400);
    request(HTTP_POST, "/api/command", "channel=6&action=up", "1", 0, 400);
    request(HTTP_POST, "/api/command", "channel=1&action=prog", "1", 0, 400);
    request(HTTP_POST, "/api/command", "channel=1&action=open-window", "1", 0, 400);
    request(HTTP_POST, "/api/command", "channel=1&action=up&pa=ff", "1", 0, 400);
    request(HTTP_GET, "/api/status", "channel=01", NULL, 0, 400);
    request(HTTP_GET, "/api/channels", "channel=1", NULL, 0, 400);
    assert(submissions == 0);

    const iohc_command_status_t identity = {
        .has_identity = true, .source = {0x49, 0, 5}, .last_reserved_sequence = 65535,
    };
    next_result.channels.channels[4] = identity;
    request(HTTP_GET, "/api/channels", "", NULL, 0, 200);
    assert(submitted.type == IOHC_COMMAND_CHANNELS);
    assert(!strcmp(response, "{\"channels\":[{\"channel\":1,\"has_identity\":false},"
                  "{\"channel\":2,\"has_identity\":false},{\"channel\":3,\"has_identity\":false},"
                  "{\"channel\":4,\"has_identity\":false},{\"channel\":5,\"has_identity\":true,"
                  "\"source\":\"490005\",\"last_reserved_sequence\":65535}]}"));
    next_result.diagnostics = (iohc_command_diagnostics_t){
        .radio_available = true, .marcstate = 13, .frequency_hz = 868950104,
        .rssi_available = true, .rssi_half_dbm = -181,
        .capture_ready = true, .capture_active = true, .capture_dropped = 2,
        .last_command = {.channel = 5, .action = IOHC_1W_STOP, .queue_wait_us = 1750, .rf_send_us = 101000},
    };
    request(HTTP_GET, "/api/diagnostics", "", NULL, 0, 200);
    assert(submitted.type == IOHC_COMMAND_DIAGNOSTICS);
    assert(strstr(response, "{\"frequency_hz\":868950104,\"marcstate\":13}"));
    assert(strstr(response, "\"rssi_half_dbm\":-181"));
    assert(strstr(response, "\"capture\":{\"ready\":true,\"active\":true,\"draining\":false,\"dropped\":2}"));
    assert(strstr(response, "\"firmware\":\"0.1.0\"") && !strstr(response, "key"));
    assert(strstr(response, "\"profile\":\"c3-supermini-usb-wifi-rx-tx\""));
    assert(strstr(response, "\"elf_sha256\":\"ab000000000000000000000000000000000000000000000000000000000000ef\""));
    assert(strstr(response, "\"git\":{\"commit\":\"0123456789abcdef0123456789abcdef01234567\",\"dirty\":true}"));
    assert(strstr(response, "\"system\":{\"uptime_ms\":10000,\"reset_reason\":\"Brownout\""));
    assert(strstr(response, "\"free_heap_bytes\":80000,\"minimum_free_heap_bytes\":70000"));
    assert(strstr(response, "\"wifi\":{\"power_save\":\"min_modem\",\"rssi_dbm\":-64,\"connected_ms\":2200,"
                            "\"disconnect_count\":2,\"last_disconnect_reason\":200}"));
    assert(strstr(response, "\"last_command\":{\"channel\":5,\"action\":\"STOP\","
                            "\"queue_wait_us\":1750,\"rf_send_us\":101000}"));
    next_result.diagnostics.standby = CC1101_STANDBY_SLEEP;
    next_result.diagnostics.rssi_available = false;
    next_result.diagnostics.last_command.radio_wake_us = 400;
    request(HTTP_GET, "/api/diagnostics", "", NULL, 0, 200);
    assert(strstr(response, "{\"frequency_hz\":868950104,\"marcstate\":null,\"standby\":\"sleep\"}"));
    assert(strstr(response, "\"rssi_half_dbm\":null"));
    assert(strstr(response, "\"radio_wake_us\":400"));
    reset_reason = ESP_RST_TASK_WDT;
    wifi = (iohc_wifi_diagnostics_t){.power_save = "none", .connected_us = -1};
    next_result.diagnostics = (iohc_command_diagnostics_t){0};
    request(HTTP_GET, "/api/diagnostics", "", NULL, 0, 200);
    assert(strstr(response, "\"radio\":null,\"rssi_half_dbm\":null"));
    assert(strstr(response, "\"reset_reason\":\"Task watchdog\""));
    assert(strstr(response, "\"rssi_dbm\":null,\"connected_ms\":null,"
                            "\"disconnect_count\":0,\"last_disconnect_reason\":null"));
    assert(strstr(response, "\"last_command\":null"));
    request(HTTP_GET, "/api/diagnostics", "channel=5", NULL, 0, 400);

    next_result.status = identity;
    request(HTTP_GET, "/api/status", "channel=5", NULL, 0, 200);
    assert(submitted.type == IOHC_COMMAND_STATUS && submitted.status_channel == 5);
    assert(!strcmp(response, "{\"channel\":5,\"has_identity\":true,"
                  "\"source\":\"490005\",\"last_reserved_sequence\":65535}"));

    next_result.oneway = (iohc_oneway_result_t){
        .outcome = IOHC_ONEWAY_COMPLETE, .send_result = IOHC_SEND_OK,
        .source = {0x49, 0, 5}, .copies_sent = 4, .last_reserved_sequence = 123,
    };
    const char *queries[] = {"channel=5&action=up", "channel=5&action=down",
                             "channel=5&action=stop", "channel=5&action=tilt-open",
                             "channel=5&action=tilt-close"};
    const iohc_oneway_action_t actions[] = {IOHC_1W_UP, IOHC_1W_DOWN, IOHC_1W_STOP,
                                            IOHC_1W_TILT_OPEN, IOHC_1W_TILT_CLOSE};
    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        request(HTTP_POST, "/api/command", queries[i], "1", 0, 200);
        assert(submitted.type == IOHC_COMMAND_ONEWAY && submitted.oneway.action == actions[i]);
        assert(submitted.oneway.channel == 5 && submitted.oneway.pa == 0x50);
        assert(submitted.oneway.start_deadline_us > esp_timer_get_time());
        assert(!strcmp(response, "{\"channel\":5,\"result\":\"sent\",\"source\":\"490005\","
                      "\"copies_sent\":4,\"last_reserved_sequence\":123,\"rx_restored\":true}"));
    }

    unsigned before_replay = submissions;
    request_id = "bad-id";
    request(HTTP_POST, "/api/command", queries[0], "1", 0, 400);
    assert(submissions == before_replay);
    request_id = "0123456789abcdef0123456789abcdef";
    request(HTTP_POST, "/api/command", queries[0], "1", 0, 200);
    request(HTTP_POST, "/api/command", queries[0], "1", 0, 409);
    assert(submissions == before_replay + 1 && strstr(response, "duplicate_command"));
    request_id = "0123456789abcdef0123456789abcdee";
    request(HTTP_POST, "/api/command", queries[0], "1", 0, 200);
    assert(submissions == before_replay + 2);
    request_id = NULL;

    next_result.oneway.send_result = IOHC_SEND_DENIED;
    next_result.oneway.copies_sent = 2;
    request(HTTP_POST, "/api/command", queries[2], "1", 0, 200);
    assert(strstr(response, "\"result\":\"channel_busy\"") && strstr(response, "\"copies_sent\":2"));

    next_result.oneway.send_result = IOHC_SEND_OK;
    next_result.oneway.outcome = IOHC_ONEWAY_RESTORE_FAILED;
    request(HTTP_POST, "/api/command", queries[2], "1", 0, 500);
    assert(strstr(response, "\"result\":\"sent\"") && strstr(response, "\"rx_restored\":false"));

    next_result.oneway.outcome = IOHC_ONEWAY_CAPTURE_UNAVAILABLE;
    request(HTTP_POST, "/api/command", queries[2], "1", 0, 409);
    assert(strstr(response, "\"result\":\"not_sent\""));

    queue_full = true;
    request(HTTP_POST, "/api/command", queries[2], "1", 0, 503);
    assert(strstr(response, "dispatcher_unavailable"));
    queue_full = false;
    delay_reply = true;
    request(HTTP_POST, "/api/command", queries[2], "1", 0, 504);
    assert(strstr(response, "\"result\":\"unknown\""));
    const unsigned prior = submissions;
    request(HTTP_POST, "/api/command", queries[0], "1", 0, 503);
    assert(submissions == prior);
    completion(completion_context, &next_result);
    completion = NULL;
    delay_reply = false;
    next_result.status = identity;
    request(HTTP_GET, "/api/status", "channel=5", NULL, 0, 200);
    assert(submissions == prior + 1);
}
