#include "rf_capture.h"
#include <string.h>
#include "driver/rmt_rx.h"
#include "driver/gpio.h"
#include "sdkconfig.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

enum { QUEUE_BLOCKS = 12 };
static rmt_channel_handle_t channel;
static StaticQueue_t queue_state;
static rf_block_t queue_storage[QUEUE_BLOCKS];
static QueueHandle_t queue;
#if CONFIG_IDF_TARGET_ESP32
// The original ESP32 cannot stream partial RMT RX blocks. Reserve seven
// banks for a burst and leave one bank free to avoid the end-of-RAM boundary.
enum { RX_SYMBOLS = 7 * 64 };
static int data_pin;
static bool armed, gated_off;
#elif CONFIG_IDF_TARGET_ESP32C3
enum { RX_SYMBOLS = RF_BLOCK_SYMBOLS };
#endif
static rmt_symbol_word_t receive_buffer[RX_SYMBOLS];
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
    staging.burst = burst;
    BaseType_t woken = pdFALSE;
    size_t offset = 0;
    do {
        size_t remaining = event->num_symbols - offset;
        staging.count = remaining > RF_BLOCK_SYMBOLS ? RF_BLOCK_SYMBOLS : remaining;
        staging.final = event->flags.is_last && staging.count == remaining;
        portENTER_CRITICAL_ISR(&state_lock);
        staging.sequence = ++statistics.blocks;
        staging.dropped = statistics.dropped;
        portEXIT_CRITICAL_ISR(&state_lock);
        if (staging.count) {
            memcpy(staging.symbols, event->received_symbols + offset,
                   staging.count * sizeof(staging.symbols[0]));
        }
        if (xQueueSendFromISR(queue, &staging, &woken) != pdTRUE) {
            portENTER_CRITICAL_ISR(&state_lock);
            ++statistics.dropped;
            portEXIT_CRITICAL_ISR(&state_lock);
        }
        offset += staging.count;
    } while (offset < event->num_symbols);

    if (staging.final) {
        portENTER_CRITICAL_ISR(&state_lock);
#if CONFIG_IDF_TARGET_ESP32
        if (event->num_symbols >= RX_SYMBOLS) {
            ++statistics.full_buffers;
        }
#endif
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
#if CONFIG_IDF_TARGET_ESP32
    data_pin = pin;
#endif
    if (!queue) {
        queue = xQueueCreateStatic(QUEUE_BLOCKS, sizeof(rf_block_t),
                                   (uint8_t *)queue_storage, &queue_state);
    }
    const rmt_rx_channel_config_t config = {
        .gpio_num = pin,
        .resolution_hz = RF_TICKS_HZ,
#if CONFIG_IDF_TARGET_ESP32
        .clk_src = RMT_CLK_SRC_APB,
        .mem_block_symbols = RX_SYMBOLS,
#elif CONFIG_IDF_TARGET_ESP32C3
        .clk_src = RMT_CLK_SRC_XTAL,
        .mem_block_symbols = 48,
#endif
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
#if CONFIG_IDF_TARGET_ESP32C3
        .flags.en_partial_rx = true,
#endif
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
#if CONFIG_IDF_TARGET_ESP32
    active = true;
    armed = gated_off = false;
    return ESP_OK;
#elif CONFIG_IDF_TARGET_ESP32C3
    result = arm();
    if (result != ESP_OK) {
        (void)rf_capture_stop();
    } else {
        active = true;
    }
    return result;
#endif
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
#if CONFIG_IDF_TARGET_ESP32
    if (gated_off) {
        gpio_set_direction(data_pin, GPIO_MODE_INPUT);
    }
    bool interrupted = armed && !arm_done;
    armed = gated_off = false;
#elif CONFIG_IDF_TARGET_ESP32C3
    bool interrupted = active && !arm_done;
#endif
    if (interrupted) {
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
#if CONFIG_IDF_TARGET_ESP32
    if (!active) {
        return;
    }
    if (done) {
        armed = false;
    }
    bool carrier = gpio_get_level(CONFIG_IOHC_GPIO_CARRIER);
    if (armed && !carrier && !gated_off) {
        // Stop feeding demodulator noise after carrier loss. Disabling the
        // input leaves the pin high impedance and lets RMT reach idle.
        gpio_set_direction(data_pin, GPIO_MODE_DISABLE);
        gated_off = true;
    }
    if (armed || !carrier) {
        return;
    }
    if (gated_off) {
        gpio_set_direction(data_pin, GPIO_MODE_INPUT);
        gated_off = false;
    }
    armed = true;
    if (arm() != ESP_OK) {
#elif CONFIG_IDF_TARGET_ESP32C3
    if (active && done && arm() != ESP_OK) {
#endif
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
