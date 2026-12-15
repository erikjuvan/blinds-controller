#include "iohc_radio_esp.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/rmt_rx.h"
#include "driver/rmt_tx.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

enum { RX_CHUNK_WORDS = 240, RX_SPLIT_WORDS = 48, RX_CHUNK_QUEUE = 6 };

typedef struct {
    rmt_symbol_word_t words[RX_CHUNK_WORDS];
    size_t count;
    uint32_t sequence;
    uint64_t callback_us;
    bool final;
} rx_chunk_t;

typedef struct {
    rmt_channel_handle_t tx, rx;
    rmt_encoder_handle_t encoder;
    QueueHandle_t chunks;
    StaticQueue_t chunks_queue;
    uint8_t chunks_storage[RX_CHUNK_QUEUE * sizeof(rx_chunk_t)];
    rmt_symbol_word_t input[RX_CHUNK_WORDS];
    size_t input_words;
    rx_chunk_t incoming, current, discard;
    uint32_t produced, expected, burst;
    uint64_t armed_us;
    iohc_rx_trace_t *trace;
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
    const bool sent = rmt_tx_wait_all_done(p->tx, (int)remaining_ms(deadline)) == ESP_OK;
    if (p->trace && sent) p->trace->tx_end_us = now_us(context);
    return sent;
}

static bool IRAM_ATTR received(rmt_channel_handle_t channel, const rmt_rx_done_event_data_t *event,
                                void *context)
{
    (void)channel;
    rmt_port_t *p = context;
    rx_chunk_t *chunk = &p->incoming;
    chunk->sequence = ++p->produced;
    chunk->final = event->flags.is_last;
    chunk->count = event->num_symbols;
    if (chunk->count > RX_CHUNK_WORDS) {
        // The driver should never report more than its destination buffer.
        chunk->count = 0;
        ++chunk->sequence;
        ++p->produced;
    }
    if (p->trace) chunk->callback_us = esp_timer_get_time();
    if (chunk->count) {
        memcpy(chunk->words, event->received_symbols, chunk->count * sizeof(chunk->words[0]));
    }
    BaseType_t woken = pdFALSE;
    if (xQueueSendFromISR(p->chunks, chunk, &woken) != pdTRUE) {
        // Keep the newest chunk, including a terminal event, and detect the gap by sequence.
        (void)xQueueReceiveFromISR(p->chunks, &p->discard, &woken);
        (void)xQueueSendFromISR(p->chunks, chunk, &woken);
    }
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
    xQueueReset(p->chunks);
    p->produced = 0;
    p->expected = 1;
    ++p->burst;
    const rmt_receive_config_t config = {
        .signal_range_min_ns = 2000, .signal_range_max_ns = 350000,
        .flags.en_partial_rx = true,
    };
    const esp_err_t started = rmt_receive(p->rx, p->input,
                                         p->input_words * sizeof(p->input[0]), &config);
    if (p->trace && started == ESP_OK) {
        p->armed_us = esp_timer_get_time();
        if (!p->trace->first_arm_us) p->trace->first_arm_us = p->armed_us;
    }
    return started == ESP_OK;
}

void iohc_esp_rx_trace(iohc_rx_trace_t *trace)
{
    if (trace) memset(trace, 0, sizeof(*trace));
    port.trace = trace;
}

static void record_chunk(rmt_port_t *p, bool discontinuity)
{
    iohc_rx_trace_t *trace = p->trace;
    if (!trace) return;
    const rx_chunk_t *chunk = &p->current;
    const unsigned slot = trace->completed++;
    trace->empty += chunk->count == 0;
    trace->partial += !chunk->final;
    trace->gaps += discontinuity;
    if (slot >= IOHC_TRACE_ARMS) return;

    size_t count = chunk->count;
    const size_t remaining = IOHC_TRACE_WORDS - trace->used;
    if (count > remaining) count = remaining;
    trace->arms[slot] = (iohc_rx_trace_arm_t){
        .armed_us = p->armed_us, .ready_us = chunk->callback_us,
        .reported = chunk->count, .saved = count, .offset = trace->used,
        .burst = p->burst, .final = chunk->final, .gap = discontinuity,
    };
    if (count) memcpy(trace->words + trace->used, chunk->words, count * sizeof(trace->words[0]));
    trace->used += count;
}

static iohc_capture_result_t capture(void *context, uint64_t deadline, const void **words,
                                     size_t *count, bool *discontinuity)
{
    rmt_port_t *p = context;
    uint32_t ms;
    while ((ms = remaining_ms(deadline)) != 0) {
        const TickType_t wait = pdMS_TO_TICKS(ms > 60000 ? 60000 : ms);
        if (xQueueReceive(p->chunks, &p->current, wait ? wait : 1) != pdTRUE) continue;
        *discontinuity = p->current.sequence != p->expected;
        p->expected = p->current.sequence + 1;
        record_chunk(p, *discontinuity);
        *words = p->current.words;
        *count = p->current.count;
        return p->current.final ? IOHC_CAPTURE_READY : IOHC_CAPTURE_MORE;
    }
    return IOHC_CAPTURE_TIMEOUT;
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
    xQueueReset(p->chunks);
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

static esp_err_t open_port(cc1101_t *chip, const cc1101_tuning_t *tuning, uint8_t pa_setting,
                           int tx_pin, int rx_pin, bool enable_tx, size_t input_words,
                           iohc_cc1101_t **radio)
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
    port.input_words = input_words;
    port.chunks = xQueueCreateStatic(RX_CHUNK_QUEUE, sizeof(rx_chunk_t), port.chunks_storage,
                                     &port.chunks_queue);
    adapter.io = (iohc_radio_io_t){&port, now_us, enable_tx ? waveform : NULL,
                                  arm_rx, capture, cancel_rx, enable_tx ? release_tx : NULL};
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
        (enable_tx && ((error = rmt_new_tx_channel(&tx, &port.tx)) != ESP_OK ||
                       (error = rmt_new_copy_encoder(&copy, &port.encoder)) != ESP_OK ||
                       (error = rmt_enable(port.tx)) != ESP_OK))) {
        (void)iohc_esp_radio_close();
        return error;
    }
    port.tx_enabled = enable_tx;
    *radio = &adapter;
    return ESP_OK;
}

esp_err_t iohc_esp_radio_open(cc1101_t *chip, const cc1101_tuning_t *tuning, uint8_t pa_setting,
                              int tx_pin, int rx_pin, iohc_cc1101_t **radio)
{
    return open_port(chip, tuning, pa_setting, tx_pin, rx_pin, true, RX_CHUNK_WORDS, radio);
}

esp_err_t iohc_esp_radio_open_passive(cc1101_t *chip, const cc1101_tuning_t *tuning,
                                      int gdo0_pin, int rx_pin, bool split, iohc_cc1101_t **radio)
{
    return open_port(chip, tuning, 0, gdo0_pin, rx_pin, false,
                     split ? RX_SPLIT_WORDS : RX_CHUNK_WORDS, radio);
}
