#include "rf_capture.h"
#include <string.h>
#include "driver/rmt_rx.h"
#include "driver/gpio.h"
#include "sdkconfig.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#if CONFIG_IDF_TARGET_ESP32
#include "driver/pulse_cnt.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#include "soc/gpio_pins.h"
#include "devkit_gate.h"
// All eight contiguous banks require RX channel 0 on the original ESP32.
enum { QUEUE_BLOCKS = 64, RX_SYMBOLS = 8 * 64 };
static int data_pin;
static bool armed;
static rf_gate_t gate;
typedef struct {
    pcnt_unit_handle_t unit;
    pcnt_channel_handle_t input;
    uint32_t baseline;
} edge_counter_t;
static edge_counter_t data, carrier;

static void release_counter(edge_counter_t *counter)
{
    if (counter->unit) {
        pcnt_unit_disable(counter->unit);
        if (counter->input) pcnt_del_channel(counter->input);
        pcnt_del_unit(counter->unit);
        *counter = (edge_counter_t){0};
    }
}

static esp_err_t init_counter(edge_counter_t *counter, int pin)
{
    const pcnt_unit_config_t unit = {
        .low_limit = -30000, .high_limit = 30000, .flags.accum_count = 1,
    };
    const pcnt_chan_config_t input = {.edge_gpio_num = pin, .level_gpio_num = -1};
    esp_err_t err = pcnt_new_unit(&unit, &counter->unit);
    if (err == ESP_OK) err = pcnt_new_channel(counter->unit, &input, &counter->input);
    if (err == ESP_OK) err = pcnt_channel_set_edge_action(counter->input,
        PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    if (err == ESP_OK) err = pcnt_unit_add_watch_point(counter->unit, unit.high_limit);
    if (err == ESP_OK) err = pcnt_unit_enable(counter->unit);
    return err;
}

static uint32_t edges(const edge_counter_t *counter)
{
    int count = 0;
    if (counter->unit) pcnt_unit_get_count(counter->unit, &count);
    return (uint32_t)count;
}

static void route_data(bool connect)
{
    // Disconnect only RMT, leaving the pin and its edge counter live.
    esp_rom_gpio_connect_in_signal(connect ? data_pin : GPIO_MATRIX_CONST_ZERO_INPUT,
                                   RMT_SIG_IN0_IDX, false);
}
#elif CONFIG_IDF_TARGET_ESP32C3
enum { QUEUE_BLOCKS = 12, RX_SYMBOLS = RF_BLOCK_SYMBOLS };
#endif
static rmt_channel_handle_t channel;
static StaticQueue_t queue_state;
static rf_block_t queue_storage[QUEUE_BLOCKS];
static QueueHandle_t queue;
static rmt_symbol_word_t receive_buffer[RX_SYMBOLS];
static size_t receive_bytes;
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
#if CONFIG_IDF_TARGET_ESP32
    staging.arm_us = gate.start_us;
    staging.data_edges = edges(&data) - data.baseline;
    staging.carrier_edges = edges(&carrier) - carrier.baseline;
    const rf_end_t reason = event->num_symbols >= RX_SYMBOLS ? RF_CAPACITY : gate.end;
    static const char *const reasons[] = {"idle", "carrier_low", "window", "capacity"};
    staging.end_reason = reasons[reason];
#endif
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
        switch (reason) {
        case RF_CAPACITY: ++statistics.full_buffers; break;
        case RF_WINDOW: ++statistics.window_ends; break;
        case RF_CARRIER_LOST: ++statistics.carrier_ends; break;
        case RF_IDLE: ++statistics.idle_ends; break;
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
#if CONFIG_IDF_TARGET_ESP32
    if (result == ESP_OK) result = init_counter(&data, pin);
    if (result == ESP_OK) result = init_counter(&carrier, CONFIG_IOHC_GPIO_CARRIER);
    if (result != ESP_OK) {
        release_counter(&carrier);
        release_counter(&data);
    }
#endif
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
#if CONFIG_IDF_TARGET_ESP32
        release_counter(&carrier);
        release_counter(&data);
#endif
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
    esp_err_t result = rmt_receive(channel, receive_buffer, receive_bytes, &config);
    if (result == ESP_OK) {
        ++statistics.bursts;
    }
    return result;
}

static esp_err_t start_capture(size_t bytes)
{
    if (!channel || enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t result = rmt_enable(channel);
    if (result != ESP_OK) {
        return result;
    }
    receive_bytes = bytes;
    enabled = true;
#if CONFIG_IDF_TARGET_ESP32
    result = pcnt_unit_clear_count(data.unit);
    if (result == ESP_OK) result = pcnt_unit_clear_count(carrier.unit);
    if (result == ESP_OK) result = pcnt_unit_start(data.unit);
    if (result == ESP_OK) result = pcnt_unit_start(carrier.unit);
    if (result != ESP_OK) {
        (void)rf_capture_stop();
        return result;
    }
    active = true;
    armed = false;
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

esp_err_t rf_capture_start(void)
{
    return start_capture(sizeof(receive_buffer));
}

#if CONFIG_IDF_TARGET_ESP32C3
esp_err_t rf_capture_start_scan(void)
{
    // IDF delivers the first 48 words on the next 24-word half-bank interrupt.
    return start_capture(48 * sizeof(receive_buffer[0]));
}
#endif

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
    pcnt_unit_stop(data.unit);
    pcnt_unit_stop(carrier.unit);
    route_data(true);
    bool interrupted = armed && !arm_done;
    armed = false;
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
    bool high = gpio_get_level(CONFIG_IOHC_GPIO_CARRIER);
    if (armed) {
        portENTER_CRITICAL(&state_lock);
        if (!arm_done && gate.end == RF_IDLE && rf_gate_poll(&gate, esp_timer_get_time(), high) != RF_IDLE) {
            route_data(false);
        }
        portEXIT_CRITICAL(&state_lock);
        return;
    }
    if (!high) return;
    route_data(true);
    data.baseline = edges(&data);
    carrier.baseline = edges(&carrier);
    gate = (rf_gate_t){.start_us = esp_timer_get_time()};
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
#if CONFIG_IDF_TARGET_ESP32
    snapshot.data_edges = edges(&data);
    snapshot.carrier_edges = edges(&carrier);
#endif
    return snapshot;
}
