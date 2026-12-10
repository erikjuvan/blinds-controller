# Current project status

**2026-12-10.** Physical bring-up succeeded with the CC1101 connected. M1 USB and M2 SPI checks passed. Initial M3–M6 hardware trials captured and decoded local remote traffic. M7 now has local and reference group 1 DOWN, MY/STOP and wheel captures. The receiver contains no RF transmission or enrollment path.

| Area | State |
| --- | --- |
| Research | Pinned primary documentation and code review in [RESOURCES.md](RESOURCES.md). Findings and contradictions are in [PROTOCOL.md](PROTOCOL.md). |
| Firmware | The 204,048-byte ESP32-C3 image built on Windows using ESP-IDF v5.5.6 and passed esptool image checks. QEMU reached the application entry point. Native CTest passed the mocked register, tuning, RSSI and RX-only bus checks. |
| Host | CLI installed on Python 3.10.7. 11 tests passed, including serial mock and capture lifecycle, immutable storage and export, synthetic pulse timing and 92 published packet examples. An off-air SDR replay matched five rtl_433 frames byte for byte and verified the decoder's handling of a long final high run. |
| Physical I/O and RF | ESP32-C3 enumerated on COM4 and accepted the verified flash. The CC1101 reported version `0x14` and RX state `0x0d`. Three 60-second background captures had no valid frames. The local Situo trial produced six strong RF clusters and 15 CRC-valid frames at 868.95 MHz. See [HW-001](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive). |
| Motor compatibility | The local remote transmitted CRC-valid DOWN frames. Reference A moved the downstairs blinds, while the upstairs blinds stayed still in all group 1 DOWN trials. The observed execute payload differs between local and reference remotes, and both sent valid frames in the MY/STOP and wheel trial. [HW-002](EXPERIMENTS.md#hw-002--channel-1-down-comparison-with-downstairs-remotes) · [HW-003](EXPERIMENTS.md#hw-003--group-1-mystop-and-wheel-comparison) |

The most recent tests and reproduction details are in [EXPERIMENTS.md](EXPERIMENTS.md) and [TEST_PLAN.md](TEST_PLAN.md). Known limitations and verification questions are tracked in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) and [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

## Next steps

1. Confirm when the local group 1 was changed from mode 3 to mode 2 relative to the failure. Group 1 currently reads mode 2 on the local remote and mode 3 on A. With the operator’s agreement, restore local group 1 to mode 3 and repeat DOWN and wheel captures with the same remote. [HW-003](EXPERIMENTS.md#hw-003--group-1-mystop-and-wheel-comparison)
2. Repeat a power-on USB and SPI check at the start of the next bench session. If capture completeness matters, compare GDO0 against an independent logic or SDR trace.
3. Sweep the remotes on 868.25 and 869.85 MHz and look for attributable motor activity if further comparisons require it.
