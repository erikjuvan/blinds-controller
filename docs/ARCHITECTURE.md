# Architecture

## Firmware and host

Board-specific C branches use ESP-IDF's explicit `CONFIG_IDF_TARGET_ESP32` (classic ESP32) and `CONFIG_IDF_TARGET_ESP32C3` (SuperMini) macros. Kconfig names both targets for GPIO defaults. The top-level CMake configuration rejects other targets.

- `firmware/components/cc1101` implements register encoding, a bounded reset/state check, verified register writes, continuous RX and RSSI readback in portable C. A narrow injected SPI interface lets native tests run the same code used by the firmware.
- `radio_port` owns SPI2 on both boards, manual CSn, SO-ready polling and reset timing. `rf_capture` owns one RMT RX channel, the fixed receive buffer and a 12-block static queue. The ISR timestamps, copies and enqueues. The task handles radio samples, serial formatting and rearm. SDK drivers allocate their resources during initialization.
- `host_transport` owns bounded commands and a single resumable serial output slot. `main` owns radio and capture state. Retune and reset require capture to be idle and its queue to be empty. A failed retune attempts to restore the previous configuration. The default firmware is receive-only.
- `host/iohc_toolkit` handles serial transport, original recording, derived exports, offline decoding and statistics. The pulse schema is independent of Arduino and ESP32 SDK register types. An STM32 port can keep the driver, wire schema and host tools, while replacing SPI/USB/pulse capture.

The decoder joins contiguous partial blocks of the same burst and configuration. It breaks on missing sequence numbers and quantizes durations using the saved programmed bitrate by default. A measured long high can finish only the last UART cell of a complete CRC-valid frame. It preserves unknown data and uses CRC to select the extended known trailer layout. Data release, filtering and dropout can remove a sync or end transition, so a failed decode is a measurement outcome worth preserving.

## DevKit V1 receiver

The classic ESP32 uses UART0 on GPIO1/3 via its USB bridge at 115200 8N1. The application console is disabled. The SuperMini keeps USB Serial/JTAG. Both transports share the command parser, request IDs, resumable output slot and capture format. The `info` response includes a `profile` field so a recording identifies its build.

