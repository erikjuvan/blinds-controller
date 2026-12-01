# Engineering decisions

## ADR-001 — Decode on the PC

Accepted. The ESP32 records demodulated levels and durations. Python reconstructs UART symbols and parses frames offline, so decoder changes need no reflash and the original data remains available. A byte-only UART or ordinary CC1101 packet mode would discard evidence when framing fails.

## ADR-002 — ESP-IDF 5.5.6 and a small RX-only CC1101 driver

Accepted. Native USB Serial/JTAG, hardware SPI and RMT are directly available in ESP-IDF. C and CMake fit the developer's existing workflow. RadioLib is MIT and supports direct RX through its HAL, but this milestone needs only a small register and strobe surface and none of its packet or TX APIs. ESPHome provides useful CC1101 and controller references. It adds a framework and the controller radio support uses other chips. No upstream firmware source is incorporated. Keep the SPI and RMT adapters separate from register encoding and the PC wire format.

## ADR-003 — Direct asynchronous RX with timed pulses

Accepted for bring-up. GDO0 carries the direct demodulated signal and GDO2 reports carrier sense. ESP32-C3 RMT measures durations and filters sub-symbol glitches. Its partial RX support lets longer bursts span multiple records. The Flipper FIFO sync technique is a useful candidate after raw baseline measurements. It may suppress malformed or unfamiliar bursts, so it is secondary for diagnosis. UART hardware is useful as a parallel framing cross-check. It cannot replace pulse evidence. Synchronous serial is another comparison path if asynchronous jitter causes persistent decode errors.

## ADR-004 — One USB stream and one immutable source recording

Accepted. Newline-delimited JSON with compact hex-encoded pulses gives bounded messages, terminal inspection and exact bytes from the device. A partial USB write resumes on the next loop. Capture blocks are queued separately and drops are counted. The cost is two text characters per pulse byte. Measure sustained loss on the bench before switching to binary or adding more capture modes.
