# Current project status

**2026-12-01.** M0 is complete. Firmware, host tooling and the passive decoder have passed the available software checks. The current bench milestone is M1 physical USB boot, followed by M2 SPI identification. The receiver contains no RF transmission or enrollment path.

| Area | State |
| --- | --- |
| Research | Pinned primary documentation and code review in [RESOURCES.md](RESOURCES.md). Findings and contradictions are in [PROTOCOL.md](PROTOCOL.md). |
| Firmware | The 204,048-byte ESP32-C3 image built on Windows using ESP-IDF v5.5.6 and passed esptool image checks. QEMU reached the application entry point. Native CTest passed the mocked register, tuning, RSSI and RX-only bus checks. |
| Host | CLI installed on Python 3.10.7. 11 tests passed, including serial mock and capture lifecycle, immutable storage and export, synthetic pulse timing and 92 published packet examples. An off-air SDR replay matched five rtl_433 frames byte for byte and verified the decoder's handling of a long final high run. |
| Physical I/O and RF | Board USB enumerating and talking to the CLI, SPI timing, real register readback, RSSI/carrier behavior, the RMT timing path and RF reception all await hardware measurements. |
| Motor compatibility | Local J406 response, repeat/hopping behavior, tilt mapping and the cause of the reported failure remain open. M7–M9 are future milestones. |

The most recent tests and reproduction details are in [EXPERIMENTS.md](EXPERIMENTS.md) and [TEST_PLAN.md](TEST_PLAN.md). Known limitations and verification questions are tracked in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) and [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

## Next steps

1. Flash the bare board over native USB and run `iohc info PORT`.
2. Disconnect USB and wire the CC1101 by GPIO number. On 2026-12-10, the photos of the project's Tenstar Robot board confirmed that its marked pads match the [wiring guide](HARDWARE.md#wiring). Confirm repeatable cold starts, chip ID, MARCSTATE `0x0d` and the RX configuration on the bench.
3. Save equal-duration background sessions on the three candidate RF centres. Capture a known working remote at 868.95 MHz, then repeat at the other centres. Inspect RSSI, GDO0 pulse timing, any decoded CRCs and stop statistics.
4. Proceed to matched local/reference trials only after the RF and capture path is understood.
