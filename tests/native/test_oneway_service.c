#include "command_execution.h"
#include "oneway_service.h"

#include <assert.h>
#include <string.h>

#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "iohc_controller_store.h"
#include "iohc_radio_esp.h"
#include "mbedtls/platform_util.h"
#include "rf_capture.h"

static cc1101_t chip;
static cc1101_tuning_t tuning;
static cc1101_settings_t settings = {.frequency_hz = 868950000};
static bool radio_ready = true, capture_ready = true, stopping, active, pending;
static bool storage_fail, open_fails, close_fails, wake_fails;
static uint8_t marcstate = 13;
static unsigned rssi_reads;
static uint32_t config_id = 1;
static const iohc_oneway_service_t service = {
    .radio = &chip, .requested = &settings, .tuning = &tuning, .config_id = &config_id,
    .radio_ready = &radio_ready, .capture_ready = &capture_ready, .capture_stopping = &stopping,
    .data_pin = 3, .carrier_pin = 10,
};

static uint16_t reserved[6];
static unsigned reservations, opened, closed, restored, attempts;
static uint8_t sent_command[8];
static uint16_t sent_sequence[8];
static unsigned deny_attempt;
static int64_t tick_us;
static iohc_cc1101_t adapter;

QueueHandle_t xQueueCreateStatic(size_t capacity, size_t item_size,
                                 uint8_t *storage, StaticQueue_t *queue)
{
    *queue = (StaticQueue_t){.storage = storage, .capacity = capacity, .item_size = item_size};
    return queue;
}

int xQueueSend(QueueHandle_t queue, const void *item, unsigned wait)
{
    assert(wait == 0);
    if (queue->count == queue->capacity) return 0;
    const size_t tail = (queue->head + queue->count) % queue->capacity;
    memcpy(queue->storage + tail * queue->item_size, item, queue->item_size);
    ++queue->count;
    return pdPASS;
}

int xQueueReceive(QueueHandle_t queue, void *item, unsigned wait)
{
    assert(wait == 0);
    if (!queue->count) return 0;
    memcpy(item, queue->storage + queue->head * queue->item_size, queue->item_size);
    queue->head = (queue->head + 1) % queue->capacity;
    --queue->count;
    return pdPASS;
}

bool rf_capture_active(void) { return active; }
bool rf_capture_pending(void) { return pending; }

rf_statistics_t rf_capture_statistics(void) { return (rf_statistics_t){.dropped = 2}; }

bool cc1101_state(cc1101_t *radio, uint8_t *state)
{
    assert(radio == &chip && radio_ready);
    *state = marcstate;
    return true;
}

bool cc1101_wake_rx(cc1101_t *radio)
{
    assert(radio == &chip && radio->standby != CC1101_STANDBY_NONE);
    tick_us += 400;
    if (wake_fails) return false;
    radio->standby = CC1101_STANDBY_NONE;
    return true;
}

bool cc1101_rssi(cc1101_t *radio, int *half_dbm)
{
    assert(radio == &chip && marcstate == 13);
    ++rssi_reads;
    *half_dbm = -181;
    return true;
}

esp_err_t rf_capture_deinit(void)
{
    assert(capture_ready && !active && !pending);
    return ESP_OK;
}

esp_err_t rf_capture_init(int pin)
{
    assert(pin == service.data_pin && !capture_ready);
    return ESP_OK;
}

bool cc1101_start(cc1101_t *radio, const cc1101_tuning_t *configured)
{
    assert(radio == &chip && configured == &tuning);
    ++restored;
    return true;
}

esp_err_t iohc_reserve_oneway(unsigned channel, bool programming, iohc_oneway_identity_t *identity)
{
    assert(channel >= 1 && channel <= 5 && radio_ready && capture_ready);
    ++reservations;
    if (storage_fail) return ESP_FAIL;
    identity->own[0] = 0x49;
    identity->own[2] = (uint8_t)channel;
    identity->sequence = (uint16_t)(reserved[channel] + 1);
    reserved[channel] += programming ? 2 : 1;
    return ESP_OK;
}

