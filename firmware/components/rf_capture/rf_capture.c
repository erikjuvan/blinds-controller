#include "rf_capture.h"
#include <string.h>
#include "driver/rmt_rx.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

enum { QUEUE_BLOCKS = 12 };
static rmt_channel_handle_t channel;
static StaticQueue_t queue_state;
static rf_block_t queue_storage[QUEUE_BLOCKS];
static QueueHandle_t queue;
static rmt_symbol_word_t receive_buffer[RF_BLOCK_SYMBOLS];
static rf_block_t staging;
static portMUX_TYPE state_lock = portMUX_INITIALIZER_UNLOCKED;
static bool arm_done;
static bool enabled;
static bool active;
static uint32_t burst;
static rf_statistics_t statistics;
static TaskHandle_t owner;

static bool receive_done(rmt_channel_handle_t rx, const rmt_rx_done_event_data_t *event,
                         void *context)
{
    (void)rx;
    (void)context;
    staging.callback_us = esp_timer_get_time();
    staging.count = event->num_symbols;
    staging.final = event->flags.is_last;
    staging.burst = burst;
    BaseType_t woken = pdFALSE;

    portENTER_CRITICAL_ISR(&state_lock);
    staging.sequence = ++statistics.blocks;
    staging.dropped = statistics.dropped;
    portEXIT_CRITICAL_ISR(&state_lock);

    if (staging.count <= RF_BLOCK_SYMBOLS) {
        memcpy(staging.symbols, event->received_symbols,
               staging.count * sizeof(staging.symbols[0]));
    }
    if (staging.count > RF_BLOCK_SYMBOLS ||
        xQueueSendFromISR(queue, &staging, &woken) != pdTRUE) {
        portENTER_CRITICAL_ISR(&state_lock);
        ++statistics.dropped;
        portEXIT_CRITICAL_ISR(&state_lock);
    }

    if (staging.final) {
        portENTER_CRITICAL_ISR(&state_lock);
        arm_done = true;
        portEXIT_CRITICAL_ISR(&state_lock);
        vTaskNotifyGiveFromISR(owner, &woken);
    }
    return woken == pdTRUE;
}

esp_err_t rf_capture_init(int pin)
{
    if (channel) {
        return ESP_ERR_INVALID_STATE;
    }
    owner = xTaskGetCurrentTaskHandle();
    if (!queue) {
        queue = xQueueCreateStatic(QUEUE_BLOCKS, sizeof(rf_block_t),
                                   (uint8_t *)queue_storage, &queue_state);
    }
    const rmt_rx_channel_config_t config = {
        .gpio_num = pin,
        .clk_src = RMT_CLK_SRC_XTAL,
        .resolution_hz = RF_TICKS_HZ,
        .mem_block_symbols = 48,
        .intr_priority = 1,
    };
    esp_err_t result = rmt_new_rx_channel(&config, &channel);
    if (result != ESP_OK) {
        return result;
    }
    const rmt_rx_event_callbacks_t callbacks = {.on_recv_done = receive_done};
    result = rmt_rx_register_event_callbacks(channel, &callbacks, NULL);
    if (result != ESP_OK) {
        rmt_del_channel(channel);
        channel = NULL;
    }
    return result;
}

esp_err_t rf_capture_deinit(void)
{
    if (enabled || active || rf_capture_pending()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!channel) {
        return ESP_OK;
    }
    const esp_err_t result = rmt_del_channel(channel);
    if (result == ESP_OK) {
        channel = NULL;
    }
    return result;
}

static esp_err_t arm(void)
{
    const rmt_receive_config_t config = {
        .signal_range_min_ns = 2000,
        .signal_range_max_ns = 350000,
        .flags.en_partial_rx = true,
    };
    ++burst;
    esp_err_t result = rmt_receive(channel, receive_buffer, sizeof(receive_buffer), &config);
    if (result == ESP_OK) {
        ++statistics.bursts;
    }
    return result;
}

esp_err_t rf_capture_start(void)
{
    if (!channel || enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t result = rmt_enable(channel);
    if (result != ESP_OK) {
        return result;
    }
    enabled = true;
    result = arm();
    if (result != ESP_OK) {
        (void)rf_capture_stop();
    } else {
        active = true;
    }
    return result;
}

esp_err_t rf_capture_stop(void)
{
    if (!enabled) {
        return ESP_OK;
    }
    esp_err_t result = rmt_disable(channel);
    if (result != ESP_OK) {
        return result;
    }
    enabled = false;
    if (active && !arm_done) {
        ++statistics.stopped_arms;
    }
    active = false;
    arm_done = false;
    return ESP_OK;
}

void rf_capture_service(void)
{
    portENTER_CRITICAL(&state_lock);
    bool done = arm_done;
    arm_done = false;
    portEXIT_CRITICAL(&state_lock);
    if (active && done && arm() != ESP_OK) {
        ++statistics.rearm_errors;
        active = false;
        (void)rf_capture_stop();
    }
}

bool rf_capture_pop(rf_block_t *block)
{
    return queue && xQueueReceive(queue, block, 0) == pdTRUE;
}

bool rf_capture_pending(void)
{
    return queue && uxQueueMessagesWaiting(queue) != 0;
}

bool rf_capture_active(void)
{
    return active;
}

rf_statistics_t rf_capture_statistics(void)
{
    portENTER_CRITICAL(&state_lock);
    rf_statistics_t snapshot = statistics;
    portEXIT_CRITICAL(&state_lock);
    return snapshot;
}
