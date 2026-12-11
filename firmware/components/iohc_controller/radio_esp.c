#include "iohc_radio_esp.h"

#include "driver/gpio.h"
#include "driver/rmt_rx.h"
#include "driver/rmt_tx.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

typedef struct {
    rmt_channel_handle_t tx, rx;
    rmt_encoder_handle_t encoder;
    SemaphoreHandle_t done;
    StaticSemaphore_t done_storage;
    rmt_symbol_word_t input[IOHC_RADIO_MAX_WORDS + 1];
    size_t received;
    gpio_num_t tx_pin;
    bool tx_enabled, rx_enabled;
} rmt_port_t;

static rmt_port_t port;
static iohc_cc1101_t adapter;

static uint64_t now_us(void *context)
{
    (void)context;
    return (uint64_t)esp_timer_get_time();
}

static uint32_t remaining_ms(uint64_t deadline)
{
    const uint64_t now = now_us(NULL);
    if (now >= deadline) {
        return 0;
    }
    const uint64_t remaining = deadline - now;
    return remaining >= INT32_MAX * UINT64_C(1000) ? INT32_MAX :
           (uint32_t)((remaining + 999) / 1000);
}

static bool waveform(void *context, const uint32_t *words, size_t count, uint64_t deadline)
{
    rmt_port_t *p = context;
    const rmt_transmit_config_t config = {.flags.eot_level = 1, .flags.queue_nonblocking = true};
    if (!p->tx_enabled || !remaining_ms(deadline) ||
        rmt_transmit(p->tx, p->encoder, words, count * sizeof(*words), &config) != ESP_OK) {
        return false;
    }
    return rmt_tx_wait_all_done(p->tx, (int)remaining_ms(deadline)) == ESP_OK;
}

static bool IRAM_ATTR received(rmt_channel_handle_t channel, const rmt_rx_done_event_data_t *event,
                                void *context)
{
    (void)channel;
    rmt_port_t *p = context;
    p->received = event->num_symbols;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(p->done, &woken);
    return woken == pdTRUE;
}

static bool arm_rx(void *context)
{
    rmt_port_t *p = context;
    if (!p->rx_enabled) {
        if (rmt_enable(p->rx) != ESP_OK) {
            return false;
        }
        p->rx_enabled = true;
    }
    (void)xSemaphoreTake(p->done, 0);
    const rmt_receive_config_t config = {
        .signal_range_min_ns = 2000, .signal_range_max_ns = 350000,
    };
    return rmt_receive(p->rx, p->input, sizeof(p->input), &config) == ESP_OK;
}

static iohc_capture_result_t capture(void *context, uint64_t deadline, const void **words,
                                     size_t *count)
{
    rmt_port_t *p = context;
    const uint32_t ms = remaining_ms(deadline);
    TickType_t wait = pdMS_TO_TICKS(ms > 60000 ? 60000 : ms);
    while (ms && xSemaphoreTake(p->done, wait ? wait : 1) != pdTRUE) {
        const uint32_t left = remaining_ms(deadline);
        if (!left) {
            return IOHC_CAPTURE_TIMEOUT;
        }
        wait = pdMS_TO_TICKS(left > 60000 ? 60000 : left);
    }
    if (!ms) {
        return IOHC_CAPTURE_TIMEOUT;
    }
    *words = p->input;
    *count = p->received > IOHC_RADIO_MAX_WORDS ? 0 : p->received;
    return IOHC_CAPTURE_READY;
}

static bool cancel_rx(void *context)
{
    rmt_port_t *p = context;
    if (p->rx_enabled) {
        if (rmt_disable(p->rx) != ESP_OK) {
            return false;
        }
        p->rx_enabled = false;
    }
    (void)xSemaphoreTake(p->done, 0);
    return true;
}

static void release_tx(void *context)
{
    rmt_port_t *p = context;
    if (p->tx_enabled && rmt_disable(p->tx) == ESP_OK) {
        p->tx_enabled = false;
    }
    (void)gpio_set_direction(p->tx_pin, GPIO_MODE_INPUT);
}

esp_err_t iohc_esp_radio_close(void)
{
    adapter.ready = false;
    esp_err_t error = ESP_OK;
    if (port.rx) {
        if (!cancel_rx(&port)) {
            error = ESP_FAIL;
        } else {
            error = rmt_del_channel(port.rx);
            if (error == ESP_OK) {
                port.rx = NULL;
            }
        }
    }
    if (port.tx) {
        release_tx(&port);
        if (rmt_del_channel(port.tx) == ESP_OK) {
            port.tx = NULL;
        } else {
            error = ESP_FAIL;
        }
    }
    if (port.encoder && !port.tx) {
        if (rmt_del_encoder(port.encoder) == ESP_OK) {
            port.encoder = NULL;
        } else {
            error = ESP_FAIL;
        }
    }
    return error;
}

esp_err_t iohc_esp_radio_open(cc1101_t *chip, const cc1101_tuning_t *tuning, uint8_t pa_setting,
                              int tx_pin, int rx_pin, iohc_cc1101_t **radio)
{
    if (port.tx || port.rx || port.encoder || adapter.ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!GPIO_IS_VALID_OUTPUT_GPIO(tx_pin) || !GPIO_IS_VALID_GPIO(rx_pin) || tx_pin == rx_pin) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t error = gpio_set_direction((gpio_num_t)tx_pin, GPIO_MODE_INPUT);
    if (error != ESP_OK) {
        return error;
    }
    if (!iohc_cc1101_open(&adapter, chip, tuning, pa_setting)) {
        return ESP_FAIL;
    }

    port.tx_pin = (gpio_num_t)tx_pin;
    port.done = xSemaphoreCreateBinaryStatic(&port.done_storage);
    adapter.io = (iohc_radio_io_t){&port, now_us, waveform, arm_rx, capture, cancel_rx, release_tx};
    const rmt_tx_channel_config_t tx = {
        .gpio_num = port.tx_pin, .clk_src = RMT_CLK_SRC_XTAL, .resolution_hz = IOHC_RADIO_TICK_HZ,
        .mem_block_symbols = 96, .trans_queue_depth = 1, .intr_priority = 1, .flags.init_level = 1,
    };
    const rmt_rx_channel_config_t rx = {
        .gpio_num = (gpio_num_t)rx_pin, .clk_src = RMT_CLK_SRC_XTAL, .resolution_hz = IOHC_RADIO_TICK_HZ,
        .mem_block_symbols = 48, .intr_priority = 1,
    };
    const rmt_rx_event_callbacks_t callbacks = {.on_recv_done = received};
    const rmt_copy_encoder_config_t copy = {0};
    if ((error = rmt_new_rx_channel(&rx, &port.rx)) != ESP_OK ||
        (error = rmt_rx_register_event_callbacks(port.rx, &callbacks, &port)) != ESP_OK ||
        (error = rmt_new_tx_channel(&tx, &port.tx)) != ESP_OK ||
        (error = rmt_new_copy_encoder(&copy, &port.encoder)) != ESP_OK ||
        (error = rmt_enable(port.tx)) != ESP_OK) {
        (void)iohc_esp_radio_close();
        return error;
    }
    port.tx_enabled = true;
    *radio = &adapter;
    return ESP_OK;
}