The original ESP32 lacks RMT RX ping-pong support. ESP-IDF 5.5.6 rejects partial receive on that chip in [rmt_receive](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_driver_rmt/src/rmt_rx.c). See the [ESP32 capabilities](https://github.com/espressif/esp-idf/blob/v5.5.6/components/soc/esp32/include/soc/soc_caps.h) and [RMT documentation](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/peripherals/rmt.html).

On the DevKit, the capture task polls GDO2 and arms GDO0 on carrier detection. Seven 64-word RMT banks hold up to 448 symbols at a 2 MHz APB-derived tick rate. When carrier drops, the task disables the GPIO input to let the idle timer expire, leaving the pin high impedance. The task restores input mode for the next burst or on stop. One callback produces up to four contiguous records sharing a timestamp and burst number. Only the last is final. A full buffer can mean truncation and increments `full_buffers`. The C3 keeps continuous partial reception with its XTAL clock.

This design targets isolated bursts with a preamble. Polling, weak carrier, buffer limits and UART throughput can lose data. RSSI and carrier fields are sampled during serialization and may already show idle. Neither absence of blocks nor zero queue drops proves complete coverage.

## Capture and wire format

The host sends printable ASCII commands terminated by LF or CRLF. Replies and stream records are one UTF-8 JSON object per line. A host command takes optional `@<eight lowercase hex digits> ` before the command. The device echoes this as `request_id` on its response for correlation. One request at a time is supported. An initial empty line can discard stale partial input. USB CDC baud is set to 115200 by the host for portability, while native USB provides physical throughput.

| Wire record | Contents |
| --- | --- |
| `response` | `ok`, on failure `error`, and the optional `request_id`. `info` identifies firmware, schema, build ELF hash and readiness. `radio status` includes the requested and quantized tuning, crystal rate, chip identity, config ID and MARCSTATE. `radio registers` returns hex dumps from configuration addresses 0x00–0x2e and status addresses 0x30–0x3d. `radio rssi` gives a timed signed RSSI in half dBm and instantaneous GDO2 carrier state. |
| `capture` | `mode=rmt-runs-v1`, `callback_us` on the device monotonic clock, `rssi_sample_us`, `rssi_half_dbm` or null, `carrier`, programmed `frequency_hz`, `config_id`, block `seq`, RMT arm `burst`, cumulative `dropped`, `tick_hz`, `symbol_count`, boolean `final` and pulse `hex`. Each symbol is two little-endian 16-bit level-duration words. Bit 15 is level and bits 0–14 are ticks. Zero duration is a terminal/padding word and is preserved on disk. A block can carry 0–120 symbols. |
| Capture statistics | `blocks` counts attempted block deliveries, `dropped` counts queue drops, `bursts` counts RMT arms, `rearm_errors` counts failed rearms and `stopped_arms` counts user stops that interrupted an active arm. `capture stop` disables the peripheral and drains already queued blocks before returning these statistics. |

Capture time is callback time, including interrupt and idle-detection latency. RSSI and GDO2 are sampled later in the reader task, and RSSI may represent background after a burst. Sequence gaps report lost blocks between records. Counters are 32-bit and reset on reboot. The hardware filter can reject pulses below 2 µs and the detector ends a burst after approximately 350 µs without a transition. A single radio covers one channel at a time. Rearm gaps and RMT hardware event loss are separate from queue drops.

Original session JSONL starts with host `session` schema 1 and includes UTC timestamp, label, note, port, firmware, radio, registers and baseline counters. It then contains exact device lines plus any unparsed data in `wire_fragment.wire_hex`, ending with `session_end` and the stop counters when available. `complete` means the host got a stop response after its requested capture period or Ctrl+C. Export and decode create separate files. The decoded output contains contiguous-segment provenance and sync offset after run quantization. It is not a precise RF start time.

## Controller roadmap

The offline `iohc_controller` component serializes standard two-way frames, checks CRCs and packs and recovers UART-like over-air symbols. Its exchange state machine handles discovery, optional discovery confirmation, key transfer, and addressed position/STOP requests with challenge-response. Each step consumes or produces a byte array. The caller selects the discovery candidate, creates the controller identity and key, and owns RF transport, timing and cancellation. The ESP build check compiles an mbed TLS AES adapter and an NVS adapter for saving a single versioned enrollment record. The record includes the system key. Its at-rest protection depends on NVS encryption in the eventual application. [Upstream sources and license](RESOURCES.md)

In the optional adapter, GDO0 carries RMT TX and GDO2 carries demodulated RMT RX. Opening the adapter releases the MCU's GDO0 drive before resetting the radio and switches the CC1101 GDO0 output to high impedance before enabling the RMT waveform pin. A transaction starts TX from RX with the configured CCA mode, sends a bounded RMT waveform, issues IDLE, arms RMT RX and returns the radio to RX. The adapter can retune once to an explicitly configured reply channel. Follow-ups use the current channel. [TI CC1101 datasheet, §§17.4 and 27.1](https://www.ti.com/lit/ds/symlink/cc1101.pdf)

The discovery-only entry point reports the first eligible reply and ends the exchange. The caller selects a target explicitly before directed pairing. For directed exchanges, the adapter recovers CRC-valid replies and feeds them to the controller, which filters both addresses before advancing. An SPI or waveform failure invalidates the adapter and attempts to return the chip to IDLE, with a reset attempt if IDLE cannot be confirmed. Timing, channel coverage, CCA behavior in direct mode and RMT capture continuity still require measurements. Compare the CC1101 with the SX1276 reference if turnaround or channel coverage is inadequate.

The opt-in bench firmware exposes discovery through `bench discover 0xNN`. The command derives a probe source address from the ESP32 factory MAC, requires the raw PA byte as an argument and hands the pins to the adapter only when diagnostic capture is idle and drained. It releases the bench channels and restores diagnostic RX before returning a result. The USB request path exposes discovery only. [Bench build and command](BUILD.md#opt-in-discovery-bench)

After explicit authorization, pair an independent identity to one isolated authorized motor using its supported procedure. Persist only this controller's configuration and credentials. Compare movement, stop, tilt, position and status against known-good controls before adding groups. Keep startup and passive diagnostics strictly receive-only, apply country-specific transmission limits in any later implementation and preserve motor limits and safety functions.
