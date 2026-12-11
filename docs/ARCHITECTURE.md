# Architecture

## Firmware and host

- `firmware/components/cc1101` implements register encoding, a bounded reset/state check, verified register writes, continuous RX and RSSI readback in portable C. A narrow injected SPI interface lets native tests run the same code used by the firmware.
- `radio_port` owns ESP32-C3 SPI2, manual CSn, SO-ready polling and reset timing. `rf_capture` owns one RMT RX channel, the fixed receive buffer and a 12-block static queue. The ISR timestamps, copies and enqueues. The task handles radio samples, USB formatting and rearm. SDK drivers allocate their resources during initialization.
- `host_transport` owns bounded commands and a single resumable USB output slot. `main` owns radio and capture state. Retune and reset require capture to be idle and its queue to be empty. A failed retune attempts to restore the previous configuration. The default firmware is receive-only.
- `host/iohc_toolkit` handles serial transport, original recording, derived exports, offline decoding and statistics. The pulse schema is independent of Arduino and ESP32 SDK register types. An STM32 port can keep the driver, wire schema and host tools, while replacing SPI/USB/pulse capture.

The decoder joins contiguous partial blocks of the same burst and configuration. It breaks on missing sequence numbers and quantizes durations using the saved programmed bitrate by default. A measured long high can finish only the last UART cell of a complete CRC-valid frame. It preserves unknown data and uses CRC to select the extended known trailer layout. Data release, filtering and dropout can remove a sync or end transition, so a failed decode is a measurement outcome worth preserving.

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

After explicit authorization, pair an independent identity to one isolated authorized motor using its supported procedure. Persist only this controller's configuration and credentials. Compare movement, stop, tilt, position and status against known-good controls before adding groups. Keep startup and passive diagnostics strictly receive-only, apply country-specific transmission limits in any later implementation and preserve motor limits and safety functions.
