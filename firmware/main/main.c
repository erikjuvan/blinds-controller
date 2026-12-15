#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cc1101.h"
#include "driver/gpio.h"
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "git_provenance.h"
#include "hex_format.h"
#include "host_transport.h"
#include "radio_port.h"
#include "rf_capture.h"
#include "sdkconfig.h"

#if defined(IOHC_ENABLE_WIFI) && defined(CONFIG_PM_ENABLE)
#include "esp_pm.h"
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
#include "driver/usb_serial_jtag.h"
#define IOHC_AUTO_LIGHT_SLEEP 1
#endif
#endif

#if CONFIG_IDF_TARGET_ESP32
#define IOHC_PROFILE "devkit-usb-rx"
#define IOHC_STARTUP_HZ (868950000 + CONFIG_IOHC_DEVKIT_RX_OFFSET_HZ)
#elif CONFIG_IDF_TARGET_ESP32C3
#define IOHC_STARTUP_HZ 868950000
#if defined(IOHC_ENABLE_WIFI)
#ifndef IOHC_PROFILE
#define IOHC_PROFILE "c3-supermini-usb-wifi-rx-tx"
#endif
#elif defined(IOHC_ENABLE_BENCH)
#define IOHC_PROFILE "c3-supermini-usb-rx-tx"
#else
#define IOHC_PROFILE "c3-supermini-usb-rx"
#endif
#endif

#ifdef IOHC_ENABLE_BENCH
#include "bench_command.h"
#include "command_execution.h"
#include "system_diagnostics.h"
#include "iohc_controller_store.h"
#include "mbedtls/platform_util.h"
#include "esp_mac.h"
#include "esp_rom_sys.h"
#include "iohc_radio_esp.h"
#include "oneway_service.h"
#endif

#ifdef IOHC_ENABLE_WIFI
#include "http_status.h"
#include "wifi_station.h"
static esp_err_t wifi_start_result;
static esp_err_t http_start_result = ESP_ERR_NOT_FOUND;
#endif

static cc1101_t radio;
static const cc1101_settings_t default_settings = {IOHC_STARTUP_HZ, 38400, 19200, 270833, CC1101_2FSK};
static cc1101_settings_t requested;
static cc1101_tuning_t tuned;
static uint32_t config_id;
static bool pins_ok, radio_ok, capture_ok, stop_pending;
static char request_id[9];

#ifdef IOHC_ENABLE_BENCH
static const iohc_oneway_service_t oneway_service = {
    .radio = &radio,
    .requested = &requested,
    .tuning = &tuned,
    .config_id = &config_id,
    .radio_ready = &radio_ok,
    .capture_ready = &capture_ok,
    .capture_stopping = &stop_pending,
    .data_pin = CONFIG_IOHC_GPIO_DATA,
    .carrier_pin = CONFIG_IOHC_GPIO_CARRIER,
};
#endif

static const char *modulation_name(cc1101_modulation_t modulation)
{
    if (modulation == CC1101_2FSK) return "2fsk";
    if (modulation == CC1101_GFSK) return "gfsk";
    return "ook";
}

