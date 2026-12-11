# Current project status

**2026-12-10.** Physical bring-up succeeded with the CC1101 connected. M1 USB and M2 SPI checks passed. Initial M3–M6 hardware trials captured and decoded local remote traffic. M7 now has local and reference group 1 DOWN, MY/STOP and wheel captures. The default firmware remains receive-only.

| Area | State |
| --- | --- |
| Research | Pinned primary documentation and code review in [RESOURCES.md](RESOURCES.md). Findings and contradictions are in [PROTOCOL.md](PROTOCOL.md). |
| Firmware | The 204,048-byte ESP32-C3 image built on Windows using ESP-IDF v5.5.6 and passed esptool image checks. QEMU reached the application entry point. Native CTest passed the mocked register, tuning, RSSI and RX-only bus checks. |
| Host | CLI installed on Python 3.10.7. 13 tests passed, including bench command validation, serial mock and capture lifecycle, immutable storage and export, synthetic pulse timing and 92 published packet examples. An off-air SDR replay matched five rtl_433 frames byte for byte and verified the decoder's handling of a long final high run. |
| Physical I/O and RF | ESP32-C3 enumerated on COM4 and accepted the verified flash. The CC1101 reported version `0x14` and RX state `0x0d`. Three 60-second background captures had no valid frames. The local Situo trial produced six strong RF clusters and 15 CRC-valid frames at 868.95 MHz. See [HW-001](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive). |
| Motor compatibility | The local and reference remotes sent valid frames. Reference A moved the downstairs blinds. After a local group 1 mode change, its DOWN payload matched the references and the upstairs blind stayed still. The operator clarified that the third rear LED from the left is marked mode 2 and that the remotes were originally in mode 2. Earlier RF trials recorded LED indications without confirming them against the printed legend. [HW-003](EXPERIMENTS.md#hw-003--group-1-mystop-and-wheel-comparison) · [HW-004](EXPERIMENTS.md#hw-004--same-remote-group-1-retest-after-a-mode-change) |

The most recent tests and reproduction details are in [EXPERIMENTS.md](EXPERIMENTS.md) and [TEST_PLAN.md](TEST_PLAN.md). Known limitations and verification questions are tracked in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) and [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

M8 has an opt-in USB bench discovery command and matching `iohc bench-discover` CLI action. The native suite exercises command parsing and the adapter through a fake SPI bus and simulated RMT captures. [Bench build and command](BUILD.md#opt-in-discovery-bench) · [Offline validation](TEST_PLAN.md#offline-controller-validation)

## Next steps

1. Inspect the local Situo before changing enrollment. The operator reports two visibly damaged small PCB components and LED blinking when that area is touched. In the last button trial, only the wheel produced an indication (LED 4). Battery reinsertion had already failed to restore reliable group selection. With the battery removed, photograph the damaged area and identify the components and pads against an intact board of the same revision if available. [Current fault](EXPERIMENTS.md#hw-006--intermittent-control-response-on-the-exposed-situo-pcb)
2. The operator reports no spare remote paired to the affected blinds. Earlier sequential jogs could have been programming feedback, and current enrollment is unknown. A repaired original remote can test the existing association with an ordinary command. If the blind remains unresponsive, have an installer or electrician verify the supply at one affected motor before investigating enrollment on that motor. [Earlier symptoms](EXPERIMENTS.md#hist-001--intermittent-remote-behavior-before-loss-of-control) · [J4 io Protect troubleshooting table](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=44)
3. Repeat a power-on USB and SPI check at the start of the next bench session. If capture completeness matters, compare GDO0 against an independent logic or SDR trace.
4. Sweep the remotes on 868.25 and 869.85 MHz and look for attributable motor activity if further comparisons require it.
5. Identify the remaining powered upstairs motor and confirm its supply and supported discovery procedure before another authorized attempt. The circuit layout and target motor supply are unverified. [First active trial upstairs](DEVELOPMENT_PLAN.md#first-active-trial-upstairs)
6. If discovery remains inconclusive, use independent equipment to check the waveform, pin directions and reply timing. [Controller bench checks](TEST_PLAN.md#offline-controller-validation)
