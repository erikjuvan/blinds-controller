# Current project status

## First prerelease

`v0.1.0` is the first tagged source release and matches the firmware and Python package versions. It includes passive capture and decoding and the one-way C3 controller over USB and local Wi-Fi. The [intermittent blind response issue](#intermittent-blind-response) remains open.

Release preparation passed all eight native suites and 47 Python tests, including the desktop panel tests under Xvfb.

The installed C3 runs the tagged `ps12` image from clean commit `8f3e4a5`. An application-only flash preserved all five IDs, keys and counters. USB and LAN verification confirmed the image, the browser page and radio standby. Physical blind response was outside the deployment check. [Deployment record](EXPERIMENTS.md#hw-119--deploy-v010-to-the-c3)

The DevKit receiver also runs clean release commit `8f3e4a5` as `devkit-usb-rx`. USB confirmed the firmware and tuning at 868994934 Hz. A passive capture started and stopped, then the radio returned to idle RX. [DevKit deployment record](EXPERIMENTS.md#hw-120--deploy-v010-to-the-devkit-receiver)

## Verified baseline

The original Situo controls all five upstairs blinds on their matching groups. [HW-086](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller) established a second controller for blind 5. The operator confirmed UP and STOP from the C3 before and after a C3 reboot and confirmed that the Situo still worked. The DevKit verified the C3 source `51039D` and the advance from sequences 9/10 to 11/12 across the reboot. There was no factory reset or motor power interruption during this enrollment. The channel upgrade retained that identity as CH5. CH1 and CH5 now independently control their matching blinds with all five drives powered. [Upgrade and reboot](EXPERIMENTS.md#hw-093--c3-channel-upgrade-preserves-blind-5-control) · [Two-channel selectivity](EXPERIMENTS.md#hw-094--two-c3-channels-with-all-blinds-powered)

| Blind | Working Situo group and RF source | Independent C3 |
| --- | --- | --- |
| 1 | 1 · `C439BE` | CH1 · `47B1A5` · UP/STOP, unpair and re-enrollment verified |
| 2 | 2 · `C439BF` | CH2 · `59D0FB` · UP/STOP verified |
| 3 | 3 · `C439C0` | CH3 · `689A9D` · UP/STOP verified on the standard firmware |
| 4 | 4 · `C439C1` | CH4 · `52F807` · UP/STOP verified |
| 5 | 5 · `C439C2` | CH5 · `51039D` · UP and STOP verified before and after C3 reboot |

The Situo sources are handset identities, and `A38F05` is blind 5's separately observed two-way motor address. One-way commands in the working trial went to broadcast `00003F`. The motor's acceptance of each enrolled identity determines which blind acts. Its full controller list, travel limits, calibration, physical position and persistence through a motor power cycle were outside the trial. The C3's own identity, generated key and last reserved counter are stored in its NVS. Preserve that record on upgrades. [Motor and controller state](ARCHITECTURE.md#one-way-controller)

The short-preamble first trial and the long-preamble command check before enrollment both produced no movement. The long-preamble image plus a fresh enrollment then worked. The capture confirms the difference in preamble and the successful outcome. It leaves open whether the longer preamble, enrollment timing or both accounted for the difference. [Side-by-side comparison](EXPERIMENTS.md#what-changed-between-the-two-one-way-attempts)

All five individual C3 channels now have verified UP and STOP with all drives powered. The panel supports CH6 group control, with intermittent STOP documented below. Favorite, position feedback and two-way enrollment are open. C3 tilt is supported by the bench build and was outside this channel trial.

The [Situo control reference](PROTOCOL.md#situo-control-reference-for-blind-5) maps the original handset gestures to blind 5 motion and the captured RF payloads.

## Shared command service

The one-way operations now use a transport-independent service. USB still invokes it on the application task. All three profiles built and passed symbol checks. Seven native suites passed with and without UndefinedBehaviorSanitizer, and 26 host tests passed. The application-only C3 flash preserved all five identities. Live checks verified movement on each matching blind, adding and removing a controller through the C3 opener, and counter persistence on reboot. [Command service architecture](ARCHITECTURE.md#one-way-controller) · [Hardware regression](EXPERIMENTS.md#hw-099--shared-one-way-command-service-through-usb)

The application-task dispatcher routes USB one-way commands and status and provides a bounded queue for the future HTTP adapter. The native queue checks cover ordering, capture conflicts and shared counters. After the application-only flash, the operator reported that all five blinds responded through the Python panel. A subsequent C3 reboot preserved all five IDs, keys and counters. The first live HTTP status checks are recorded below. [Running firmware](HANDOFF.md#what-to-connect) · [C3 identity snapshot](C3_IDENTITIES.md)

## Desktop panel

The desktop panel on `develop` provides explicit CH1–CH5 selection, per-channel diagnostics and a separate programming setup tab. All 34 host tests passed under Xvfb, including button routing, channel locking, queued STOP and programming confirmation. A passive panel check read the correct identity and counter on each channel. During HW-100, the operator confirmed that CH2 and CH4 each raised and stopped only their matching blind through the panel. The DevKit decoded all four commands. In the subsequent manual test, CH2 was intermittently responsive and CH3 initially did not respond. Both then passed an instrumented retest without handset use during the pass. The original misses were not recorded and their cause remains open. [Desktop panel commands](BUILD.md#python-desktop-panel) · [Hardware check](EXPERIMENTS.md#hw-100--multi-channel-python-panel-through-usb)

## Intermittent blind response

Periods of unresponsiveness during individual and CH6 control are tracked as one [known issue](../TODO.md#known-issue). The underlying cause remains unresolved.

Blind 3 reproduced the individual C3 STOP failure through the browser. UP started travel. The independent DevKit decoded all four authenticated copies of the first STOP about 1.64 s later, and the operator observed continued travel. The Situo needed repeated presses for its final baseline STOP, and later moved and stopped the blind while C3 commands were being ignored. C3 UP and STOP worked after a page reload and channel refresh. The documented recovery has no established cause. The C3 counter advanced throughout, and the monitor verified all 28 C3 commands. Reception and acceptance at the drive remain open. [HW-117](EXPERIMENTS.md#hw-117--matched-situo-and-c3-stop-on-blind-3)

The CH3 failure recurred and persisted through repeated page reloads and channel refreshes. The browser reported full transmission for UP and DOWN, and the DevKit decoded authenticated copies of both. Blind 1 still responded to the C3, and the Situo worked on blind 3. The failure is specific to the C3-to-blind-3 path in this test. Later C3 commands worked intermittently during the same run. After recording ended, the operator reported full response on all five blinds with the C3 at its original position. Read-only diagnostics showed uninterrupted uptime and zero Wi-Fi disconnects. [HW-118](EXPERIMENTS.md#hw-118--ch3-failure-persists-through-browser-refresh)

## CH6 group control

CH6 is available on `develop`. It reuses CH1–CH5 and reports each RF transmit result. The host suite has 40 tests, including group routing, partial failures and STOP cancellation. Blind 3 missed group STOP after UP in HW-101. In HW-103 all five stopped after UP, and blind 1 continued to its lower limit in the DOWN pass. In both misses, the DevKit decoded and authenticated the expected STOP. The cause remains open. [Desktop panel commands](BUILD.md#python-desktop-panel) · [Two-second retest](EXPERIMENTS.md#hw-103--ch6-two-second-up-and-down-checks)

## HTTP control API

The opt-in C3 Wi-Fi build lists saved identities for CH1–CH5 and serves UP, DOWN, STOP and both tilt directions over HTTP. USB and HTTP use the same dispatcher, identities and counters. Discovery reads local storage, and the movement reply reports the transmit outcome and diagnostic RX recovery. Enrollment uses the existing explicit USB operation. [Endpoint usage](BUILD.md#http-channel-status)

All four firmware profiles passed the ESP-IDF v5.5.6 image checks. The C3 controller partition layouts match. Eight native suites passed with and without UndefinedBehaviorSanitizer, and 42 Python tests passed. Firmware verification at that stage was offline. The later browser deployment and live integration checks are recorded below. [Test plan](TEST_PLAN.md#one-way-controller-regression-checks)

## Browser controls

The opt-in Wi-Fi profile serves the controls at the C3's LAN address. CH1–CH5 select individual identities. CH6 sends the same action to each channel with a saved identity. STOP cancels unsent movement in the current group batch and sends STOP to the original target after the pending request finishes. [Browser controls](BUILD.md#browser-controls)

The Wi-Fi and USB transmit profiles passed ELF and partition checks. The unconfigured Wi-Fi image is 894,928 bytes and leaves 153,648 bytes in the application partition. Eight native suites passed with and without UndefinedBehaviorSanitizer, and 42 Python tests passed. Headless Chrome exercised the page at desktop and mobile widths against a local HTTP stub. It verified all five actions, CH6 ordering, queued STOP, a missing identity and partial failures. Chrome repeated a POST after a dropped command connection, keeping its request ID. The native firmware test verified that a duplicate ID does not submit a second command. [Test plan](TEST_PLAN.md#one-way-controller-regression-checks)

An application-only flash installed the browser build. Chrome loaded and refreshed the page at `http://192.168.64.103/`, and LAN discovery matched all five USB identities and counters. All saved keys and counters survived the flash. USB Wi-Fi status reported `connecting` while the page was reachable. This was a read-only deployment check. [HW-104](EXPERIMENTS.md#hw-104--c3-browser-deployment-and-read-only-lan-check)

The deployed page now labels the slat actions Tilt Up and Tilt Down and uses heavier travel arrows. Browser routing passed against a local stub, and live LAN discovery and USB identity readback passed after the app-only flash. [HW-105](EXPERIMENTS.md#hw-105--browser-direction-labels)

The latest Wi-Fi build adds a Diagnostics panel below the channel selector. It opens on demand and shows the saved source IDs and last reserved counters for CH1–CH5. Desktop and mobile Chrome checks against a local stub verified default collapse, toggling without requests, refresh and counter updates from transmission replies. The configured firmware built under ESP-IDF v5.5.6 and contains the verified page. The application-only flash preserved all five saved identities and counters. Chrome verified the toggle and live channel records after the flash. [HW-106](EXPERIMENTS.md#hw-106--live-browser-diagnostics) [Browser controls](BUILD.md#browser-controls)

Diagnostics now sits below the control panel. It shows the selected channel's source, counter and latest browser transmission, with a row per channel in CH6. Shared radio, capture, RSSI and firmware fields match the USB diagnostics. Both C3 controller images passed their checks, and all eight native suites passed with and without UndefinedBehaviorSanitizer. Live Chrome and USB checks verified the panel and passive capture updates after the app-only flash. [HW-107](EXPERIMENTS.md#hw-107--browser-and-usb-diagnostics-comparison)

The live C3 integration trial passed on CH5. USB and HTTP tilts used consecutive counters in both overlap orders. A client disconnect and retry kept one authenticated RF command for the original request. Active capture rejected HTTP transmission, and the next request worked after capture stopped. CH5 kept its identity, key and counter through reboot. One TCP connection stalled before the timed ordering trial and another timed out before the interrupted-request trial. The live comparison used captured RF as evidence. Physical response was outside the measured outcomes. [HW-108](EXPERIMENTS.md#hw-108--live-c3-usb-and-wi-fi-integration)

The HW-108 TCP connection delay was reproduced on Linux each time the old USB transport opened the C3. The host now clears DTR and RTS together on the Espressif native USB port. Six reopen cycles preserved C3 uptime, and all 15 HTTP connections completed in under 19 ms. The onboard firmware remained the HW-107 build. [HW-109](EXPERIMENTS.md#hw-109--usb-open-causes-c3-tcp-connection-delay)

Minimum Wi-Fi modem sleep is available as an opt-in Wi-Fi build option. The bench C3 is running with the option enabled. USB confirmed the active mode and all five identities, keys and counters. LAN readback confirmed the browser and channel status. The operator measured about 42 mA at idle, down from 105 mA, and reported no perceptible change in browser or API response after 30 seconds idle. The operator confirmed normal CH5 and CH6 STOP behavior, and the DevKit decoded the corresponding RF commands. AP reconnect with the C3 continuously powered subsequently passed in minimum modem sleep mode. The comparison with no sleep remains open. The bench record includes the observed response and on-air timings. [HW-110](EXPERIMENTS.md#hw-110--minimum-wi-fi-modem-sleep-test-image)

The browser Diagnostics panel and USB CLI expose system uptime, reset reason, Wi-Fi association and disconnect history, current and minimum free heap, and the most recent controller command timing. The browser also shows its request round-trip time per channel. Live passive checks verified both interfaces and the installed firmware. Native and browser fixtures exercised the command timing and failure fields. [HW-111](EXPERIMENTS.md#hw-111--live-c3-system-diagnostics)

The firmware reports its build-time Git commit and tracked-tree dirty state through USB and HTTP. The browser and Python desktop Diagnostics show the short revision. Incremental builds followed the checked-out commit, and live readback matched the flashed image. [HW-112](EXPERIMENTS.md#hw-112--flashed-firmware-git-provenance)

## Controller enclosure

The operator accepted the printed [SuperMini and CC1101 enclosure v1](../enclosure/README.md) for the current setup. The PCBs fit slightly tight, and the lid and base do not snap together cleanly. CAD checks verified latch engagement and opening clearance, and both parts generated Cura toolpaths with supports disabled. Keep PCB insertion clearance and latch fit as the first items to revisit if a new revision is needed.

## CC1101 standby pilot

The numbered production matrix now exposes all 16 profiles, with CC1101 standby, CPU frequency scaling, Wi-Fi modem sleep and automatic light sleep selected per profile. The initial four fixed-clock images built with ESP-IDF 5.5.6 and passed profile and partition checks. The deployment baseline is the `ps12` production profile. [Build options](BUILD.md#c3-wi-fi-station)

The Wi-Fi controller has opt-in IDLE and SLEEP builds. Continuous RX remains the default. Both live standby images passed USB and Wi-Fi diagnostics, passive capture wake into RX and return to their selected state, and an idle HTTP check after 30 seconds. Five-channel records stayed intact; captures reported zero drops and rearm errors. The operator reported about 35 mA average in IDLE and 27.5 mA with no web requests in SLEEP, with 30 mA average during heavy use. A brief blind-control hiccup was reported during the SLEEP measurement, but its connection/interface and relation to standby are unconfirmed. Wake-to-RF behavior still needs a live check. [HW-116](EXPERIMENTS.md#hw-116--cc1101-standby-pilot)

The integrated implementation passed eight native suites and 46 host tests. Offline checks on the existing `ps00`–`ps15` images verified profile settings, embedded profile identifiers and matching partition tables. The bench current measurements are complete for all 16 profiles at 5 V with USB disconnected. The default always-on production profile is `ps12`, measured at 5.4 mA average idle versus 88 mA for `ps00`. Use `ps06` as the minimum-modem-sleep fallback if installation-site HTTP performance requires it. The power-profile deployment trial used `ps12` from `f140dc647af0`. The application-only flash preserved all five IDs, keys and counters, and the USB and LAN ELF hashes match the rebuilt image. LAN diagnostics confirmed maximum modem sleep and CC1101 IDLE. The operator reported that the controller reconnected after an AP outage and that all commands, including STOP, worked. Reconnect time and STOP latency were unmeasured. The operator also confirmed that the page opened quickly after idle and controls worked. These qualitative checks close the deployment acceptance for the default profile. HTTP latency, wake-to-RF timing and USB-connected current were outside the final spot checks. [Current measurement record](EXPERIMENTS.md#hw-113--numbered-power-profile-current-measurements) · [Bench plan](DEVELOPMENT_PLAN.md#reachable-c3-power-saving)

The browser and Python desktop Diagnostics panels show the full running firmware build profile alongside Git revision and the ELF hash. USB and HTTP use the same compiled profile name. The operator confirmed the label in both interfaces on the installed `ps12` controller. [Firmware diagnostics](BUILD.md#flashed-firmware-revision)

The Python desktop Diagnostics tab also reads uptime and the last reset reason over USB on connect and refresh. The installed `ps12` controller reported `Power on`, and the displayed uptime advanced on refresh. All 47 host tests passed under Xvfb, including fallback when older firmware rejects the diagnostics request. The live check used read-only requests without inducing any reset. [Desktop diagnostics](BUILD.md#python-desktop-panel)

## Verification

The C3 Wi-Fi profile has menuconfig station credentials, reconnect handling and USB diagnostics. Both C3 controller images passed ELF checks and their partition tables match byte for byte. The configured Wi-Fi image is 879,248 bytes and leaves 169,328 bytes in the application partition. Seven native suites and all 42 Python tests passed. [Build and verification commands](BUILD.md#c3-wi-fi-station)

The local `GET /api/status?channel=1` endpoint serves channels 1–5 without an HTTP token. All five responses matched USB both during passive capture and after a C3 reboot. Invalid channels and POST were rejected. The application-only flash and the reboot preserved all five IDs, keys and counters. [Endpoint usage](BUILD.md#http-channel-status)

The earlier token-protected image served HTTP while USB `wifi-status` reported `connecting`. In the direct LAN build, USB reported `online` with the correct IPv4 address after both the flash and a separate reboot. The cause of the earlier discrepancy remains unconfirmed. Recovery from a dropped access-point link while the C3 stays powered remains to be tested. [Running firmware](HANDOFF.md#what-to-connect)

The three USB profiles are `devkit-usb-rx`, `c3-supermini-usb-rx` and `c3-supermini-usb-rx-tx`. All three built and passed ELF checks for the reported profile, transport, pins and controller isolation. The partition tables match the previous builds. The build script accepts only these names, and all 41 Python host tests passed. [Firmware profiles](BUILD.md#firmware-profiles)

Both boards were flashed application-only and reported the expected image hashes. The Python panel read all five C3 channels, and their IDs, keys and counters matched the pre-flash readback. Both radios passed passive capture start and stop and returned to idle RX. On the DevKit, opening directly at 921600 sometimes timed out. The host now opens at 115200, waits 0.5 seconds and switches to 921600 on the same connection. Three fresh connections passed the passive check. [Running firmware](HANDOFF.md#what-to-connect) · [C3 identity snapshot](C3_IDENTITIES.md)

The channel build passed all three ESP-IDF profiles and firmware symbol checks. All six native tests passed with and without UndefinedBehaviorSanitizer, including the mock NVS test for legacy CH5 continuity, separate counters, duplicate-address rejection, failed commits and exhaustion. All 26 host tests passed.

The post-HW-086 audit built all three ESP-IDF 5.5.6 profiles and passed the ELF checks for architecture, pins, transport and bench feature isolation. All five native CTest suites passed in clean builds with and without UndefinedBehaviorSanitizer. The Python suite passed 26 tests. Passive status queries confirmed both connected boards in RX with capture inactive. The built C3 bench ELF matched the running image. The newly built DevKit ELF differs from the installed monitor image, which was retained and verified through USB.

Offline replay of HW-086 reproduced the saved decode exactly from 670 capture blocks. It recovered 37 CRC-valid frames, including 31 from the C3 and six from the Situo. The replay verified C3 enrollment traffic and the UP/STOP sequence progression through 12. The motor behavior comes from the operator's physical observations in HW-086. No RF transmit command, motor power change or flash was performed during this audit. [Test coverage](TEST_PLAN.md#one-way-controller-regression-checks) · [Running firmware details](HANDOFF.md#what-to-connect)

## Experiment history

**2026-12-14.** [HW-103](EXPERIMENTS.md#hw-103--ch6-two-second-up-and-down-checks) verified CH6 UP and STOP on all five blinds. All five descended in the DOWN pass, and blind 1 reached its lower limit despite an authenticated STOP at the monitor. The remaining four stopped.

**2026-12-14.** [HW-102](EXPERIMENTS.md#hw-102--individual-ch3-down-and-stop-at-five-seconds) verified single-channel CH3 DOWN and STOP about five seconds apart. This leaves the cause of the earlier group STOP miss open.

**2026-12-14.** [HW-101](EXPERIMENTS.md#hw-101--first-ch6-group-up-and-stop) verified CH6 UP motion on all five blinds. CH3 missed or did not act on STOP despite valid RF at the DevKit. The other four stopped.

**2026-12-14.** [HW-100](EXPERIMENTS.md#hw-100--multi-channel-python-panel-through-usb) verified channel selection, UP and STOP through the Python panel on CH2 and CH4, with all five drives powered.

**2026-12-14.** [HW-099](EXPERIMENTS.md#hw-099--shared-one-way-command-service-through-usb) verified the refactored USB path for all five channels with all blinds powered. A temporary CH2 association on blind 1 was removed and the matching-only control was restored. All five counters survived reboot.

**2026-12-14.** [HW-098](EXPERIMENTS.md#hw-098--fresh-ch3-identity-restores-c3-control-of-blind-3) confirmed ordinary Situo channel 3 control from the C3 location. A fresh C3 CH3 identity enrolled and controlled only blind 3. The original identity was archived, and the fresh one passed UP/STOP after restoring the standard firmware. All five matching C3 channels are verified across the bench trials.

**2026-12-13 to 2026-12-14.** [HW-097](EXPERIMENTS.md#hw-097--enroll-the-remaining-c3-blind-channels) verified C3 CH2 and CH4 with all drives powered. Two attempts at CH3 enrollment did not produce confirmed C3 control despite valid RF at the DevKit. The operator restored Situo channel 3 and separately verified channel 4 could be added and removed on blind 3. CH3 is the remaining C3 enrollment gap.

**2026-12-13.** [HW-096](EXPERIMENTS.md#hw-096--ch1-opens-j406-programming-for-ch2-add-and-removal) verified that CH1 can open blind 1's programming window with an authenticated `0x2E` burst. CH2 gained and lost control through two CH1-opened windows while all blinds were powered. CH1 and the Situo still worked. CH2's saved identity was retained for future enrollment on blind 2.

**2026-12-13.** [HW-095](EXPERIMENTS.md#hw-095--ch1-unpair-and-re-enroll-with-the-same-c3-identity) verified that the same CH1 PROG gesture removed and re-added the C3 identity in separate Situo-opened windows. The restored C3 controlled blind 1 after reboot, and the Situo still worked.

**2026-12-13.** [HW-094](EXPERIMENTS.md#hw-094--two-c3-channels-with-all-blinds-powered) independently controlled blinds 1 and 5 on CH1 and CH5 with all blinds powered. [HW-093](EXPERIMENTS.md#hw-093--c3-channel-upgrade-preserves-blind-5-control) confirmed the existing blind 5 identity survived the upgrade and reboot without re-enrollment.

**2026-12-13.** [HW-092](EXPERIMENTS.md#hw-092--situo-up-and-down-change-tilt-before-travel) verified the ordinary UP, MY/STOP and DOWN RF sequence on blind 5. The operator saw the slats go horizontal before rising and tilt toward vertical before descending. The recorded travel commands used the shorter Execute payloads, and no separate wheel Execute decoded.

**2026-12-13.** [HW-091](EXPERIMENTS.md#hw-091--situo-wheel-direction-and-blind-5-slat-motion) tied a wheel turn toward the top of the upright Situo to `CC A2` and slats opening. Turning toward the bottom produced three separate `CD 2E` closing steps and opposite slat movement. The operator reported no change in blind height.

**2026-12-13.** [HW-090](EXPERIMENTS.md#hw-090--situo-favorite-save-and-recall-on-blind-5) confirmed a new favorite on blind 5 using the Situo. The long MY hold added a roughly 250 ms cadence of `0x20` updates to the short-tap sequence. Both receivers reconstructed the same 24 distinct counters and low-CRC prefixes during the hold. DIY replay and the exact write trigger remain unverified.

**2026-12-13.** [HW-089](EXPERIMENTS.md#hw-089--situo-mystop-while-moving-and-stationary) found the same CRC-valid Execute payload for a channel 5 MY/STOP tap that stopped a moving blind and a MY tap that initiated motion from rest. The reported reversal and fully lowered endpoint could not be tied to the original favorite. A later DOWN from a different sender was also recorded.

**2026-12-13.** [HW-088](EXPERIMENTS.md#hw-088--powered-blind-5-jog-during-a-captured-situo-prog-hold) reproduced the command order, copy counts and `0x2E` timing of the unpowered PROG capture with blind 5 powered. The operator reported a jog and LED blink during one roughly three-second hold. Both boards recovered 34 matching partial frames. The capture establishes a reference for the working gesture and leaves the exact trigger frame unresolved.

**2026-12-13.** [HW-087](EXPERIMENTS.md#hw-087--situo-channel-5-prog-with-motors-off) recorded a channel 5 PROG hold with all blinds off. Both receivers decoded the same complete `0x39` and recovered 34 matching prefixes, including four `0x2E` copies about 2.5 seconds after the first packet. The capture establishes handset traffic and leaves the powered motor's programming trigger unresolved.

**2026-12-13.** [HW-085](EXPERIMENTS.md#hw-085--one-way-c3-enrollment-trial-on-blind-5) installed the [one-way C3 bench prototype](BUILD.md#one-way-controller-bench) and verified its programming, UP and STOP frames on air. Blind 5 did not move on the C3 commands and still responded to the Situo. The captured handset lead-in was substantially longer than the C3's. This attempt did not confirm enrollment.

**2026-12-13.** [HW-084](EXPERIMENTS.md#hw-084--blind-5-recovered-on-situo-group-4-and-transferred-to-group-5) records blind 5's recovery on temporary group 4 and transfer to group 5. The operator confirmed that group 5 works and group 4 no longer moves blind 5. This completed recovery of ordinary Situo control.

**2026-12-13.** [HW-083](EXPERIMENTS.md#hw-083--blind-1-recovered-on-situo-group-5-and-transferred-to-group-1) records the operator-reported recovery of blind 1 on group 5 and transfer to group 1. Both receivers decoded ordinary group 1 commands. The latest reported handset mappings are blinds 1–4 on their matching groups.

**2026-12-13.** [HW-082](EXPERIMENTS.md#hw-082--blind-2-recovered-on-situo-group-5-and-transferred-to-group-2) records blind 2's confirmed normal control on group 5 after the double cut and the operator-reported completion of the transfer to group 2. Both receivers decoded ordinary group 2 traffic and a later group 5 programming frame. The latest reported handset mappings are blind 2 to group 2, blind 3 to group 3, and blind 4 to group 4.

**2026-12-13.** [HW-081](EXPERIMENTS.md#hw-081--blind-3-moved-from-situo-group-5-to-group-3) records the successful transfer of blind 3 to Situo group 3 and removal from group 5, as confirmed by the operator. Both receivers decoded a group 3 programming frame and later ordinary commands. The current confirmed mappings are blind 3 to group 3 and blind 4 to group 4.

**2026-12-13.** [HW-080](EXPERIMENTS.md#hw-080--situo-group-5-restored-ordinary-control-of-blind-3) records the initial recovery of ordinary control of blind 3 on Situo group 5, as confirmed by the operator. Both receivers decoded ordinary group 5 traffic. The programming exchange was unresolved in the capture.

**2026-12-13.** [HW-079](EXPERIMENTS.md#hw-079--situo-group-3-captured-without-recovery-of-blind-3-control) recorded normal group 3 traffic on both receivers and one `0x30` programming frame in the first window. The operator reported a jog but no response to ordinary group 3 buttons. The timing of the jog and the reported PROG press relative to the captured frames remains unresolved. Blind 3's individual radio address remains unknown.

**2026-12-13.** [HW-078](EXPERIMENTS.md#hw-078--blind-4-moved-from-situo-group-5-to-group-4) records the operator's successful transfer of blind 4 to group 4 on the original Situo and removal from group 5.

**2026-12-13.** [HW-077](EXPERIMENTS.md#hw-077--ordinary-group-5-commands-verified-with-blind-4-moving) captured CRC-valid commands from Situo group 5 while the operator confirmed blind 4 moved down, stopped, moved up and stopped. The captured source was the handset's group address `C439C2`. No frame sourced from the motor decoded on 868.95 MHz. This provides a working one-way reference.

**2026-12-13.** [HW-076](EXPERIMENTS.md#hw-076--original-situo-group-5-recovered-ordinary-control-of-blind-4) is the first reported recovery of ordinary operation. The operator double-cut blind 4, saw it jog, selected group 5 on the original Situo and pressed PROG. The blind jogged again and then responded to normal commands on group 5. No RF capture accompanied the operation. Other group assignments and blind 4's radio address remain unknown.

**2026-12-13.** [HW-075](EXPERIMENTS.md#hw-075--observed-position-repeat-of-blind-4-double-cut-discovery) repeated the isolated blind 4 double interruption and five-second discovery timing. The operator watched the blind descend about 30 cm after final ON, ending about 60–70 cm below the top. The C3 timed out on 868.95 MHz and the DevKit saved no blocks on 869.85 MHz. Both boards returned to idle RX, and the relay reported ON.

**2026-12-13.** [HW-074](EXPERIMENTS.md#hw-074--blind-4-discovery-after-the-full-double-interruption) followed the full blind 4 double interruption with one discovery probe 5 seconds after final ON. Neither receiver decoded a reply on 868.95 or 869.85 MHz. The operator observed that the blind was farther down afterward, with the movement timing unknown. Blind 4's address remains unknown. Both boards returned to idle RX, and the relay reported ON.

**2026-12-13.** [HW-073](EXPERIMENTS.md#hw-073--blind-4-jogged-after-the-full-double-interruption) records the operator's blind 4 double interruption. Starting fully raised, the blind descended about 20–30 cm and then jogged. HW-072's ordinary off/on produced no reported movement. There was no bench RF probe during HW-073. The relay reported ON afterward.

**2026-12-13.** [HW-072](EXPERIMENTS.md#hw-072--blind-4-discovery-after-a-measured-ordinary-offon) completed one ordinary blind 4 relay cut, with OFF and ON acknowledged 2.136 s apart. The discovery probe followed 5 seconds later. Neither receiver decoded a reply. Both boards returned to idle RX, and the relay reported ON.

**2026-12-13.** [HW-071](EXPERIMENTS.md#hw-071--blind-4-discovery-after-an-ordinary-power-restoration) restored power to isolated blind 4 using the relay, already OFF at preflight, and issued one discovery probe 5 seconds after ON acknowledgment. Neither board decoded a reply. Both boards returned to idle RX, and the relay reported ON. The operator confirmed the relay served blind 4 only for this run.

**2026-12-13.** The [blind 5 review](DIAGNOSTICS.md#reassessing-blind-5-after-hw-070) counted six key initiations across 16 Linux pairing attempts with stage logs, with no accepted key challenge. The recommended next step is to establish blind 5's commissioning state with Somfy equipment, then compare the prototype with a reference controller if the independent-controller work continues.

**2026-12-13.** [HW-070](EXPERIMENTS.md#hw-070--directed-discovery-confirmation-verified-on-air) independently verified the directed `0x2C` on 869.85 MHz. The C3 sent `0x31` after the 1.5-second confirmation timeout. Neither receiver decoded `0x2D` or `0x3C` on that channel. No enrollment was confirmed or saved. The series stopped after the first attempt met the `0x2C` criterion.

**2026-12-13.** [HW-069](EXPERIMENTS.md#hw-069--split-channel-confirmation-trials-stopped-at-discovery) ran three split-channel pairing attempts with the new confirmation option. All three stopped at discovery. Neither board decoded a reply on 869.85 MHz, so the C3 did not send `0x2C`. No enrollment was confirmed or saved. Both boards returned to idle RX, and the relay reported ON.

**2026-12-12.** [HW-068](EXPERIMENTS.md#hw-068--optional-discovery-confirmation-firmware-and-passive-bring-up) added and flashed an opt-in `0x2C` confirmation step before key initiation. Both C3 profiles built, five native and 26 host tests passed, and the flashed C3 passed passive checks with NVS preserved.

**2026-12-12.** [HW-067](EXPERIMENTS.md#hw-067--key-challenge-monitored-on-both-observed-reply-channels) ran five pairing attempts with the C3 listening on 869.85 MHz and the DevKit monitoring 868.95 MHz. Three reached `0x31`, with no `0x3C` decoded on either channel. One other attempt produced `0x29` on 868.95 MHz while the C3 was listening on 869.85 MHz. All five timed out without confirmation or saved enrollment.

**2026-12-12.** [HW-066](EXPERIMENTS.md#hw-066--split-channel-pairing-reached-key-initiation-on-86985-mhz) verified that the C3 can accept blind 5's `0x29` on the alternate channel and send the directed `0x31` there. The DevKit independently decoded both frames on 869.85 MHz. The exchange stopped while waiting for `0x3C`, with no confirmation or saved enrollment. The two verified key initiations on 868.95 and 869.85 MHz used identical frame bytes.

**2026-12-12.** [HW-065](EXPERIMENTS.md#hw-065--first-split-channel-pairing-attempt) ran one authorized attempt using the new reply-channel option. The C3 sent discovery on 868.95 MHz and armed RX on 869.85 MHz after 1.443 ms. The DevKit monitored 869.85 MHz as well. Neither receiver decoded a reply and no enrollment was confirmed or saved.

**2026-12-12.** [HW-064](EXPERIMENTS.md#hw-064--alternate-pairing-reply-channel-firmware-and-passive-bring-up) added and flashed an explicit pairing reply channel. With the C3 tuned to 868.95 MHz, the new option can listen for discovery on 869.85 MHz and continue pairing there. Both C3 profiles built and passed symbol checks. Five native and 26 host tests passed. The updated C3 passed passive bring-up with NVS preserved.

**2026-12-12.** [HW-063](EXPERIMENTS.md#hw-063--pairing-discovery-reply-captured-on-the-alternate-channel) ran three pairing attempts with the C3 fixed at 868.95 MHz and the DevKit monitoring 869.85 MHz. All ended in discovery. The DevKit verified a blind 5 `0x29` addressed to the C3 at 869.85 MHz in the third attempt. The C3 did not send `0x31` in the series, so challenge-channel behavior remains untested. Both boards returned to idle RX and the relay reported ON.

**2026-12-12.** [HW-062](EXPERIMENTS.md#hw-062--pairing-sent-the-directed-key-initiation-and-timed-out) accepted blind 5's `0x29` during an authorized pairing attempt. The DevKit independently decoded the directed `0x31` on nominal 868.95 MHz. Neither board decoded the expected `0x3C` key challenge on that channel. The pairing timed out without confirmation or saved enrollment. Both boards returned to idle RX, and the relay reported ON.

**2026-12-12.** [HW-061](EXPERIMENTS.md#hw-061--ten-repeats-of-split-channel-discovery) repeated HW-058 ten times. The DevKit decoded three blind 5 replies on 869.85 MHz, the C3 decoded two on 868.95 MHz, and five trials had no decoded reply. All five replies were CRC-valid and addressed to the C3. The probe timing and tuning were fixed. There was no coverage at 868.25 MHz. Both boards returned to idle RX, and the relay reported ON.

**2026-12-12.** [HW-060](EXPERIMENTS.md#hw-060--alternate-channel-discovery-after-a-20-second-delay) repeated the alternate-channel discovery comparison with a 20-second delay after final power-on. Neither board decoded a reply on 869.85 MHz. The operator reported one jog. Both radios returned to idle RX at their original tuning, and the relay reported ON.

**2026-12-12.** [HW-059](EXPERIMENTS.md#hw-059--both-receivers-listening-on-the-alternate-channel) verified that the C3 can transmit discovery on 868.95 MHz and switch its diagnostic receiver to 869.85 MHz. The DevKit also listened on the alternate channel. Neither board decoded a reply on this attempt. The operator reported only the power-on jog. Both radios returned to idle RX at their original tuning, and the relay reported ON.

**2026-12-12.** [HW-058](EXPERIMENTS.md#hw-058--blind-5-discovery-reply-on-the-alternate-channel) recorded a CRC-valid blind 5 discovery reply on nominal 869.85 MHz, addressed to the C3 after its 868.95 MHz probe. The C3 listened on 868.95 MHz and timed out. The operator observed only the power-on jog. Both radios returned to idle RX at their original tuning, and the relay reported ON. HW-053 previously verified a same-channel reply. A fixed reply channel and the cause of the HW-049 pairing stall are still unestablished.

**2026-12-12.** [HW-057](EXPERIMENTS.md#hw-057--linux-close-range-timed-discovery) ran one authorized discovery with both receivers approximately 2–3 m from isolated blind 5. The operator reported one jog. The C3 timed out and neither radio decoded a CRC-valid request or reply. The DevKit's first burst shared 287 contiguous bits with the known HW-056 request capture. Both boards returned to idle RX and the relay reported ON.

**2026-12-12.** [HW-056](EXPERIMENTS.md#hw-056--linux-timed-discovery-at-the-windows-bench-placement) ran one authorized discovery on isolated blind 5 at the unchanged Windows bench placement. The DevKit verified the outgoing `0x28`, neither radio decoded a reply, and the C3 timed out. The operator reported one jog. Both radios returned to idle RX with capture inactive, and the relay reported ON.

**2026-12-12.** [HW-055](EXPERIMENTS.md#hw-055--linux-blind-5-passive-preflight-blocked-at-host-access) completed the passive Linux preflight after reboot and resuming with per-command approval. Both boards reported the expected profiles, tuning and idle RX with capture inactive. The relay reported ON. Opening the DevKit at 115200 for the boot output, then switching to 921600 without closing the port, recovered the initial UART timeouts. All 26 host tests passed before reboot.

**2026-12-12.** All 26 host tests, CLI port enumeration, synthetic capture decoding and mocked relay sequences from both starting states passed on Ubuntu under WSL. Actual USB communication and firmware builds were not exercised on Linux. The existing firmware can be used from a Linux host, with Linux device paths for both receivers. The local timed trial helpers still reference earlier Windows capture paths. The handoff describes moving both boards to one laptop and starting with a close-range discovery baseline. [Linux bench handoff](HANDOFF.md)

**2026-12-12.** [SW-013](EXPERIMENTS.md#sw-013--offline-check-of-the-first-directed-pairing-frame) replayed the actual HW-049 reply through the native controller. It accepted the expected motor and built the upstream-matching directed `0x31` with an independently checked CRC. Five native tests passed. No local `0x31` has been verified on air. The upstream J406 log reports a different follow-up frequency, and the pinned discovery flow can also send a directed confirm before key initiation. These are comparison points once a monitored run reaches the first follow-up.

**2026-12-12.** [HW-054](EXPERIMENTS.md#hw-054--relay-timed-pairing-stopped-at-discovery) ran one pairing attempt 5.000 s after the relay's final ON acknowledgment. The DevKit verified the outgoing discovery request matches HW-053, and neither receiver decoded a reply. The C3 timed out in discovery before any follow-up, with complete diagnostics and no confirmed or saved enrollment. Both boards returned to idle RX and the relay reported ON. The HW-049 stall remains unresolved. The next suggested experiment is a separately authorized discovery-only baseline with simultaneous SDR coverage of the three candidate channels near blind 5. An SX1276 running Home IO Control is a candidate reference controller. [Radio alternatives](RESOURCES.md#radio-alternatives-after-hw-054)

**2026-12-12.** [HW-053](EXPERIMENTS.md#hw-053--relay-timed-discovery-reply-from-blind-5) verified a CRC-valid request and reply from isolated blind 5 after the relay sequence. The host issued the discovery-only command 5.016 s after the final ON acknowledgment. The DevKit decoded both frames, and the C3 decoded the identical reply with zero detected RX gaps. Both boards returned to idle RX, and the relay reported ON. No enrollment attempted.

**2026-12-12.** [HW-052](EXPERIMENTS.md#hw-052--passive-blind-5-wi-fi-relay-trial) ran one Wi-Fi relay power sequence with only blind 5 powered per the operator. All four state changes were acknowledged and a separate status read confirmed reported ON. The motor jog was unobserved. Neither receiver decoded a frame during the passive capture, and both returned to idle RX. [Bench relay notes](BUILD.md#blind-5-wi-fi-bench-relay)

**2026-12-12.** [HW-051](EXPERIMENTS.md#hw-051--second-instrumented-blind-5-attempt) repeated pairing once on isolated blind 5. The DevKit verified the same `0x28` seen in HW-049 and HW-050. Neither board decoded a reply. The C3 timed out in discovery with zero valid candidates, no confirmation or saved enrollment, and complete diagnostics. Both boards returned to idle RX. Pause pairing and consider a separately authorized discovery-only baseline after a fresh jog. The earlier HW-049 receive or follow-up stall remains unresolved.

**2026-12-12.** [HW-050](EXPERIMENTS.md#hw-050--pairing-diagnostics-bring-up-and-isolated-blind-5-trial) verified the SuperMini on COM4 and flashed the rebuilt `55a1097` pairing diagnostics application with NVS preserved. Running bench ELF SHA-256 `40442a6c80624734689e3c7a04cc1fdfa50d432619288f51ec3332e3f634186b`. Five native and 26 host tests passed, and all profile artifacts passed symbol checks. One authorized blind 5 pairing attempt timed out at discovery. The DevKit verified the outgoing request, and neither receiver decoded a valid reply. The C3 did not reach a follow-up stage and reported no confirmation or saved enrollment. Both boards returned to idle RX. A future authorized trial needs a monitor-confirmed reply to resolve the HW-049 stall. [Pairing instructions](BUILD.md#single-motor-pairing)

**2026-12-12.** [HW-049](EXPERIMENTS.md#hw-049--addressed-pairing-timed-out-after-blind-5-replied) timed out after an independently verified discovery reply from isolated blind 5. C3 reported no pairing confirmation or saved enrollment. The stage diagnostics were added after this trial.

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

The first opt-in USB discovery run timed out at approximately 10 m and diagnostic RX recovered. Later trials found blind 5's address. The two-way and one-way outcomes are recorded separately above. [First discovery trial](EXPERIMENTS.md#hw-007--single-upstairs-discovery-from-the-desk) · [Offline validation](TEST_PLAN.md#offline-controller-validation)

## Next steps

The C3 and CC1101 bench setup drew about 525 mW at baseline and 210 mW at idle with minimum Wi-Fi modem sleep. The operator observed normal individual and group STOP behavior. Minimum modem sleep recovered its IPv4 address and HTTP after installation AP loss with continuous C3 uptime. The no-sleep comparison image is built and its AP test remains open. [Power measurements](EXPERIMENTS.md#hw-110--minimum-wi-fi-modem-sleep-test-image) · [AP recovery](EXPERIMENTS.md#hw-115--minimum-modem-sleep-recovers-after-access-point-loss)

The [intermittent response investigation](../TODO.md#known-issue) is paused. Resume with a fresh assessment and new measurements covering any affected individual channel and CH6.
