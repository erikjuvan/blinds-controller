# Current project status

**2026-12-10.** Physical bring-up succeeded with the CC1101 connected. M1 USB and M2 SPI checks passed. Initial M3–M6 hardware trials captured and decoded local remote traffic. M7 now has local and reference group 1 DOWN, MY/STOP and wheel captures. The receiver contains no RF transmission or enrollment path.

| Area | State |
| --- | --- |
| Research | Pinned primary documentation and code review in [RESOURCES.md](RESOURCES.md). Findings and contradictions are in [PROTOCOL.md](PROTOCOL.md). |
| Firmware | The 204,048-byte ESP32-C3 image built on Windows using ESP-IDF v5.5.6 and passed esptool image checks. QEMU reached the application entry point. Native CTest passed the mocked register, tuning, RSSI and RX-only bus checks. |
| Host | CLI installed on Python 3.10.7. 11 tests passed, including serial mock and capture lifecycle, immutable storage and export, synthetic pulse timing and 92 published packet examples. An off-air SDR replay matched five rtl_433 frames byte for byte and verified the decoder's handling of a long final high run. |
| Physical I/O and RF | ESP32-C3 enumerated on COM4 and accepted the verified flash. The CC1101 reported version `0x14` and RX state `0x0d`. Three 60-second background captures had no valid frames. The local Situo trial produced six strong RF clusters and 15 CRC-valid frames at 868.95 MHz. See [HW-001](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive). |
| Motor compatibility | Both remotes sent valid frames in the DOWN, MY/STOP and wheel trials. Reference A moved the downstairs blinds. Restoring local group 1 to mode 3 made its DOWN payload match the references, while the upstairs blind stayed still. [HW-004](EXPERIMENTS.md#hw-004--same-remote-group-1-retest-in-mode-3) |

The most recent tests and reproduction details are in [EXPERIMENTS.md](EXPERIMENTS.md) and [TEST_PLAN.md](TEST_PLAN.md). Known limitations and verification questions are tracked in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) and [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

## Next steps

1. Inspect the local Situo before changing enrollment. With the PCB exposed, the active group intermittently stuck on LED 1 and later LED 4. The wheel sometimes elicited a response while pushbuttons did not. Battery removal and reinsertion did not restore group selection. The operator reports normal behavior on A and B. Inspect the local pushbutton switches, solder joints and battery contacts. Use a photo to identify the selector before an unpowered continuity test. [Current fault](EXPERIMENTS.md#hw-006--intermittent-control-response-on-the-exposed-situo-pcb) · [Earlier symptoms](EXPERIMENTS.md#hist-001--intermittent-remote-behavior-before-loss-of-control)
2. The operator reports no spare remote paired to the affected blinds. Identify which circuit supplies the five affected motors and establish whether at least one receives mains power. An installer or electrician should verify the supply at the motor. Once power is confirmed, investigate the existing control association on one affected motor. Somfy distinguishes no-operation causes related to the drive supply or wiring from control-point enrollment. [J4 io Protect troubleshooting table](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=44)
3. Repeat a power-on USB and SPI check at the start of the next bench session. If capture completeness matters, compare GDO0 against an independent logic or SDR trace.
4. Sweep the remotes on 868.25 and 869.85 MHz and look for attributable motor activity if further comparisons require it.
