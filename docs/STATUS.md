# Current project status

**2026-12-11.** [Discovery source review](PROTOCOL.md#j406-discovery-evidence-after-hw-018) found same-channel-only listening leaves two likely reply channels unobserved, with no confirmed pairing window. Next develop offline checks and split-channel reception before considering another authorized trial. The separate [Situo photo review](STM8L_REVERSE_ENGINEERING.md#photo-evidence-and-pad-map) identifies STM8L151C8U6 and a labeled SWIM1 pad. The [first STVP attempt](STM8L_REVERSE_ENGINEERING.md#first-swim-connection-result) failed to communicate while Windows detected the probe. The owner reported 2.9 V for the CN4 check. Continuity and jumper rechecks and the reset-held retry are pending. Protection remains unknown. [Published bypass research](STM8L_REVERSE_ENGINEERING.md#if-readout-protection-is-confirmed) covers a different STM8L part.

**2026-12-11.** [SW-010](EXPERIMENTS.md#sw-010--offline-waveform-comparison-for-test-2) found valid discovery framing and comparable bit timing. The operator observed no reaction. The working 1W remotes show much longer initial activity than the single 2W probe. Verify 2W discovery timing and motor discoverability before changing the probe. No RF commands were issued for Test 2.

**2026-12-11.** [HW-018](EXPERIMENTS.md#hw-018--independent-reception-of-one-c3-discovery) verified a single CRC-valid C3 discovery request on the corrected DevKit with motors connected. No reply observed. Both radios returned to RX. Next inspect the saved waveform offline and establish the motor discovery conditions. No further transmission authorized by Test 1.

**2026-12-11.** [HW-017](EXPERIMENTS.md#hw-017--devkit-startup-correction) flashed and verified the DevKit-only +45 kHz startup correction. No manual retune is needed after boot. The C3 was untouched. The next known-remote comparison can use both boards at their startup settings. Explicit frequency commands remain absolute.

**2026-12-11.** [HW-016](EXPERIMENTS.md#hw-016--fixed-45-khz-with-both-remotes) confirmed the DevKit at +45 kHz decoded all eight presses from both remotes, matching all 17 C3 frames. DevKit had no losses. C3 had two fragmented records and one queue drop between presses. Original tuning restored. For the next passive comparison request 868995000 Hz on this DevKit and keep the C3 at 868950000 Hz.

**2026-12-11.** [HW-015](EXPERIMENTS.md#hw-015--receive-frequency-sweep) verified DevKit reception from downstairs remote B at +30, +45 and +60 kHz. All eight valid frames matched the C3 byte for byte. Original tuning restored. Next repeat +45 kHz on both remotes with the C3 fixed before choosing a DevKit receive offset.

**2026-12-11.** [HW-014](EXPERIMENTS.md#hw-014--two-remotes-with-instrumented-devkit) recorded all eight remote activity clusters on both boards. The C3 decoded 25 CRC-valid frames across seven clusters. DevKit decoded none and counted no D21 transitions during the middle of any preamble despite sustained carrier. Keep using the C3 as the reference. Next test small DevKit receive frequency offsets with a known remote, keeping C3 tuning fixed. The DevKit cannot yet verify a transmission.

**2026-12-11.** [HW-013](EXPERIMENTS.md#hw-013--instrumented-devkit-receiver) flashed receive-only firmware with hardware edge counters and a timed carrier gate. Use the direct CP210x path with `iohc --baud 921600`. Background capture and restart passed. Repeat HW-012 with both remotes and compare timing, per-arm edges, queue losses and CRC-valid frames.

**2026-12-11.** [SW-009](EXPERIMENTS.md#sw-009--hw-012-pulse-comparison-and-capacity-replay) preserved all 23 C3 frames at DevKit buffer capacity. The DevKit saved only short fragments during the remote trials, including four windows without queue loss. Measure carrier gating and GDO0 edges before changing wiring or relying on this monitor.

**2026-12-11.** [HW-012](EXPERIMENTS.md#hw-012--simultaneous-downstairs-remote-comparison) found 23 CRC-valid frames on the C3 and none on the DevKit despite corresponding RF activity. DevKit dropped 42 blocks. Next diagnose the DevKit capture and UART paths and validate against one known remote before relying on it as an independent monitor.

The [firmware target checks](ARCHITECTURE.md#firmware-and-host) now name both the classic ESP32 and ESP32-C3 explicitly. The wiring and profile names are unchanged.

**2026-12-11.** [HW-011](EXPERIMENTS.md#hw-011--devkit-v1-flash-and-passive-bring-up) verified the DevKit flash, UART0, SPI, radio reset, RX and passive capture restart. Use the CP210x device interface path because COM5 collides with com0com. The [DevKit receiver](HARDWARE.md#second-receiver--esp32-devkit-v1) captured unidentified activity. Next verify a CRC-valid frame from a known remote.

**2026-12-11.** [HW-010](EXPERIMENTS.md#hw-010--sequential-upstairs-power-restoration) captured five minutes of sequential upstairs power restoration at 868.95 MHz with no decoded frames or sampled carrier assertions. Assume multiple motors are powered. Recording stopped in RX. Verify the outgoing waveform independently before further active motor trials.

**2026-12-11.** [HW-009](EXPERIMENTS.md#hw-009--passive-upstairs-power-restoration) recorded one reported off/on cycle with no movement, sound or decoded frames during 120 seconds at 868.95 MHz. Motor supply and identity remain unverified. Recording stopped and RX was confirmed.

**2026-12-11.** [HW-008](EXPERIMENTS.md#hw-008--three-channel-discovery-at-nominal-10-mw) returned three timeouts at nominal 10 mW. No motor address is known. COM4 is back in RX at 868.95 MHz. Check the transmitted frame independently and confirm whether the isolated motor can respond to discovery.

**2026-12-10.** Physical bring-up succeeded with the CC1101 connected. M1 USB and M2 SPI checks passed. Initial M3–M6 hardware trials captured and decoded local remote traffic. M7 now has local and reference group 1 DOWN, MY/STOP and wheel captures. The default firmware remains receive-only.

| Area | State |
| --- | --- |
| Research | Pinned primary documentation and code review in [RESOURCES.md](RESOURCES.md). Findings and contradictions are in [PROTOCOL.md](PROTOCOL.md). |
| Firmware | The DevKit and SuperMini receivers passed ESP-IDF v5.5.6 image checks. QEMU reached the application entry point on the earlier C3 build. Native CTest passed the mocked register, tuning, RSSI and RX-only bus checks. |
| Host | CLI installed on Python 3.10.7. 15 tests passed, including DevKit burst reconstruction, bench command validation, serial mock and capture lifecycle, immutable storage and export, synthetic pulse timing and 92 published packet examples. An off-air SDR replay matched five rtl_433 frames byte for byte and verified the decoder's handling of a long final high run. |
| Physical I/O and RF | ESP32-C3 enumerated on COM4 and accepted the verified flash. The CC1101 reported version `0x14` and RX state `0x0d`. Three 60-second background captures had no valid frames. The local Situo trial produced six strong RF clusters and 15 CRC-valid frames at 868.95 MHz. See [HW-001](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive). |
| Motor compatibility | The local and reference remotes sent valid frames. Reference A moved the downstairs blinds. After a local group 1 mode change, its DOWN payload matched the references and the upstairs blind stayed still. The operator clarified that the third rear LED from the left is marked mode 2 and that the remotes were originally in mode 2. Earlier RF trials recorded LED indications without confirming them against the printed legend. [HW-003](EXPERIMENTS.md#hw-003--group-1-mystop-and-wheel-comparison) · [HW-004](EXPERIMENTS.md#hw-004--same-remote-group-1-retest-after-a-mode-change) |

The most recent tests and reproduction details are in [EXPERIMENTS.md](EXPERIMENTS.md) and [TEST_PLAN.md](TEST_PLAN.md). Known limitations and verification questions are tracked in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) and [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

M8 has an opt-in USB bench discovery command and matching `iohc bench-discover` CLI action. The native suite exercises command parsing and the adapter through a fake SPI bus and simulated RMT captures. On 2026-12-11 the bench image was flashed to COM4. [HW-007](EXPERIMENTS.md#hw-007--single-upstairs-discovery-from-the-desk) timed out at approximately 10 m with no motor address. Diagnostic RX and capture recovered. The board remains in RX with the opt-in command available. The DevKit decoded the C3 discovery in HW-018. Absolute RF measurements, motor reply timing, enrollment and NVS reload remain unverified. [Bench build and command](BUILD.md#opt-in-discovery-bench) · [Offline validation](TEST_PLAN.md#offline-controller-validation)

## Next steps

1. Inspect the local Situo before changing enrollment. The operator reports two visibly damaged small PCB components and LED blinking when that area is touched. In the last button trial, only the wheel produced an indication (LED 4). Battery reinsertion had already failed to restore reliable group selection. With the battery removed, photograph the damaged area and identify the components and pads against an intact board of the same revision if available. [Current fault](EXPERIMENTS.md#hw-006--intermittent-control-response-on-the-exposed-situo-pcb)
2. The operator reports no spare remote paired to the affected blinds. Earlier sequential jogs could have been programming feedback, and current enrollment is unknown. A repaired original remote can test the existing association with an ordinary command. If the blind remains unresponsive, have an installer or electrician verify the supply at one affected motor before investigating enrollment on that motor. [Earlier symptoms](EXPERIMENTS.md#hist-001--intermittent-remote-behavior-before-loss-of-control) · [J4 io Protect troubleshooting table](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=44)
3. Repeat a power-on USB and SPI check at the start of the next bench session. If capture completeness matters, compare GDO0 against an independent logic or SDR trace.
4. Sweep the remotes on 868.25 and 869.85 MHz and look for attributable motor activity if further comparisons require it.
5. Confirm the target motor, its supply and the supported discovery procedure before another authorized attempt. Assume multiple motors are powered. The circuit layout and target motor supply are unverified. [First active trial upstairs](DEVELOPMENT_PLAN.md#first-active-trial-upstairs)
6. Keep the DevKit as an independent monitor. Focus development on C3 discovery reply handling and test channel selection offline before any further active work. [Controller bench checks](TEST_PLAN.md#offline-controller-validation)
