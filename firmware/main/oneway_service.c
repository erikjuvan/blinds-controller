#include "oneway_service.h"

#include <string.h>

#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "iohc_controller_store.h"
#include "iohc_radio_esp.h"
#include "mbedtls/platform_util.h"
#include "rf_capture.h"

bool iohc_restore_diagnostic_rx(const iohc_oneway_service_t *service, bool released)
{
    *service->radio_ready = released && cc1101_start(service->radio, service->tuning);
    if (*service->radio_ready) {
        ++*service->config_id;
        if (!*service->capture_ready) {
            *service->capture_ready = rf_capture_init(service->data_pin) == ESP_OK;
        }
    }
    return *service->radio_ready && *service->capture_ready;
}

iohc_oneway_result_t iohc_oneway_execute(const iohc_oneway_service_t *service,
                                         const iohc_oneway_request_t *request)
{
    iohc_oneway_result_t result = {.outcome = IOHC_ONEWAY_REQUEST_UNAVAILABLE,
                                   .send_result = IOHC_SEND_FAULT, .rf_send_us = -1};
    if (request->start_deadline_us && esp_timer_get_time() >= request->start_deadline_us) {
        result.outcome = IOHC_ONEWAY_REQUEST_EXPIRED;
        return result;
    }
    if (!*service->radio_ready) {
        result.outcome = IOHC_ONEWAY_RADIO_UNAVAILABLE;
        return result;
    }
    if (service->requested->frequency_hz != 868950000 || !*service->capture_ready ||
        rf_capture_active() || rf_capture_pending() || *service->capture_stopping) {
        result.outcome = IOHC_ONEWAY_CAPTURE_UNAVAILABLE;
        return result;
    }
    if (request->action < IOHC_1W_UP || request->action > IOHC_1W_PROGRAM ||
        request->action == IOHC_1W_ADD || request->action == IOHC_1W_REMOVE) {
        return result;
    }

    if (service->radio->standby != CC1101_STANDBY_NONE) {
        const int64_t wake_started_us = esp_timer_get_time();
        const bool awake = cc1101_wake_rx(service->radio);
        result.radio_wake_us = esp_timer_get_time() - wake_started_us;
        if (!awake) {
            *service->radio_ready = false;
            result.outcome = IOHC_ONEWAY_RADIO_UNAVAILABLE;
            return result;
        }
        if (request->start_deadline_us && esp_timer_get_time() >= request->start_deadline_us) {
            result.outcome = IOHC_ONEWAY_REQUEST_EXPIRED;
            return result;
        }
    }

    const bool programming = request->action == IOHC_1W_PROGRAM;
    const iohc_oneway_action_t first = programming ? IOHC_1W_REMOVE : request->action;
    const size_t count = programming ? 2 : 1;
    iohc_oneway_identity_t identity = {0};
    iohc_wire_frame_t frames[2] = {0};
    const esp_err_t reserved = iohc_reserve_oneway(request->channel, programming, &identity);
    const bool built = reserved == ESP_OK &&
        iohc_oneway_frame(&frames[0], first, identity.own, identity.key,
                          identity.sequence, iohc_esp_encrypt_block) &&
        (!programming ||
         iohc_oneway_frame(&frames[1], IOHC_1W_ADD, identity.own, identity.key,
                           (uint16_t)(identity.sequence + 1), iohc_esp_encrypt_block));
    memcpy(result.source, identity.own, sizeof(result.source));
    if (reserved == ESP_OK) {
        result.last_reserved_sequence = (uint16_t)(identity.sequence + count - 1);
    }
    mbedtls_platform_zeroize(&identity, sizeof(identity));
    if (!built || rf_capture_deinit() != ESP_OK) {
        mbedtls_platform_zeroize(frames, sizeof(frames));
        return result;
    }

    *service->capture_ready = false;
    iohc_cc1101_t *adapter;
    if (iohc_esp_radio_open(service->radio, service->tuning, request->pa,
                            service->data_pin, service->carrier_pin, &adapter) == ESP_OK) {
        const int64_t rf_start_us = esp_timer_get_time();
        const uint64_t deadline = (uint64_t)rf_start_us + 1000000;
        int64_t next_copy_us = 0;
        result.send_result = IOHC_SEND_OK;
        for (size_t frame = 0; frame < count && result.send_result == IOHC_SEND_OK; ++frame) {
            for (unsigned copy = 0; copy < 4; ++copy) {
                /* Match the verified C3 copy cadence with the 512-bit preamble. */
                const int64_t wait_us = next_copy_us - esp_timer_get_time();
                if (wait_us > 0) esp_rom_delay_us((uint32_t)wait_us);
                next_copy_us = esp_timer_get_time() + 30000;
                result.send_result = iohc_cc1101_send_oneway(adapter, &frames[frame], deadline);
                if (result.send_result != IOHC_SEND_OK) break;
                ++result.copies_sent;
            }
        }
        result.rf_send_us = esp_timer_get_time() - rf_start_us;
    }
    mbedtls_platform_zeroize(frames, sizeof(frames));
    const bool released = iohc_esp_radio_close() == ESP_OK;
    result.outcome = iohc_restore_diagnostic_rx(service, released) ?
        IOHC_ONEWAY_COMPLETE : IOHC_ONEWAY_RESTORE_FAILED;
    return result;
}