esp_err_t iohc_load_oneway(unsigned channel, iohc_oneway_identity_t *identity)
{
    assert(channel >= 1 && channel <= 5 && radio_ready);
    if (!reserved[channel]) return ESP_ERR_NOT_FOUND;
    identity->own[2] = (uint8_t)channel;
    identity->sequence = reserved[channel];
    memset(identity->key, 0x7b, sizeof(identity->key));
    return ESP_OK;
}

bool iohc_esp_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16])
{
    (void)key;
    memcpy(out, in, 16);
    return true;
}

void mbedtls_platform_zeroize(void *data, size_t size) { memset(data, 0, size); }

int64_t esp_timer_get_time(void) { return tick_us; }
void esp_rom_delay_us(uint32_t duration) { tick_us += duration; }

esp_err_t iohc_esp_radio_open(cc1101_t *radio, const cc1101_tuning_t *configured, uint8_t pa,
                              int data_pin, int carrier_pin, iohc_cc1101_t **opened_adapter)
{
    assert(radio == &chip && configured == &tuning && pa == 0x50);
    assert(data_pin == service.data_pin && carrier_pin == service.carrier_pin && !capture_ready);
    ++opened;
    attempts = 0;
    tick_us = 100;
    *opened_adapter = &adapter;
    return open_fails ? ESP_FAIL : ESP_OK;
}

iohc_send_result_t iohc_cc1101_send_oneway(iohc_cc1101_t *radio, const iohc_wire_frame_t *frame,
                                           uint64_t deadline)
{
    assert(radio == &adapter && attempts < 8 && deadline == 1000100);
    assert(tick_us == 100 + (int64_t)attempts * 30000);
    sent_command[attempts] = frame->bytes[8];
    const size_t sequence_offset = frame->bytes[8] == 0x30 ? frame->size - 4 : frame->size - 10;
    sent_sequence[attempts] = (uint16_t)frame->bytes[sequence_offset] << 8 |
                              frame->bytes[sequence_offset + 1];
    ++attempts;
    return attempts == deny_attempt ? IOHC_SEND_DENIED : IOHC_SEND_OK;
}

esp_err_t iohc_esp_radio_close(void)
{
    ++closed;
    return close_fails ? ESP_FAIL : ESP_OK;
}

static unsigned completions;

typedef struct {
    unsigned order;
    iohc_command_result_t result;
} completion_t;

static void record_completion(void *context, const iohc_command_result_t *result)
{
    completion_t *completion = context;
    completion->order = ++completions;
    completion->result = *result;
}

