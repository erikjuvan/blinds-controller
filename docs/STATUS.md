# Current project status

**2026-12-12.** The C3 bench build supports explicit single-motor pairing with persistent local credentials and continuous reply decoding. Pairing-stage diagnostics record send outcomes, RX arming and gaps, CRC-valid candidates, and protocol acceptance. All three profiles built and passed symbol checks. Five native and 26 host tests passed, including a split reply, a lost chunk, a blocked follow-up, and confirmed enrollment in the radio mock. Bench ELF SHA-256 `895fa4b135b7fba634aeb5933484be3ce404a1e20dd38b0e39b0dd9f8119093f`. Flash and live validation of the new diagnostics are pending because the C3 USB interface was absent. Live enrollment has yet to be verified. See the [experiment log](EXPERIMENTS.md) and [pairing instructions](BUILD.md#single-motor-pairing).

**2026-12-12.** [HW-049](EXPERIMENTS.md#hw-049--addressed-pairing-timed-out-after-blind-5-replied) timed out after an independently verified discovery reply from isolated blind 5. C3 reported no pairing confirmation or saved enrollment. The pairing feature branch has offline-tested stage diagnostics awaiting a C3 flash and live verification.

**2026-12-12.** [HW-048](EXPERIMENTS.md#hw-048--verified-discovery-only-request-and-reply-from-blind-5) verified the C3 discovery request on the DevKit. Both receivers decoded the identical CRC-valid reply from blind 5 (A38F05). The C3 processed 56 partial callbacks with zero gaps. The discovery-only criterion for considering an isolated blind 5 pairing trial is met. No pairing was attempted.

**2026-12-12.** [HW-047](EXPERIMENTS.md#hw-047--on-device-decoding-across-partial-callbacks) verified on-device CRC decoding of a split Situo frame against independent DevKit bytes. The passive C3 counted five split frames with zero detected RX gaps. One report survived because the USB output buffer was overwritten. Fixed and flashed report draining and verified idle RX. Next run discovery only on isolated blind 5 with both boards recording.

**2026-12-12.** [HW-046](EXPERIMENTS.md#hw-046--passive-comparison-with-continuous-c3-rmt-reception) captured three byte-identical Situo frames on both boards. Real frames arrived after partial C3 callbacks without a gap. All three decoded from the final callback alone. A malformed status response caused a host timeout even though C3 idle RX was restored. Fixed and flashed the status response. A 75-second passive smoke test completed cleanly and restored idle RX. Cross-callback framing remains an offline-tested case.

**2026-12-12.** [HW-045](EXPERIMENTS.md#hw-045--continuous-c3-receiver-discovery-trial-preflight) verified continuous RMT chunk delivery on the C3 after one discovery-only request to isolated blind 5. The C3 processed 139 partial chunks with no detected gaps. Neither receiver decoded a reply and DevKit did not independently verify the request. Next use a known RF source to verify on-device decoding during partial reception before attempting enrollment.

**2026-12-12.** [HW-044](EXPERIMENTS.md#hw-044--traced-fixed-channel-discovery-after-tx) verified blind 5's same-channel discovery reply on both receivers. The C3 discarded two saturated RMT captures before decoding the reply in the third. The operator confirmed no second jog despite the decoded reply. Next retain decoding across saturated captures and verify with discovery before retrying enrollment.

**2026-12-12.** [HW-043](EXPERIMENTS.md#hw-043--passive-c3-pairing-receive-path) decoded two Situo UP presses using the C3 pairing GDO2 input. Both boards agreed on four frames. C3 had 98 zero-word arms of 147. Direct receive works while already listening. Investigate capture saturation and the post-TX receive handoff with discovery only before repeating pairing.

**2026-12-12.** [HW-042](EXPERIMENTS.md#hw-042--first-isolated-pairing-attempt) obtained a valid DevKit discovery reply about 30 ms after the request, while the C3 pairing receiver timed out before sending key initiation. No confirmation, saved enrollment or second jog reported. Fixed the USB result encoder length in the pairing worktree. Next verify the C3 pairing receive path before repeating.

**2026-12-12.** [HW-041](EXPERIMENTS.md#hw-041--pairing-firmware-passive-bring-up) flashed the C3 with the offline-validated single-motor pairing build on feature/single-motor-pairing. Passive reception passed. DevKit unchanged. Live pairing of isolated blind 5 (A38F05) remains pending.

**2026-12-11.** Offline replay of the saved HW-036 29 reply through the native controller accepted A38F05, rejected the same reply when a different target was selected, and generated a directed 31 in memory. All five existing native tests passed. The bench command remains discovery-only. Next develop offline checks for explicit single-motor enrollment. No pairing or motor movement verified.

**2026-12-11.** [HW-040](EXPERIMENTS.md#hw-040--recorded-short-prog-repeat-on-blind-5) reproduced the short group 5 PROG jog. Both receivers decoded 39 and 30 during the tap and a valid UP execute during the final control press. No blind response to either UP or UP+DOWN. Motor association remains unresolved.

**2026-12-11.** [HW-039](EXPERIMENTS.md#hw-039--verified-group-5-up-after-short-prog) decoded the group 5 UP execute and two companion frames on both boards. No motor movement or sound during the recorded press or earlier HW-038 UP trial.

**2026-12-11.** [HW-038](EXPERIMENTS.md#hw-038--operator-observed-short-prog-response) records an operator-only trial. Blind 5 jogged at final power-on, then again after a short Situo PROG press about 30 s later. No ESP discovery. A subsequent group 5 UP press caused no movement. Verify that UP sends a valid execute frame before any further programming.

**2026-12-11.** [HW-037](EXPERIMENTS.md#hw-037--same-channel-discovery-repeat) held both radios on the request channel after the blind 5 power-cut jog. An offline decoder override recovered the one CRC-valid request. Neither radio recorded a decoded reply. Both returned to RX. Operator reported a second jog after discovery despite no decoded motor reply.

**2026-12-11.** [HW-036](EXPERIMENTS.md#hw-036--blind-5-discovery-after-power-cut-jog) obtained the first CRC-valid motor discovery response. Isolated blind 5 jogged after the double cut, then node A38F05 replied with 29 to one C3 28. Operator confirmed one additional up/down jog after the discovery request. DevKit captured both packets on 868.95 MHz nominal. Both radios back in RX. Pairing and settings unchanged by the test.

**2026-12-11.** [HW-034](EXPERIMENTS.md#hw-034--blind-5-double-power-cut) recorded the isolated blind 5 double power cut. Operator confirmed a back-and-forth jog after the final switch to ON. Both ESPs detected background only. No reset command sent.

**2026-12-11.** [HW-033](EXPERIMENTS.md#hw-033--long-group-3-prog-hold) validated the same group 3 2E on both ESPs at 2.57 s into the RF sequence. Only repeating short 20 packets decoded around 7 to 8 s, with no measured LED timestamp. A later short RF sequence remains unattributed. Motor response unreported.

**2026-12-11.** [HW-032](EXPERIMENTS.md#hw-032--situo-prog-across-all-five-groups) observed 39, 30 and short 20 from all five group addresses on both boards. Only group 5 sent 2E in this run, about 2.50 s into its longer RF sequence. Earlier group 3 did the same. Operator reported one all-LED flash after group 5 release, then confirmed that an approximately three-second PROG hold lights the group indication on all five groups. A continued hold to approximately seven to eight seconds turns the LEDs off. Follow-up RF and motor response unverified.

**2026-12-11.** [Lost-remote review](DIAGNOSTICS.md#replacing-the-only-remote) confirmed a documented J4 io Protect reset and first-control commissioning path using a compatible handset. A settings-preserving replacement procedure exists in other Somfy guides. Exact applicability to 1210686B with a replacement Situo remains unverified. The German Protect guide specifies an already enrolled individual handset for full reset. The upstairs Situo association is unknown. The downstairs handset is unavailable and never operated an upstairs blind in prior tests. No hardware test.

**2026-12-11.** [HW-031](EXPERIMENTS.md#hw-031--close-range-situo-prog-repeat) produced a stronger signal and one byte-identical CRC-valid 39 on both boards. Partial 30 and 20 frames repeat the previous pattern. No 2E observed in this shorter burst. No LED indication, movement or sound reported.

**2026-12-11.** [HW-030](EXPERIMENTS.md#hw-030--situo-group-3-prog-hold) observed matching partial group 3 frames on both receivers after one PROG hold, including the short 20 and 2E payloads seen in the external J406 trace. Measured tails did not establish the final CRC byte. No jog reported, so the motor programming window remains unconfirmed.

**2026-12-11.** [PROG procedure review](DIAGNOSTICS.md#capturing-a-situo-prog-press) confirmed the separate opening and enrollment gestures in the Somfy guides. An upstairs-only jog test with downstairs powered requires a confirmed exclusive Situo group. Local associations remain unknown. No new RF test.

**2026-12-11.** [HW-029](EXPERIMENTS.md#hw-029--nearby-group-3-down-check) captured nearby RF on both receivers but no decoded DOWN packet. No blind moved or made a sound. HW-028 already established valid DOWN RF for group 3. Further ordinary repeats have limited diagnostic value. The next distinct check is to establish one motor's existing remote association or confirm a supported programming window.

**2026-12-11.** [HW-028](EXPERIMENTS.md#hw-028--repaired-situo-five-group-control-check) recorded five distinct Situo group sources. Groups 1 through 3 decoded DOWN execute frames, and groups 4 and 5 yielded only companion frames. The operator reported no movement or sound. Next verify one upstairs motor's supply and identify its individual isolator.

**2026-12-11.** [HW-027](EXPERIMENTS.md#hw-027--repaired-situo-front-control-reference) mapped valid one-way RF to UP, DOWN, MY/STOP and both wheel directions after the pull-up repair. The selector switched group locally without detected RF. The two measured groups use distinct source addresses. Blind response and PROG behavior remain unresolved.

**2026-12-11.** [HW-026](EXPERIMENTS.md#hw-026--situo-my-input-pull-up-repair) records the owner's repair of the original upstairs remote. A 1 MΩ pull-up brought the released MY input from 0 V to 2.7 V, matching the other inputs. The owner reports normal button operation. HW-027 subsequently confirmed RF output.

**2026-12-11.** [HW-025](EXPERIMENTS.md#hw-025--single-presses-on-the-upstairs-situo) detected no carrier or frames at 868.95 MHz from single UP, MY/STOP and DOWN presses in separate loss-free recordings. The earlier mixed test captured wheel-like traffic. Both tests preceded the pull-up repair.

**2026-12-11.** [HW-024](EXPERIMENTS.md#hw-024--upstairs-situo-rf-with-silent-leds) recorded 12 CRC-valid one-way frames from the original upstairs remote despite the LEDs going quiet after the first UP press. Late bursts match earlier wheel captures. No definite UP or DOWN frame identified. Next record one control per capture.

**2026-12-11.** [Offline 1W comparison](PROTOCOL.md#one-way-programming-evidence-from-the-j406-trace) found no 2E or matching short 20 among 206 recorded remote frames. The external J406 example has a counter gap and no button label. Owner recalls only the original Situo upstairs. Seek a labeled trace on isolated equipment before assigning PROG semantics. No radio access.

**2026-12-11.** [Somfy discovery review](PROTOCOL.md#j406-discovery-conditions-after-hw-023) found different search procedures for existing and unassociated equipment. No verified J406-specific timeout. Operator confirmed no movement or sound in HW-023. Check prior two-way hub enrollment and the original upstairs remote before further probes. No hardware accessed during review.

**2026-12-11.** [HW-023](EXPERIMENTS.md#hw-023--corrected-rotating-discovery) verified one CRC-valid request on the DevKit, 305 C3 blocks from 285 of 286 alternate-channel visits and successful RX recovery. No reply captured. Both boards idle in RX. Review motor discoverability and remaining listening gaps before further authorized testing.

**2026-12-11.** [HW-022](EXPERIMENTS.md#hw-022--passive-rotating-capture-and-restart) flashed the corrected C3 bench image on COM4. Three passive scans recorded 905 blocks across 855 of 858 visits, missing only the last visit of each scan. Normal capture restarted with 440 blocks. Idle in RX at 868.95 MHz. No transmission. A separately authorized probe would test actual TX-to-RX turnaround and reply capture.

**2026-12-11.** [HW-021](EXPERIMENTS.md#hw-021--first-rotating-discovery) sent one discovery with motors powered. DevKit confirmed the request and captured no same-channel reply. C3 saved zero alternate-channel blocks and failed recorder cleanup. Reset restored passive reception on all three channels. [SW-012](EXPERIMENTS.md#sw-012--scan-recorder-recovery) fixes cleanup and shortens rotating capture blocks offline. The operator confirmed no movement or sound.

**2026-12-11.** [HW-020](EXPERIMENTS.md#hw-020--passive-c3-reference-remote-check) verified remote A on the flashed C3 bench build. All three UP presses decoded with nine valid frames and no losses. Capture stopped at 868.95 MHz in RX. This check preceded HW-021.

**2026-12-11.** [HW-019](EXPERIMENTS.md#hw-019--c3-scan-firmware-flash-and-passive-checks) verified the [SW-011](EXPERIMENTS.md#sw-011--recorded-multi-channel-discovery-offline-only) bench image on COM4, passive tuning and background recording on all three channels. Capture stopped in RX at 868.95 MHz nominal. No probe sent. Next verify known-source reception, then measure [scan](BUILD.md#recorded-discovery-scan) coverage under separate authorization. DevKit firmware is unchanged.

**2026-12-11.** [SW-011](EXPERIMENTS.md#sw-011--recorded-multi-channel-discovery-offline-only) added an opt-in [C3 discovery scan](BUILD.md#recorded-discovery-scan) and optional independent DevKit recording. Offline checks passed. The board still runs HW-007 and lacks the scan command. Next verify passive reception and the new image after an authorized flash, then measure reply coverage under a separate test authorization. DevKit firmware is unchanged.

**2026-12-11.** [Discovery source review](PROTOCOL.md#j406-discovery-evidence-after-hw-018) found same-channel-only listening leaves two likely reply channels unobserved, with no confirmed pairing window. Next develop offline checks and split-channel reception before considering another authorized trial. The separate [Situo photo review](STM8L_REVERSE_ENGINEERING.md#photo-evidence-and-pad-map) identifies STM8L151C8U6 and a labeled SWIM1 pad. The [STVP read attempt](STM8L_REVERSE_ENGINEERING.md#first-swim-connection-result) reached the chip after the isolation board was removed and reported readout protection. No dump was obtained. The [R8 pull-up repair](STM8L_REVERSE_ENGINEERING.md#r8-pull-up-repair) restored the released MCU input from 0 V to 2.7 V and the owner reports normal button operation. C1's role remains unknown. [Published bypass research](STM8L_REVERSE_ENGINEERING.md#if-readout-protection-is-confirmed) covers a different STM8L part.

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
| Host | CLI installed on Python 3.10.7. 25 tests passed, including recorded discovery, DevKit burst reconstruction, bench command validation, serial mock and capture lifecycle, immutable storage and export, synthetic pulse timing and 92 published packet examples. An off-air SDR replay matched five rtl_433 frames byte for byte and verified the decoder's handling of a long final high run. |
| Physical I/O and RF | ESP32-C3 enumerated on COM4 and accepted the verified flash. The CC1101 reported version `0x14` and RX state `0x0d`. Three 60-second background captures had no valid frames. The local Situo trial produced six strong RF clusters and 15 CRC-valid frames at 868.95 MHz. See [HW-001](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive). |
| Motor compatibility | The local and reference remotes sent valid frames. Reference A moved the downstairs blinds. After a local group 1 mode change, its DOWN payload matched the references and the upstairs blind stayed still. The operator clarified that the third rear LED from the left is marked mode 2 and that the remotes were originally in mode 2. Earlier RF trials recorded LED indications without confirming them against the printed legend. [HW-003](EXPERIMENTS.md#hw-003--group-1-mystop-and-wheel-comparison) · [HW-004](EXPERIMENTS.md#hw-004--same-remote-group-1-retest-after-a-mode-change) |

The most recent tests and reproduction details are in [EXPERIMENTS.md](EXPERIMENTS.md) and [TEST_PLAN.md](TEST_PLAN.md). Known limitations and verification questions are tracked in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) and [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

M8 has an opt-in USB bench discovery command and matching `iohc bench-discover` CLI action. The native suite exercises command parsing and the adapter through a fake SPI bus and simulated RMT captures. On 2026-12-11 the bench image was flashed to COM4. [HW-007](EXPERIMENTS.md#hw-007--single-upstairs-discovery-from-the-desk) timed out at approximately 10 m with no motor address. Diagnostic RX and capture recovered. The board remains in RX with the opt-in command available. The DevKit decoded the C3 discovery in HW-018. Absolute RF measurements, motor reply timing, enrollment and NVS reload remain unverified. [Bench build and command](BUILD.md#opt-in-discovery-bench) · [Offline validation](TEST_PLAN.md#offline-controller-validation)

## Next steps

1. Use the repaired Situo for passive comparison of normal button responses and RF frames. Check motor response separately when the installation is available for a normal control test. [Repair result](STM8L_REVERSE_ENGINEERING.md#r8-pull-up-repair)
2. The operator reports no spare remote paired to the affected blinds. Earlier sequential jogs could have been programming feedback, and current enrollment is unknown. A repaired original remote can test the existing association with an ordinary command. If the blind remains unresponsive, have an installer or electrician verify the supply at one affected motor before investigating enrollment on that motor. [Earlier symptoms](EXPERIMENTS.md#hist-001--intermittent-remote-behavior-before-loss-of-control) · [J4 io Protect troubleshooting table](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=44)
3. Repeat a power-on USB and SPI check at the start of the next bench session. If capture completeness matters, compare GDO0 against an independent logic or SDR trace.
4. Sweep the remotes on 868.25 and 869.85 MHz and look for attributable motor activity if further comparisons require it.
5. Confirm the target motor, its supply and the supported discovery procedure before another authorized attempt. Assume multiple motors are powered. The circuit layout and target motor supply are unverified. [First active trial upstairs](DEVELOPMENT_PLAN.md#first-active-trial-upstairs)
6. Keep the DevKit as an independent monitor. Focus development on C3 discovery reply handling and test channel selection offline before any further active work. [Controller bench checks](TEST_PLAN.md#offline-controller-validation)