static void reply(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void reply(const char *format, ...)
{
    char *message = host_transport_message();
    va_list args;
    va_start(args, format);
    int length = vsnprintf(message, HOST_MESSAGE_CAPACITY, format, args);
    va_end(args);
    if (request_id[0] && length >= 2 && length < HOST_MESSAGE_CAPACITY &&
        strncmp(message, "{\"type\":\"response\"", 18) == 0) {
        int extra = snprintf(message + length - 2, HOST_MESSAGE_CAPACITY - (length - 2),
                             ",\"request_id\":\"%s\"}\n", request_id);
        length += extra - 2;
    }
    if (length > 0 && length < HOST_MESSAGE_CAPACITY) {
        host_transport_submit((size_t)length);
    }
}

static void error_reply(const char *message)
{
    reply("{\"type\":\"response\",\"ok\":false,\"error\":\"%s\"}\n", message);
}

static void ok_reply(void)
{
    reply("{\"type\":\"response\",\"ok\":true}\n");
}

static bool wake_diagnostic_radio(void)
{
    if (cc1101_wake_rx(&radio)) return true;
    radio_ok = false;
    error_reply("could not wake radio. Use radio reset");
    return false;
}

static void send_status(void)
{
    char state[5] = "null";
    const char *standby = cc1101_standby_name(radio.standby);
    if (!standby) {
        uint8_t marcstate;
        if (!cc1101_state(&radio, &marcstate)) {
            error_reply("radio status read failed");
            return;
        }
        snprintf(state, sizeof(state), "%u", (unsigned)marcstate);
    }
    const char *quote = standby ? "\"" : "";
    const cc1101_settings_t *a = &tuned.actual;
    reply("{\"type\":\"response\",\"ok\":true,\"config_id\":%" PRIu32
          ",\"partnum\":%u,\"version\":%u,\"marcstate\":%s,\"standby\":%s%s%s,\"xtal_hz\":%" PRIu32
          ",\"frequency_hz\":%" PRIu32 ",\"bitrate\":%" PRIu32 ",\"deviation_hz\":%" PRIu32
          ",\"bandwidth_hz\":%" PRIu32 ",\"modulation\":\"%s\""
          ",\"requested_hz\":%" PRIu32 ",\"requested_bitrate\":%" PRIu32
          ",\"requested_deviation_hz\":%" PRIu32 ",\"requested_bandwidth_hz\":%" PRIu32 "}\n",
          config_id, radio.partnum, radio.version, state, quote, standby ? standby : "null", quote, radio.crystal_hz,
          a->frequency_hz, a->bitrate, a->deviation_hz, a->bandwidth_hz,
          modulation_name(a->modulation), requested.frequency_hz, requested.bitrate,
          requested.deviation_hz, requested.bandwidth_hz);
}

static void send_statistics(void)
{
    rf_statistics_t s = rf_capture_statistics();
    char extra[192] = "";
#if CONFIG_IDF_TARGET_ESP32
    snprintf(extra, sizeof(extra),
             ",\"gdo0_edges\":%" PRIu32 ",\"gdo2_edges\":%" PRIu32
             ",\"idle_ends\":%" PRIu32 ",\"carrier_ends\":%" PRIu32 ",\"window_ends\":%" PRIu32,
             s.data_edges, s.carrier_edges, s.idle_ends, s.carrier_ends, s.window_ends);
#endif
    reply("{\"type\":\"response\",\"ok\":true,\"active\":%s,\"blocks\":%" PRIu32
          ",\"dropped\":%" PRIu32 ",\"bursts\":%" PRIu32 ",\"rearm_errors\":%" PRIu32
          ",\"stopped_arms\":%" PRIu32 ",\"full_buffers\":%" PRIu32 "%s}\n",
          rf_capture_active() ? "true" : "false", s.blocks, s.dropped, s.bursts,
          s.rearm_errors, s.stopped_arms, s.full_buffers, extra);
}

static void send_capture_block(const rf_block_t *block, unsigned tick_hz, bool carrier_available,
                               bool sample_rssi)
{
    uint8_t bytes[RF_BLOCK_SYMBOLS * 4];
    for (unsigned i = 0; i < block->count; ++i) {
        rmt_symbol_word_t s = block->symbols[i];
        uint16_t first = s.duration0 | (s.level0 << 15);
        uint16_t second = s.duration1 | (s.level1 << 15);
        bytes[4 * i] = (uint8_t)first;
        bytes[4 * i + 1] = (uint8_t)(first >> 8);
        bytes[4 * i + 2] = (uint8_t)second;
        bytes[4 * i + 3] = (uint8_t)(second >> 8);
    }

    char hex[RF_BLOCK_SYMBOLS * 8 + 1];
    encode_hex(hex, bytes, block->count * 4);
    int rssi;
    char rssi_text[16] = "null";
    int64_t sample_us = esp_timer_get_time();
    if (sample_rssi && cc1101_rssi(&radio, &rssi)) {
        snprintf(rssi_text, sizeof(rssi_text), "%d", rssi);
    }
    char extra[160] = "";
#if CONFIG_IDF_TARGET_ESP32
    snprintf(extra, sizeof(extra),
             ",\"arm_us\":%" PRId64 ",\"gdo0_edges\":%" PRIu32 ",\"gdo2_edges\":%" PRIu32
             ",\"end_reason\":\"%s\"", block->arm_us, block->data_edges,
             block->carrier_edges, block->end_reason);
#endif
    reply("{\"type\":\"capture\",\"mode\":\"rmt-runs-v1\",\"callback_us\":%" PRId64
          ",\"rssi_sample_us\":%" PRId64 ",\"rssi_half_dbm\":%s,\"carrier\":%u"
          ",\"frequency_hz\":%" PRIu32 ",\"config_id\":%" PRIu32 ",\"seq\":%" PRIu32
          ",\"burst\":%" PRIu32 ",\"dropped\":%" PRIu32 ",\"tick_hz\":%u"
          ",\"symbol_count\":%u,\"final\":%s%s,\"hex\":\"%s\"}\n",
          block->callback_us, sample_us, rssi_text, carrier_available ? (unsigned)gpio_get_level(CONFIG_IOHC_GPIO_CARRIER) : 0,
          tuned.actual.frequency_hz, config_id, block->sequence, block->burst, block->dropped,
          tick_hz, block->count, block->final ? "true" : "false", extra, hex);
}

static void send_block(const rf_block_t *block)
{
    send_capture_block(block, RF_TICKS_HZ, true, true);
}

static void change_setting(const char *command)
{
    char field[16], value[16], extra;
    if (sscanf(command, "radio %15s %15s %c", field, value, &extra) != 2) {
        error_reply("unknown radio command");
        return;
    }
    cc1101_settings_t next = requested;
    if (strcmp(field, "modulation") == 0) {
        if (strcmp(value, "2fsk") == 0) next.modulation = CC1101_2FSK;
        else if (strcmp(value, "gfsk") == 0) next.modulation = CC1101_GFSK;
        else if (strcmp(value, "ook") == 0) next.modulation = CC1101_OOK;
        else {
            error_reply("unknown modulation");
            return;
        }
    } else {
        char *end;
        unsigned long long parsed = strtoull(value, &end, 10);
        if (*value < '0' || *value > '9' || *end != '\0' || parsed > UINT32_MAX) {
            error_reply("expected an unsigned integer");
            return;
        }
        if (strcmp(field, "frequency") == 0) next.frequency_hz = (uint32_t)parsed;
        else if (strcmp(field, "bitrate") == 0) next.bitrate = (uint32_t)parsed;
        else if (strcmp(field, "bandwidth") == 0) next.bandwidth_hz = (uint32_t)parsed;
        else if (strcmp(field, "deviation") == 0) next.deviation_hz = (uint32_t)parsed;
        else {
            error_reply("unknown radio setting");
            return;
        }
    }
    cc1101_tuning_t next_tuning;
    if (!cc1101_tune(radio.crystal_hz, &next, &next_tuning)) {
        error_reply("setting outside supported values");
        return;
    }
    if (!cc1101_apply(&radio, &next_tuning)) {
        radio_ok = cc1101_start(&radio, &tuned);
        error_reply(radio_ok ? "retune failed. Previous settings restored"
                             : "retune failed. Use radio reset");
        return;
    }
    requested = next;
    tuned = next_tuning;
    ++config_id;
    send_status();
}

#ifdef IOHC_ENABLE_BENCH
typedef struct {
    unsigned dwells, visits[3];
    int64_t first_rx_us;
    uint32_t blocks, dropped;
} scan_stats_t;

static bool drain_scan(void)
{
    static rf_block_t block;
    int64_t limit = esp_timer_get_time() + 100000;
    while (rf_capture_pending() || !host_transport_ready()) {
        if (esp_timer_get_time() >= limit) return false;
        if (host_transport_ready() && rf_capture_pop(&block)) send_block(&block);
        else vTaskDelay(1);
    }
    return true;
}

/* The adapter has released both pins. Keep the existing partial RX recorder
 * and its sequence numbers. Never join runs across a retune. */
static bool scan_replies(const bench_scan_t *plan, const cc1101_tuning_t channels[3],
                         int64_t sent_us, scan_stats_t *stats)
{
    static rf_block_t block;
    const int64_t deadline = sent_us + 2000000;
    const rf_statistics_t before = rf_capture_statistics();
    if (gpio_set_direction(CONFIG_IOHC_GPIO_CARRIER, GPIO_MODE_INPUT) != ESP_OK ||
        rf_capture_init(CONFIG_IOHC_GPIO_DATA) != ESP_OK) return false;
    capture_ok = true;
    while (esp_timer_get_time() < deadline) {
        const unsigned index = stats->dwells % plan->count;
        tuned = channels[index];
        const bool ready = stats->dwells ? cc1101_apply(&radio, &tuned) : cc1101_start(&radio, &tuned);
        if (!ready) return false;
        ++config_id;
        if ((plan->count > 1 ? rf_capture_start_scan() : rf_capture_start()) != ESP_OK) return false;
        const int64_t start = esp_timer_get_time();
        if (!stats->dwells) stats->first_rx_us = start - sent_us;
        ++stats->dwells;
        ++stats->visits[index];
        int64_t last = -1;
        while (esp_timer_get_time() < deadline) {
            rf_capture_service();
            if (!rf_capture_active()) return false;
            const int64_t elapsed = esp_timer_get_time() - start;
            if (gpio_get_level(CONFIG_IOHC_GPIO_CARRIER)) last = elapsed;
            if (plan->count > 1 && bench_dwell_done(elapsed, last)) break;
            if (host_transport_ready() && rf_capture_pop(&block)) send_block(&block);
            else ulTaskNotifyTake(pdTRUE, 1);
        }
        if (rf_capture_stop() != ESP_OK || !drain_scan()) return false;
    }
    const rf_statistics_t after = rf_capture_statistics();
    stats->blocks = after.blocks - before.blocks;
    stats->dropped = after.dropped - before.dropped;
    return stats->dwells && stats->first_rx_us < 2000000 && after.rearm_errors == before.rearm_errors;
}

static bool scan_tuning(const bench_scan_t *plan, cc1101_tuning_t channels[3])
{
    for (unsigned i = 0; i < plan->count; ++i) {
        cc1101_settings_t settings = requested;
        settings.frequency_hz = plan->channels[i];
        if (!cc1101_tune(radio.crystal_hz, &settings, &channels[i])) {
            error_reply("invalid scan channel");
            return false;
        }
    }
    return true;
}

static bool restore_receive(bool released, const bench_scan_t *plan,
                            const cc1101_tuning_t channels[3], int64_t sent_us, scan_stats_t *stats)
{
    bool recorded = true;
    if (released && plan) {
        const cc1101_tuning_t original = tuned;
        recorded = scan_replies(plan, channels, sent_us, stats);
        tuned = original;
        if (!recorded) {
            if (rf_capture_stop() != ESP_OK) {
                radio_ok = false;
                error_reply("scan stop failed, reboot before use");
                return false;
            }
            static rf_block_t discard;
            while (rf_capture_pop(&discard)) {}
        }
    }
    if (!iohc_restore_diagnostic_rx(&oneway_service, released)) {
        error_reply("could not restore diagnostic receive mode. Use radio reset");
        return false;
    }
    if (!recorded) error_reply("scan recording failed");
    return recorded;
}

// Passive entry point. Never acquire the TX adapter or issue a probe.
static void capture_scan(void)
{
    bench_scan_t plan = {0};
    cc1101_tuning_t channels[3];
    if (!scan_channels("other", requested.frequency_hz, &plan)) {
        error_reply("choose an io-homecontrol channel first");
        return;
    }
    if (!scan_tuning(&plan, channels)) return;
    if (!wake_diagnostic_radio()) return;
    if (!capture_ok || rf_capture_active() || rf_capture_pending() || stop_pending ||
        rf_capture_deinit() != ESP_OK) {
        error_reply("capture unavailable or busy");
        return;
    }
    capture_ok = false;
    scan_stats_t stats = {0};
    if (!restore_receive(true, &plan, channels, esp_timer_get_time(), &stats)) return;
    reply("{\"type\":\"response\",\"ok\":true,\"result\":\"passive\","
          "\"channels_hz\":[%" PRIu32 ",%" PRIu32 "],\"visits\":[%u,%u],"
          "\"first_rx_us\":%" PRId64 ",\"blocks\":%" PRIu32 ",\"dropped\":%" PRIu32 "}\n",
          plan.channels[0], plan.channels[1], stats.visits[0], stats.visits[1],
          stats.first_rx_us, stats.blocks, stats.dropped);
}

static void capture_direct(bool split)
{
    if (!wake_diagnostic_radio()) return;
    if (!capture_ok || rf_capture_active() || rf_capture_pending() || stop_pending ||
        rf_capture_deinit() != ESP_OK) {
        error_reply("capture unavailable or busy");
        return;
    }
    capture_ok = false;
    iohc_cc1101_t *adapter;
    const esp_err_t opened = iohc_esp_radio_open_passive(&radio, &tuned, CONFIG_IOHC_GPIO_DATA,
                                                         CONFIG_IOHC_GPIO_CARRIER, split, &adapter);
    bool ok = opened == ESP_OK;
    uint32_t arms = 0, chunks = 0, burst = 0, emitted = 0, dropped = 0, empty = 0, gaps = 0;
    size_t max_words = 0, bits = 0;
    uint32_t split_frames = 0;
    if (ok) {
        ++config_id;
        const uint64_t deadline = adapter->io.now_us(adapter->io.context) + 75000000;
        bool need_arm = true;
        while (adapter->io.now_us(adapter->io.context) < deadline) {
            const void *words;
            size_t count;
            bool discontinuity;
            if (need_arm) {
                if (!adapter->io.arm_rx(adapter->io.context)) {
                    ok = false;
                    break;
                }
                ++burst;
                if (++arms == 1) {
                    reply("{\"type\":\"capture_ready\",\"path\":\"pairing_rx\"}\n");
                    host_transport_ready();
                }
            }
            const iohc_capture_result_t result = adapter->io.capture(adapter->io.context,
                                                    deadline, &words, &count, &discontinuity);
            if (result == IOHC_CAPTURE_TIMEOUT) break;
            need_arm = result == IOHC_CAPTURE_READY;
            if ((!need_arm && result != IOHC_CAPTURE_MORE) ||
                count > IOHC_RADIO_MAX_WORDS || (count && !words)) {
                ok = false;
                break;
            }
            ++chunks;
            if (discontinuity) {
                ++gaps;
                ++burst;
            }
            if (!count) ++empty;
            if (count > max_words) max_words = count;
            if (split) {
                const bool output_ready = host_transport_ready();
                iohc_wire_frame_t frame;
                if (iohc_cc1101_passive_split(adapter, words, count, need_arm, discontinuity,
                                             &bits, &frame)) {
                    ++split_frames;
                    if (!output_ready) {
                        ++dropped;
                        continue;
                    }
                    char hex[IOHC_MAX_FRAME * 2 + 1];
                    encode_hex(hex, frame.bytes, frame.size);
                    reply("{\"type\":\"split_frame\",\"burst\":%" PRIu32 ",\"chunk\":%" PRIu32
                          ",\"hex\":\"%s\"}\n", burst, chunks, hex);
                }
                continue;
            }
            static rf_block_t block;
            block.callback_us = esp_timer_get_time();
            block.burst = burst;
            for (size_t offset = 0; offset < count; offset += block.count) {
                size_t left = count - offset;
                block.count = left > RF_BLOCK_SYMBOLS ? RF_BLOCK_SYMBOLS : left;
                block.final = need_arm && block.count == left;
                const int64_t flush_limit = esp_timer_get_time() + 20000;
                while (!host_transport_ready() && esp_timer_get_time() < flush_limit) {
                    vTaskDelay(1);
                }
                if (!host_transport_ready()) {
                    dropped += (uint32_t)((left + RF_BLOCK_SYMBOLS - 1) / RF_BLOCK_SYMBOLS);
                    break;
                }
                block.sequence = emitted + dropped + 1;
                block.dropped = dropped;
                memcpy(block.symbols, (const uint8_t *)words + offset * sizeof(block.symbols[0]),
                       block.count * sizeof(block.symbols[0]));
                send_capture_block(&block, IOHC_RADIO_TICK_HZ, false, true);
                ++emitted;
            }
        }
        // Drain the final raw record before restoring RX and reporting the result.
        const int64_t flush_limit = esp_timer_get_time() + 100000;
        while (!host_transport_ready() && esp_timer_get_time() < flush_limit) vTaskDelay(1);
        if (!host_transport_ready()) ok = false;
    }
    const bool released = iohc_esp_radio_close() == ESP_OK;
    if (!restore_receive(released, NULL, NULL, 0, NULL)) return;
    if (!ok) {
        error_reply("pairing receiver capture failed");
        return;
    }
    reply("{\"type\":\"response\",\"ok\":true,\"result\":\"passive_direct\","
          "\"arms\":%" PRIu32 ",\"blocks\":%" PRIu32 ",\"dropped\":%" PRIu32
          ",\"chunks\":%" PRIu32 ",\"empty_chunks\":%" PRIu32
          ",\"rx_gaps\":%" PRIu32 ",\"max_words\":%zu,\"split_frames\":%" PRIu32 "}\n",
          arms, emitted, dropped, chunks, empty, gaps, max_words, split_frames);
}

static bool drain_trace_record(void)
{
    const int64_t deadline = esp_timer_get_time() + 100000;
    while (!host_transport_ready() && esp_timer_get_time() < deadline) vTaskDelay(1);
    return host_transport_ready();
}

static bool send_rx_trace(const iohc_rx_trace_t *trace)
{
    if (!drain_trace_record()) return false;
    reply("{\"type\":\"rx_trace\",\"tx_end_us\":%" PRIu64 ",\"first_arm_us\":%" PRIu64
          ",\"completed\":%u,\"empty\":%u,\"partial\":%u,\"gaps\":%u,\"saved_words\":%zu}\n",
          trace->tx_end_us, trace->first_arm_us, trace->completed, trace->empty,
          trace->partial, trace->gaps, trace->used);
    static rf_block_t block;
    uint32_t seq = 0, burst = 0, previous = 0;
    for (unsigned i = 0; i < trace->completed && i < IOHC_TRACE_ARMS; ++i) {
        const iohc_rx_trace_arm_t *arm = &trace->arms[i];
        if (arm->burst != previous || arm->gap) ++burst;
        previous = arm->burst;
        if (!drain_trace_record()) return false;
        reply("{\"type\":\"rx_chunk\",\"burst\":%" PRIu32 ",\"armed_us\":%" PRIu64
              ",\"ready_us\":%" PRIu64 ",\"reported_words\":%zu,\"saved_words\":%zu,"
              "\"final\":%s,\"gap\":%s}\n",
              burst, arm->armed_us, arm->ready_us, arm->reported, arm->saved,
              arm->final ? "true" : "false", arm->gap ? "true" : "false");
        block.callback_us = arm->ready_us;
        block.burst = burst;
        for (size_t offset = 0; offset < arm->saved; offset += block.count) {
            if (!drain_trace_record()) return false;
            const size_t left = arm->saved - offset;
            block.count = left > RF_BLOCK_SYMBOLS ? RF_BLOCK_SYMBOLS : left;
            block.final = arm->final && block.count == left;
            block.sequence = ++seq;
            memcpy(block.symbols, trace->words + arm->offset + offset,
                   block.count * sizeof(block.symbols[0]));
            send_capture_block(&block, IOHC_RADIO_TICK_HZ, false, false);
        }
    }
    return drain_trace_record();
}

static bool send_pair_diagnostics(const iohc_exchange_diagnostics_t *diagnostics)
{
    static const char *const tx_status[] = {
        [IOHC_SEND_OK] = "sent", [IOHC_SEND_EXPIRED] = "expired",
        [IOHC_SEND_DENIED] = "channel_busy", [IOHC_SEND_FAULT] = "radio_error",
    };
    for (size_t i = 0; i < diagnostics->count; ++i) {
        if (!drain_trace_record()) return false;
        const iohc_exchange_stage_t *stage = &diagnostics->stages[i];
        reply("{\"type\":\"pair_stage\",\"stage\":%zu,\"phase\":%d,\"tx_command\":%u,"
              "\"tx_result\":\"%s\",\"tx_frequency_hz\":%" PRIu32
              ",\"rx_armed\":%s,\"rx_frequency_hz\":%" PRIu32 ",\"rx_after_tx_us\":%" PRIu64
              ",\"chunks\":%" PRIu32 ",\"partial\":%" PRIu32 ",\"empty\":%" PRIu32
              ",\"gaps\":%" PRIu32 ",\"valid_candidates\":%" PRIu32
              ",\"addressed_candidates\":%" PRIu32 ",\"discovery_candidates\":%" PRIu32
              ",\"acceptance\":%d,\"accepted_command\":%u,\"accepted_after_tx_us\":%" PRIu64
              ",\"confirm_timed_out\":%s}\n",
              i + 1, (int)stage->phase, (unsigned)stage->tx_command, tx_status[stage->tx_result],
              stage->tx_frequency_hz, stage->rx_armed ? "true" : "false", stage->rx_frequency_hz,
              stage->rx_after_tx_us, stage->chunks, stage->partial,
              stage->empty, stage->gaps, stage->valid_candidates, stage->addressed_candidates,
              stage->discovery_candidates, (int)stage->acceptance,
              (unsigned)stage->accepted_command, stage->accepted_after_tx_us,
              stage->confirm_timed_out ? "true" : "false");
    }
    return drain_trace_record();
}

static void oneway_status(unsigned channel, bool reveal_key)
{
    const iohc_command_t command = {.type = IOHC_COMMAND_STATUS, .status_channel = channel};
    uint8_t identity_key[IOHC_KEY_SIZE] = {0};
    const iohc_command_status_t status = reveal_key ? iohc_command_read_status(channel, identity_key) :
        iohc_command_execute(&oneway_service, &command).status;
    if (status.error != ESP_OK) {
        error_reply("could not read one-way identity from NVS");
    } else if (!status.has_identity) {
        reply("{\"type\":\"response\",\"ok\":true,\"channel\":%u,\"has_identity\":false}\n", channel);
    } else {
        char source[IOHC_NODE_SIZE * 2 + 1];
        encode_hex(source, status.source, IOHC_NODE_SIZE);
        if (reveal_key) {
            char key[IOHC_KEY_SIZE * 2 + 1];
            encode_hex(key, identity_key, IOHC_KEY_SIZE);
            reply("{\"type\":\"response\",\"ok\":true,\"channel\":%u,\"has_identity\":true,"
                  "\"source\":\"%s\",\"key\":\"%s\",\"last_reserved_sequence\":%u}\n",
                  channel, source, key, (unsigned)status.last_reserved_sequence);
            mbedtls_platform_zeroize(key, sizeof(key));
        } else {
            reply("{\"type\":\"response\",\"ok\":true,\"channel\":%u,\"has_identity\":true,"
                  "\"source\":\"%s\",\"last_reserved_sequence\":%u}\n",
                  channel, source, (unsigned)status.last_reserved_sequence);
        }
    }
    mbedtls_platform_zeroize(identity_key, sizeof(identity_key));
}

static void bench_oneway(const char *command)
{
    unsigned channel;
    if (!strncmp(command, "status", 6) && bench_oneway_channel(command + 6, &channel)) {
        oneway_status(channel, false);
        return;
    }
    if (!strncmp(command, "key", 3) && bench_oneway_channel(command + 3, &channel)) {
        oneway_status(channel, true);
        return;
    }

    iohc_command_t execution = {.type = IOHC_COMMAND_ONEWAY};
    iohc_oneway_request_t *request = &execution.oneway;
    if (!bench_oneway_parse(command, &request->action, &request->pa, &request->channel)) {
        error_reply("expected one-way action with 0xNN [channel], or status/key [channel]; open-window needs channel");
        return;
    }
    const iohc_oneway_result_t result = iohc_command_execute(&oneway_service, &execution).oneway;
    switch (result.outcome) {
    case IOHC_ONEWAY_RADIO_UNAVAILABLE:
        error_reply("radio unavailable. Check wiring and use radio reset");
        return;
    case IOHC_ONEWAY_CAPTURE_UNAVAILABLE:
        error_reply("one-way bench requires 868.95 MHz and idle capture");
        return;
    case IOHC_ONEWAY_REQUEST_EXPIRED:
    case IOHC_ONEWAY_REQUEST_UNAVAILABLE:
        error_reply("one-way command unavailable: check identity, storage and capture");
        return;
    case IOHC_ONEWAY_RESTORE_FAILED:
        error_reply("could not restore diagnostic receive mode. Use radio reset");
        return;
    case IOHC_ONEWAY_COMPLETE:
        break;
    }
    char source[7];
    encode_hex(source, result.source, sizeof(result.source));
    reply("{\"type\":\"response\",\"ok\":true,\"result\":\"%s\","
          "\"source\":\"%s\",\"channel\":%u,\"copies_sent\":%u,\"last_reserved_sequence\":%u}\n",
          iohc_oneway_send_status(result.send_result), source, request->channel,
          result.copies_sent, (unsigned)result.last_reserved_sequence);
}

static void bench_discover(const char *command)
{
    uint8_t pa;
    bench_scan_t plan_scan;
    uint8_t target[IOHC_NODE_SIZE];
    uint32_t pair_reply_hz = 0;
    bool confirm_discovery = false;
    const bool pair = bench_pair_parse(command, &pa, target, &pair_reply_hz, &confirm_discovery);
    const bool tracing = bench_trace_parse(command, &pa);
    cc1101_tuning_t channels[3];
    const bool scan = bench_scan_parse(command, requested.frequency_hz, &plan_scan);
    if (scan) {
        pa = plan_scan.pa;
        if (!scan_tuning(&plan_scan, channels)) return;
    } else if (!pair && !tracing && !bench_discover_parse(command, &pa)) {
        error_reply("expected bench discover, bench trace, bench scan or bench pair");
        return;
    }
    if (!wake_diagnostic_radio()) return;
    static iohc_rx_trace_t trace;
    static iohc_exchange_diagnostics_t diagnostics;
    if (rf_capture_active() || rf_capture_pending() || stop_pending) {
        error_reply("stop capture first");
        return;
    }
    if (requested.frequency_hz != 868250000 && requested.frequency_hz != 868950000 &&
        requested.frequency_hz != 869850000) {
        error_reply("choose an io-homecontrol channel first");
        return;
    }
    cc1101_tuning_t pair_reply_tuning;
    const bool pair_retune = pair_reply_hz && pair_reply_hz != requested.frequency_hz;
    if (pair_retune) {
        cc1101_settings_t settings = requested;
        settings.frequency_hz = pair_reply_hz;
        if (!cc1101_tune(radio.crystal_hz, &settings, &pair_reply_tuning)) {
            error_reply("invalid pairing reply channel");
            return;
        }
    }
    uint8_t mac[6];
    if (esp_efuse_mac_get_default(mac) != ESP_OK) {
        error_reply("cannot read device identity");
        return;
    }
    uint8_t own[IOHC_NODE_SIZE] = {mac[3], mac[4], mac[5]};
    if ((!own[0] && !own[1]) || (own[0] == 0xff && own[1] == 0xff && own[2] == 0xff)) {
        own[0] = 0x02;
    }

    static iohc_controller_t controller;
    iohc_wire_frame_t initial;
    if (pair && (iohc_prepare_enrollment(&controller, own, target) != ESP_OK ||
                 !iohc_begin_pairing(&controller, confirm_discovery, &initial))) {
        mbedtls_platform_zeroize(&controller, sizeof(controller));
        error_reply("pairing unavailable: check the target and saved controller state");
        return;
    }
    if (rf_capture_deinit() != ESP_OK) {
        if (pair) mbedtls_platform_zeroize(&controller, sizeof(controller));
        error_reply("could not release receive capture");
        return;
    }
    capture_ok = false;
    iohc_cc1101_t *adapter;
    const esp_err_t opened = iohc_esp_radio_open(&radio, &tuned, pa, CONFIG_IOHC_GPIO_DATA,
                                                CONFIG_IOHC_GPIO_CARRIER, &adapter);
    if (pair) diagnostics = (iohc_exchange_diagnostics_t){0};
    iohc_radio_result_t outcome = IOHC_RADIO_IO_ERROR;
    iohc_wire_frame_t frame;
    if (opened == ESP_OK && scan) {
        outcome = iohc_cc1101_probe(adapter, own, plan_scan.preamble, esp_timer_get_time() + 2000000);
    } else if (opened == ESP_OK && pair) {
        const iohc_radio_exchange_t plan = {
            .reply_tuning = pair_retune ? &pair_reply_tuning : NULL,
            .initial_preamble_bytes = 32,
            .continuation_preamble_bytes = 8,
            .deadline_us = (uint64_t)esp_timer_get_time() + 8000000,
            .diagnostics = &diagnostics,
            .discovery_confirm_wait_us = confirm_discovery ? 1500000 : 0,
        };
        outcome = iohc_cc1101_exchange(adapter, &controller, &initial, &plan, &frame);
    } else if (opened == ESP_OK) {
        const iohc_radio_exchange_t plan = {
            .initial_preamble_bytes = 32,
            .deadline_us = (uint64_t)esp_timer_get_time() + 2000000,
        };
        if (tracing) iohc_esp_rx_trace(&trace);
        outcome = iohc_cc1101_discover(adapter, own, &plan, &frame);
    }

    const int64_t sent_us = esp_timer_get_time();
    const bool released = iohc_esp_radio_close() == ESP_OK;
    iohc_esp_rx_trace(NULL);
    bool saved = false;
    if (pair) {
        saved = outcome == IOHC_RADIO_ENROLLED && iohc_save_enrollment(&controller) == ESP_OK;
        mbedtls_platform_zeroize(&controller, sizeof(controller));
    }
    scan_stats_t stats = {0};
    if (!restore_receive(released, outcome == IOHC_RADIO_PROBE_SENT ? &plan_scan : NULL,
                         channels, sent_us, &stats)) return;
    if (tracing && opened == ESP_OK && !send_rx_trace(&trace)) {
        error_reply("could not drain discovery trace");
        return;
    }
    if (pair) {
        const bool diagnostic_complete = send_pair_diagnostics(&diagnostics);
        const char *status = saved ? "enrolled" :
            outcome == IOHC_RADIO_ENROLLED ? "confirmed_storage_error" :
            outcome == IOHC_RADIO_REFUSED ? "refused" :
            outcome == IOHC_RADIO_TX_DENIED ? "channel_busy" :
            outcome == IOHC_RADIO_TIMEOUT ? "timeout" :
            outcome == IOHC_RADIO_CRYPTO_ERROR ? "crypto_error" : "radio_error";
        char node[7];
        encode_hex(node, target, sizeof(target));
        reply("{\"type\":\"response\",\"ok\":true,\"result\":\"%s\","
              "\"target\":\"%s\",\"confirmed\":%s,\"saved\":%s,"
              "\"diagnostic_complete\":%s,\"stages_omitted\":%u}\n",
              status, node, outcome == IOHC_RADIO_ENROLLED ? "true" : "false",
              saved ? "true" : "false", diagnostic_complete ? "true" : "false", diagnostics.omitted);
        return;
    }
    if (opened != ESP_OK || outcome == IOHC_RADIO_IO_ERROR || outcome == IOHC_RADIO_INVALID) {
        error_reply("bench discovery radio error");
        return;
    }

    if (scan) {
        char node[7];
        encode_hex(node, own, sizeof(own));
        reply("{\"type\":\"response\",\"ok\":true,\"result\":\"%s\",\"own\":\"%s\","
              "\"frequency_hz\":%" PRIu32 ",\"first_rx_us\":%" PRId64 ",\"dwells\":%u,"
              "\"channels_hz\":[%" PRIu32 ",%" PRIu32 ",%" PRIu32 "],"
              "\"visits\":[%u,%u,%u],\"blocks\":%" PRIu32 ",\"dropped\":%" PRIu32 "}\n",
              outcome == IOHC_RADIO_PROBE_SENT ? "recorded" :
              outcome == IOHC_RADIO_TX_DENIED ? "channel_busy" : "expired",
              node, tuned.actual.frequency_hz, stats.first_rx_us, stats.dwells,
              plan_scan.channels[0], plan_scan.channels[1], plan_scan.channels[2],
              stats.visits[0], stats.visits[1], stats.visits[2], stats.blocks, stats.dropped);
        return;
    }
    const char *result = outcome == IOHC_RADIO_DISCOVERY_REPLY ? "reply" :
                         outcome == IOHC_RADIO_TX_DENIED ? "channel_busy" : "timeout";
    char source[2 * IOHC_NODE_SIZE + 1] = {0};
    char hex[2 * IOHC_MAX_FRAME + 1] = {0};
    if (outcome == IOHC_RADIO_DISCOVERY_REPLY) {
        encode_hex(source, frame.bytes + 5, IOHC_NODE_SIZE);
        encode_hex(hex, frame.bytes, frame.size);
    }
    reply("{\"type\":\"response\",\"ok\":true,\"result\":\"%s\",\"frequency_hz\":%" PRIu32
          ",\"source\":\"%s\",\"hex\":\"%s\"}\n", result, tuned.actual.frequency_hz, source, hex);
}
#endif

static void handle_command(const char *command)
{
#ifdef IOHC_ENABLE_WIFI
    if (strcmp(command, "wifi status") == 0) {
        const esp_ip4_addr_t ip = iohc_wifi_station_ipv4();
        if (wifi_start_result == ESP_ERR_NOT_FOUND) {
            reply("{\"type\":\"response\",\"ok\":true,\"wifi\":\"unconfigured\"}\n");
        } else if (wifi_start_result != ESP_OK) {
            reply("{\"type\":\"response\",\"ok\":true,\"wifi\":\"startup_error\",\"esp_error\":%d}\n",
                  (int)wifi_start_result);
        } else if (ip.addr == 0) {
            reply("{\"type\":\"response\",\"ok\":true,\"wifi\":\"connecting\"}\n");
        } else {
            reply("{\"type\":\"response\",\"ok\":true,\"wifi\":\"online\",\"ipv4\":\"" IPSTR "\","
                  "\"power_save\":\"%s\"}\n", IP2STR(&ip), iohc_wifi_station_power_save());
        }
        return;
    }
    if (strcmp(command, "http status") == 0) {
        const char *state = http_start_result == ESP_OK ? "ready" :
            http_start_result == ESP_ERR_NOT_FOUND ? "disabled" : "startup_error";
        reply("{\"type\":\"response\",\"ok\":true,\"http\":\"%s\",\"esp_error\":%d}\n",
              state, (int)http_start_result);
        return;
    }
#endif
#ifdef IOHC_ENABLE_BENCH
    if (strcmp(command, "system diagnostics") == 0) {
        const iohc_command_timing_t timing = iohc_command_last_timing();
        char system[IOHC_SYSTEM_JSON_SIZE];
        if (!iohc_system_diagnostics_json(system, sizeof(system), &timing)) {
            error_reply("system diagnostics unavailable");
        } else {
            reply("{\"type\":\"response\",\"ok\":true,\"system\":%s}\n", system);
        }
        return;
    }
#endif
    if (strcmp(command, "info") == 0) {
        const esp_app_desc_t *app = esp_app_get_description();
        char sha[sizeof(app->app_elf_sha256) * 2 + 1];
        encode_hex(sha, app->app_elf_sha256, sizeof(app->app_elf_sha256));
        reply("{\"type\":\"response\",\"ok\":true,\"schema\":1,\"firmware\":\"%s\","
#ifdef IOHC_ENABLE_BENCH
              "\"bench_scan\":true,\"bench_pair\":true,\"bench_pair_reply_channel\":true,"
              "\"bench_pair_discovery_confirm\":true,"
              "\"bench_oneway\":true,\"bench_oneway_status\":true,\"bench_oneway_tilt\":true,"
              "\"bench_oneway_channels\":5,\"bench_oneway_open_window\":true,"
              "\"bench_trace\":true,\"capture_direct\":true,\"capture_split\":true,"
#endif
              "\"profile\":\"" IOHC_PROFILE "\",\"elf_sha256\":\"%s\",\"git\":%s,"
              "\"radio_ready\":%s,\"capture_ready\":%s,\"pins_valid\":%s}\n",
              app->version, sha, iohc_git_json, radio_ok ? "true" : "false",
              capture_ok ? "true" : "false", pins_ok ? "true" : "false");
    } else if (strcmp(command, "capture statistics") == 0) {
        send_statistics();
    } else if (strcmp(command, "capture stop") == 0) {
        if (rf_capture_stop() == ESP_OK) {
            stop_pending = true;
        } else {
            error_reply("capture stop failed");
        }
    } else if (strcmp(command, "radio reset") == 0) {
        if (rf_capture_active() || rf_capture_pending()) {
            error_reply("stop capture first");
#ifdef IOHC_ENABLE_BENCH
        } else if (iohc_esp_radio_close() != ESP_OK) {
            radio_ok = false;
            error_reply("could not release bench radio. Reboot the board");
#endif
        } else if (pins_ok && (radio_ok = cc1101_start(&radio, &tuned))) {
            ++config_id;
#ifdef IOHC_ENABLE_BENCH
            if (!capture_ok) {
                capture_ok = rf_capture_init(CONFIG_IOHC_GPIO_DATA) == ESP_OK;
            }
#endif
            send_status();
        } else {
            error_reply("CC1101 reset or identification failed");
        }
    } else if (!radio_ok) {
        error_reply("radio unavailable. Check wiring and use radio reset");
#ifdef IOHC_ENABLE_BENCH
    } else if (strcmp(command, "capture direct") == 0) {
        capture_direct(false);
    } else if (strcmp(command, "capture split") == 0) {
        capture_direct(true);
    } else if (strcmp(command, "capture scan") == 0) {
        capture_scan();
    } else if (strncmp(command, "bench oneway ", 13) == 0) {
        bench_oneway(command + 13);
    } else if (strcmp(command, "bench") == 0 || strncmp(command, "bench ", 6) == 0) {
        bench_discover(command);
#endif
    } else if (strcmp(command, "capture start") == 0) {
        if (!capture_ok || rf_capture_active() || rf_capture_pending()) {
            error_reply("capture unavailable or already active");
        } else if (wake_diagnostic_radio()) {
            if (rf_capture_start() == ESP_OK) {
                ok_reply();
            } else {
                error_reply("capture unavailable or already active");
            }
        }
    } else if (strcmp(command, "radio status") == 0) {
        send_status();
    } else if (strcmp(command, "radio rssi") == 0) {
        if (!wake_diagnostic_radio()) return;
        int rssi;
        int64_t timestamp = esp_timer_get_time();
        if (cc1101_rssi(&radio, &rssi)) {
            reply("{\"type\":\"response\",\"ok\":true,\"sample_us\":%" PRId64
                  ",\"rssi_half_dbm\":%d,\"carrier\":%u,\"config_id\":%" PRIu32 "}\n",
                  timestamp, rssi, (unsigned)gpio_get_level(CONFIG_IOHC_GPIO_CARRIER), config_id);
        } else {
            error_reply("RSSI read failed");
        }
    } else if (strcmp(command, "radio registers") == 0) {
        if (!wake_diagnostic_radio()) return;
        uint8_t config[CC1101_CONFIG_COUNT], status[CC1101_STATUS_COUNT];
        char config_hex[sizeof(config) * 2 + 1], status_hex[sizeof(status) * 2 + 1];
        if (cc1101_dump(&radio, config, status)) {
            encode_hex(config_hex, config, sizeof(config));
            encode_hex(status_hex, status, sizeof(status));
            reply("{\"type\":\"response\",\"ok\":true,\"config_id\":%" PRIu32
                  ",\"config_base\":0,\"config_hex\":\"%s\",\"status_base\":48,"
                  "\"status_hex\":\"%s\"}\n", config_id, config_hex, status_hex);
        } else {
            error_reply("register read failed");
        }
    } else if (strncmp(command, "radio ", 6) == 0 &&
               !rf_capture_active() && !rf_capture_pending()) {
        change_setting(command);
    } else {
        error_reply("unknown command or stop capture before retuning");
    }
}

static void dispatch(const char *command)
{
    request_id[0] = '\0';
    if (*command == '@') {
        if (strspn(command + 1, "0123456789abcdef") != 8 || command[9] != ' ') {
            error_reply("invalid request tag");
            return;
        }
        memcpy(request_id, command + 1, 8);
        request_id[8] = '\0';
        command += 10;
    }
    if (*command) {
        handle_command(command);
    }
}

static bool valid_pins(void)
{
    const int pins[] = {CONFIG_IOHC_GPIO_CS, CONFIG_IOHC_GPIO_SCLK, CONFIG_IOHC_GPIO_MISO,
                        CONFIG_IOHC_GPIO_MOSI, CONFIG_IOHC_GPIO_DATA, CONFIG_IOHC_GPIO_CARRIER};
    for (size_t i = 0; i < sizeof(pins) / sizeof(*pins); ++i) {
        int pin = pins[i];
#if CONFIG_IDF_TARGET_ESP32
        // Exclude UART0, flash, input-only and boot pins except pulled-high CSn.
        if (!(pin == 4 || (pin == 5 && i == 0) || pin == 13 || pin == 14 ||
              (pin >= 16 && pin <= 19) || (pin >= 21 && pin <= 23) ||
              (pin >= 25 && pin <= 27) || pin == 32 || pin == 33)) {
#elif CONFIG_IDF_TARGET_ESP32C3
        if (pin < 0 || pin > 21 || pin == 2 || pin == 8 || pin == 9 ||
            (pin >= 11 && pin <= 19)) {
#endif
            return false;
        }
        for (size_t j = 0; j < i; ++j) {
            if (pins[j] == pin) {
                return false;
            }
        }
    }
    return true;
}

void app_main(void)
{
#if defined(IOHC_ENABLE_WIFI) && defined(CONFIG_PM_ENABLE)
#ifdef IOHC_AUTO_LIGHT_SLEEP
    esp_pm_lock_handle_t rf_awake;
    ESP_ERROR_CHECK(esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "iohc_rf", &rf_awake));
    ESP_ERROR_CHECK(esp_pm_lock_acquire(rf_awake));
#endif
    const esp_pm_config_t power = {
        .max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .min_freq_mhz = 40,
#ifdef IOHC_AUTO_LIGHT_SLEEP
        .light_sleep_enable = true,
#endif
    };
    ESP_ERROR_CHECK(esp_pm_configure(&power));
#endif
    if (host_transport_init() != ESP_OK) {
        return;
    }
    pins_ok = valid_pins();
    requested = default_settings;
    radio.crystal_hz = CONFIG_IOHC_CC1101_XTAL_HZ;
    if (pins_ok && cc1101_tune(radio.crystal_hz, &requested, &tuned)) {
        radio.bus = radio_port(CONFIG_IOHC_GPIO_SCLK, CONFIG_IOHC_GPIO_MISO, CONFIG_IOHC_GPIO_MOSI,
                               CONFIG_IOHC_GPIO_CS);
        gpio_set_direction(CONFIG_IOHC_GPIO_CARRIER, GPIO_MODE_INPUT);
        radio_ok = cc1101_start(&radio, &tuned);
        config_id = radio_ok ? 1 : 0;
        capture_ok = rf_capture_init(CONFIG_IOHC_GPIO_DATA) == ESP_OK;
    }

#ifdef IOHC_ENABLE_BENCH
    iohc_command_queue_init();
#endif
#ifdef IOHC_ENABLE_WIFI
#if defined(CONFIG_IOHC_WIFI_MIN_MODEM_SLEEP) || defined(CONFIG_IOHC_WIFI_MAX_MODEM_SLEEP)
    wifi_start_result = iohc_store_seed_identity_rng();
    if (wifi_start_result == ESP_OK)
#endif
    {
        wifi_start_result = iohc_wifi_station_start(CONFIG_IOHC_WIFI_SSID, CONFIG_IOHC_WIFI_PASSWORD);
    }
    if (wifi_start_result == ESP_OK) {
        iohc_store_use_rf_entropy();
        http_start_result = iohc_http_status_start();
    }
#endif
#if defined(IOHC_ENABLE_WIFI) && defined(CONFIG_IOHC_WIFI_CC1101_SLEEP)
    cc1101_standby_t standby_mode = CC1101_STANDBY_SLEEP;
#elif defined(IOHC_ENABLE_WIFI) && defined(CONFIG_IOHC_WIFI_CC1101_IDLE)
    cc1101_standby_t standby_mode = CC1101_STANDBY_IDLE;
#else
    cc1101_standby_t standby_mode = CC1101_STANDBY_NONE;
#endif
    static rf_block_t block;
    while (true) {
        rf_capture_service();
        if (host_transport_ready()) {
            if (stop_pending) {
                if (rf_capture_pop(&block)) {
                    send_block(&block);
                } else {
                    stop_pending = false;
                    send_statistics();
                    request_id[0] = '\0';
                }
            } else {
                const char *command = host_transport_command();
                if (command) {
                    dispatch(command);
                    if (!stop_pending) {
                        request_id[0] = '\0';
                    }
                } else if (rf_capture_pop(&block)) {
                    send_block(&block);
                }
            }
        }
#ifdef IOHC_ENABLE_BENCH
        const bool command_handled = iohc_command_service_next(&oneway_service);
#else
        const bool command_handled = false;
#endif
        if (!command_handled && standby_mode != CC1101_STANDBY_NONE && radio_ok &&
            radio.standby == CC1101_STANDBY_NONE && !stop_pending &&
            !rf_capture_active() && !rf_capture_pending() &&
            !cc1101_park(&radio, standby_mode)) {
            /* Fall back to continuous RX after a failed standby transition. */
            standby_mode = CC1101_STANDBY_NONE;
            radio_ok = cc1101_start(&radio, &tuned);
            if (radio_ok) ++config_id;
        }
#ifdef IOHC_AUTO_LIGHT_SLEEP
        if (!command_handled && radio.standby != CC1101_STANDBY_NONE && !stop_pending &&
            !rf_capture_active() && !rf_capture_pending() && !usb_serial_jtag_is_connected()) {
            /* The HTTP submitter notifies this task. The timeout also lets us
             * detect USB reconnection and retry the idle transition. */
            ESP_ERROR_CHECK(esp_pm_lock_release(rf_awake));
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
            ESP_ERROR_CHECK(esp_pm_lock_acquire(rf_awake));
            continue;
        }
#endif
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1));
    }
}