static void test_command_execution(void)
{
    const iohc_command_t move = {
        .type = IOHC_COMMAND_ONEWAY, .oneway = {.action = IOHC_1W_UP, .channel = 4, .pa = 0x50},
    };
    const iohc_command_t stop = {
        .type = IOHC_COMMAND_ONEWAY, .oneway = {.action = IOHC_1W_STOP, .channel = 4, .pa = 0x50},
    };
    const iohc_command_t status = {.type = IOHC_COMMAND_STATUS, .status_channel = 4};
    const iohc_command_t list = {.type = IOHC_COMMAND_CHANNELS};
    completion_t blocked = {0}, before = {0}, sent = {0}, after = {0}, rejected = {0};
    assert(!iohc_command_submit(&move, record_completion, &rejected));
    tick_us = 0;
    iohc_command_queue_init();
    assert(iohc_command_submit(&move, record_completion, &blocked));
    iohc_command_t submitted = status;
    assert(iohc_command_submit(&submitted, record_completion, &before));
    submitted = stop;
    assert(iohc_command_submit(&submitted, record_completion, &sent));
    submitted = status;
    assert(iohc_command_submit(&submitted, record_completion, &after));
    submitted.status_channel = 5;
    assert(!iohc_command_submit(&status, record_completion, &rejected));
    assert(reserved[4] == 0 && completions == 0);
    assert(iohc_command_execute(&service, &status).status.error == ESP_ERR_INVALID_STATE);

    radio_ready = capture_ready = true;
    deny_attempt = 0;
    open_fails = close_fails = false;
    assert(!iohc_command_execute(&service, &status).status.has_identity);
    stopping = true;
    assert(iohc_command_service_next(&service));
    assert(blocked.order == 1 && blocked.result.oneway.outcome == IOHC_ONEWAY_CAPTURE_UNAVAILABLE);
    assert(reserved[4] == 0);

    stopping = false;
    iohc_command_service_next(&service);
    assert(before.order == 2 && before.result.status.error == ESP_OK && !before.result.status.has_identity);
    assert(iohc_command_execute(&service, &move).oneway.last_reserved_sequence == 1);
    assert(iohc_command_last_timing().queue_wait_us == 0);
    chip.standby = CC1101_STANDBY_SLEEP;
    iohc_command_service_next(&service);
    assert(sent.order == 3 && sent.result.oneway.send_result == IOHC_SEND_OK);
    assert(sent.result.oneway.last_reserved_sequence == 2 && reserved[4] == 2);
    const iohc_command_timing_t timing = iohc_command_last_timing();
    assert(timing.channel == 4 && timing.action == IOHC_1W_STOP);
    assert(timing.queue_wait_us == 90100 && timing.rf_send_us == 90000 && timing.radio_wake_us == 400);
    assert(chip.standby == CC1101_STANDBY_NONE);
    iohc_command_service_next(&service);
    assert(after.order == 4 && after.result.status.error == ESP_OK && after.result.status.has_identity);
    assert(after.result.status.source[2] == 4 && after.result.status.last_reserved_sequence == 2);
    assert(!iohc_command_service_next(&service));
    assert(completions == 4 && rejected.order == 0);

    const iohc_command_channels_t snapshot = iohc_command_execute(&service, &list).channels;
    assert(snapshot.error == ESP_OK && !snapshot.channels[0].has_identity);
    assert(snapshot.channels[3].has_identity && snapshot.channels[3].last_reserved_sequence == 2);

    iohc_command_t expired = stop;
    expired.oneway.start_deadline_us = tick_us;
    assert(iohc_command_execute(&service, &expired).oneway.outcome == IOHC_ONEWAY_REQUEST_EXPIRED);
    assert(iohc_command_last_timing().rf_send_us == -1);
    assert(reserved[4] == 2);

    uint8_t key[IOHC_KEY_SIZE] = {0};
    const iohc_command_status_t local = iohc_command_read_status(4, key);
    assert(local.has_identity && local.last_reserved_sequence == 2 && key[0] == 0x7b);

    chip.standby = CC1101_STANDBY_IDLE;
    expired.oneway.start_deadline_us = tick_us + 100;
    assert(iohc_command_execute(&service, &expired).oneway.outcome == IOHC_ONEWAY_REQUEST_EXPIRED);
    assert(reserved[4] == 2 && chip.standby == CC1101_STANDBY_NONE);

    chip.standby = CC1101_STANDBY_SLEEP;
    wake_fails = true;
    assert(iohc_command_execute(&service, &stop).oneway.outcome == IOHC_ONEWAY_RADIO_UNAVAILABLE);
    assert(reserved[4] == 2 && !radio_ready);
    wake_fails = false;
    chip.standby = CC1101_STANDBY_NONE;
}

static void test_diagnostics(void)
{
    const iohc_command_t command = {.type = IOHC_COMMAND_DIAGNOSTICS};
    radio_ready = capture_ready = active = true;
    tuning.actual.frequency_hz = 868950104;
    const unsigned before = reservations;
    iohc_command_diagnostics_t status = iohc_command_execute(&service, &command).diagnostics;
    assert(status.radio_available && status.frequency_hz == 868950104 && status.marcstate == 13);
    assert(status.capture_ready && status.capture_active && status.capture_dropped == 2);
    assert(status.rssi_available && status.rssi_half_dbm == -181 && rssi_reads == 1);

    marcstate = 1;
    status = iohc_command_execute(&service, &command).diagnostics;
    assert(status.radio_available && !status.rssi_available && rssi_reads == 1);
    chip.standby = CC1101_STANDBY_SLEEP;
    status = iohc_command_execute(&service, &command).diagnostics;
    assert(status.radio_available && status.standby == CC1101_STANDBY_SLEEP && !status.rssi_available);
    assert(chip.standby == CC1101_STANDBY_SLEEP);
    radio_ready = false;
    status = iohc_command_execute(&service, &command).diagnostics;
    assert(!status.radio_available && !status.rssi_available && status.capture_active);
    assert(reservations == before && rssi_reads == 1);
}

