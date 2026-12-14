#include "oneway_service.h"

#include <assert.h>
#include <string.h>

#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "iohc_controller_store.h"
#include "iohc_radio_esp.h"
#include "mbedtls/platform_util.h"
#include "rf_capture.h"

static cc1101_t chip;
static cc1101_tuning_t tuning;
static cc1101_settings_t settings = {.frequency_hz = 868950000};
static bool radio_ready = true, capture_ready = true, stopping, active, pending;
static bool storage_fail, open_fails, close_fails;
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

bool rf_capture_active(void) { return active; }
bool rf_capture_pending(void) { return pending; }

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
}
