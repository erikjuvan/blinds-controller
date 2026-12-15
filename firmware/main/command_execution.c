#include "command_execution.h"

#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "iohc_controller_store.h"
#include "mbedtls/platform_util.h"
#include "rf_capture.h"

#if defined(IOHC_ENABLE_WIFI) && defined(CONFIG_FREERTOS_USE_TICKLESS_IDLE)
#include "freertos/task.h"
static TaskHandle_t command_task;
#endif

enum { COMMAND_QUEUE_CAPACITY = 4 };

typedef struct {
    iohc_command_t command;
    iohc_command_complete_t complete;
    void *context;
    int64_t submitted_us;
} queued_command_t;

static iohc_command_timing_t last_command;
static QueueHandle_t command_queue;
static StaticQueue_t queue_state;
static uint8_t queue_storage[COMMAND_QUEUE_CAPACITY * sizeof(queued_command_t)];

iohc_command_status_t iohc_command_read_status(unsigned channel, uint8_t key[IOHC_KEY_SIZE])
{
    iohc_oneway_identity_t identity = {0};
    iohc_command_status_t status = {.error = iohc_load_oneway(channel, &identity)};
    if (status.error == ESP_OK) {
        status.has_identity = true;
        memcpy(status.source, identity.own, sizeof(status.source));
        status.last_reserved_sequence = identity.sequence;
        if (key) memcpy(key, identity.key, IOHC_KEY_SIZE);
    } else if (status.error == ESP_ERR_NOT_FOUND) {
        status.error = ESP_OK;
    }
    mbedtls_platform_zeroize(&identity, sizeof(identity));
    return status;
}

static iohc_command_channels_t read_channels(const iohc_oneway_service_t *service)
{
    iohc_command_channels_t result = {0};
    if (!*service->radio_ready) {
        result.error = ESP_ERR_INVALID_STATE;
        return result;
    }
    for (unsigned i = 0; i < IOHC_COMMAND_CHANNEL_COUNT; ++i) {
        result.channels[i] = iohc_command_read_status(IOHC_ONEWAY_FIRST_CHANNEL + i, NULL);
        result.error = result.channels[i].error;
        if (result.error != ESP_OK) break;
    }
    return result;
}

static iohc_command_diagnostics_t read_diagnostics(const iohc_oneway_service_t *service)
{
    iohc_command_diagnostics_t status = {
        .standby = service->radio->standby,
        .capture_ready = *service->capture_ready,
        .capture_active = rf_capture_active(),
        .capture_draining = *service->capture_stopping,
        .capture_dropped = rf_capture_statistics().dropped,
        .last_command = last_command,
    };
    status.radio_available = *service->radio_ready &&
        (status.standby != CC1101_STANDBY_NONE || cc1101_state(service->radio, &status.marcstate));
    if (status.radio_available) {
        status.frequency_hz = service->tuning->actual.frequency_hz;
        if (status.marcstate == 13) {
            status.rssi_available = cc1101_rssi(service->radio, &status.rssi_half_dbm);
        }
    }
    return status;
}

static iohc_command_result_t execute(const iohc_oneway_service_t *service,
                                     const iohc_command_t *command, int64_t queue_wait_us)
{
    switch (command->type) {
    case IOHC_COMMAND_STATUS:
        if (!*service->radio_ready) {
            return (iohc_command_result_t){.status.error = ESP_ERR_INVALID_STATE};
        }
        return (iohc_command_result_t){.status = iohc_command_read_status(command->status_channel, NULL)};
    case IOHC_COMMAND_CHANNELS:
        return (iohc_command_result_t){.channels = read_channels(service)};
    case IOHC_COMMAND_DIAGNOSTICS:
        return (iohc_command_result_t){.diagnostics = read_diagnostics(service)};
    case IOHC_COMMAND_ONEWAY: {
        const iohc_oneway_result_t result = iohc_oneway_execute(service, &command->oneway);
        last_command = (iohc_command_timing_t){
            .channel = command->oneway.channel, .action = command->oneway.action,
            .queue_wait_us = queue_wait_us, .radio_wake_us = result.radio_wake_us,
            .rf_send_us = result.rf_send_us,
        };
        return (iohc_command_result_t){.oneway = result};
    }
    }
    return (iohc_command_result_t){.status.error = ESP_ERR_INVALID_ARG};
}

iohc_command_result_t iohc_command_execute(const iohc_oneway_service_t *service,
                                           const iohc_command_t *command)
{
    return execute(service, command, 0);
}

iohc_command_timing_t iohc_command_last_timing(void)
{
    return last_command;
}

void iohc_command_queue_init(void)
{
#if defined(IOHC_ENABLE_WIFI) && defined(CONFIG_FREERTOS_USE_TICKLESS_IDLE)
    command_task = xTaskGetCurrentTaskHandle();
#endif
    command_queue = xQueueCreateStatic(COMMAND_QUEUE_CAPACITY, sizeof(queued_command_t),
                                      queue_storage, &queue_state);
}

bool iohc_command_submit(const iohc_command_t *command, iohc_command_complete_t complete,
                         void *context)
{
    if (!command_queue || !command || !complete) return false;
    const queued_command_t queued = {
        .command = *command, .complete = complete, .context = context,
        .submitted_us = esp_timer_get_time(),
    };
    if (xQueueSend(command_queue, &queued, 0) != pdPASS) return false;
#if defined(IOHC_ENABLE_WIFI) && defined(CONFIG_FREERTOS_USE_TICKLESS_IDLE)
    xTaskNotifyGive(command_task);
#endif
    return true;
}

bool iohc_command_service_next(const iohc_oneway_service_t *service)
{
    queued_command_t queued;
    if (xQueueReceive(command_queue, &queued, 0) != pdPASS) return false;
    const int64_t queue_wait_us = esp_timer_get_time() - queued.submitted_us;
    const iohc_command_result_t result = execute(service, &queued.command, queue_wait_us);
    queued.complete(queued.context, &result);
    return true;
}