int main(void)
{
    iohc_oneway_request_t request = {.action = IOHC_1W_UP, .channel = 3, .pa = 0x50};
    active = true;
    assert(iohc_oneway_execute(&service, &request).outcome == IOHC_ONEWAY_CAPTURE_UNAVAILABLE);
    active = false;
    pending = true;
    assert(iohc_oneway_execute(&service, &request).outcome == IOHC_ONEWAY_CAPTURE_UNAVAILABLE);
    pending = false;
    stopping = true;
    assert(iohc_oneway_execute(&service, &request).outcome == IOHC_ONEWAY_CAPTURE_UNAVAILABLE);
    stopping = false;
    request.action = IOHC_1W_REMOVE;
    assert(iohc_oneway_execute(&service, &request).outcome == IOHC_ONEWAY_REQUEST_UNAVAILABLE);
    assert(reservations == 0 && opened == 0 && restored == 0);

    request.action = IOHC_1W_UP;
    storage_fail = true;
    assert(iohc_oneway_execute(&service, &request).outcome == IOHC_ONEWAY_REQUEST_UNAVAILABLE);
    assert(reservations == 1 && reserved[3] == 0 && opened == 0);
    storage_fail = false;
    iohc_oneway_result_t result = iohc_oneway_execute(&service, &request);
    assert(result.outcome == IOHC_ONEWAY_COMPLETE && result.send_result == IOHC_SEND_OK);
    assert(result.source[2] == 3 && result.last_reserved_sequence == 1 && result.copies_sent == 4);
    assert(reserved[3] == 1 && capture_ready && restored == 1 && config_id == 2);
    for (unsigned i = 0; i < 4; ++i) assert(sent_command[i] == 0 && sent_sequence[i] == 1);

    request.action = IOHC_1W_OPEN_WINDOW;
    result = iohc_oneway_execute(&service, &request);
    assert(result.outcome == IOHC_ONEWAY_COMPLETE && result.copies_sent == 4);
    for (unsigned i = 0; i < 4; ++i) assert(sent_command[i] == 0x2e && sent_sequence[i] == 2);

    request.action = IOHC_1W_PROGRAM;
    request.channel = 2;
    result = iohc_oneway_execute(&service, &request);
    assert(result.outcome == IOHC_ONEWAY_COMPLETE && result.copies_sent == 8);
    assert(result.source[2] == 2 && result.last_reserved_sequence == 2 && reserved[3] == 2);
    for (unsigned i = 0; i < 4; ++i) assert(sent_command[i] == 0x39 && sent_sequence[i] == 1);
    for (unsigned i = 4; i < 8; ++i) assert(sent_command[i] == 0x30 && sent_sequence[i] == 2);

    deny_attempt = 3;
    result = iohc_oneway_execute(&service, &request);
    assert(result.outcome == IOHC_ONEWAY_COMPLETE && result.send_result == IOHC_SEND_DENIED);
    assert(result.copies_sent == 2 && result.last_reserved_sequence == 4 && attempts == 3);
    assert(capture_ready && radio_ready && reserved[2] == 4);
    open_fails = true;
    result = iohc_oneway_execute(&service, &request);
    assert(result.outcome == IOHC_ONEWAY_COMPLETE && result.send_result == IOHC_SEND_FAULT);
    assert(result.copies_sent == 0 && result.last_reserved_sequence == 6);
    assert(capture_ready && radio_ready && restored == 5 && closed == 5);

    close_fails = true;
    result = iohc_oneway_execute(&service, &request);
    assert(result.outcome == IOHC_ONEWAY_RESTORE_FAILED && result.last_reserved_sequence == 8);
    assert(!capture_ready && !radio_ready && restored == 5 && closed == 6);
    assert(iohc_oneway_execute(&service, &request).outcome == IOHC_ONEWAY_RADIO_UNAVAILABLE);
    test_command_execution();
    test_diagnostics();
}
