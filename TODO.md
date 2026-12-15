# TODO

## In progress

- [ ] Investigate intermittent unresponsive commands on individual C3 channels. The operator reports this can happen on any channel. For example, UP starts travel, STOP and subsequent commands can go unanswered, and control returns after the blind reaches its upper limit. Branch `feature/individual-command-reliability`. [Earlier individual-channel observations](docs/EXPERIMENTS.md#hw-100--multi-channel-python-panel-through-usb)
  - Start with a matched RF comparison on one blind. Record 10 consecutive **UP → STOP → DOWN → STOP** cycles with the original Somfy Situo, then 10 with the C3 on the same blind. Match starting position, transmitter placement and command intervals as closely as practical. Record the C3 interface used. Use the independent DevKit receiver and retain the original captures and timestamps.
  - Log each button press, C3 results, and physical response. If the blind becomes unresponsive, record any follow-up presses and when it responds again, including whether it reached a limit. Compare successful and failed actions for decoded command and payload, counter progression, authentication where applicable, copy count, repeat spacing and command-to-STOP timing.


## Open tasks

### C3 power saving with the web page reachable

Use `feature/power-savings` as the long-running integration branch from `develop`. Start new stages from it in separate worktrees and merge verified stages back into it. Name stage branches `feature/power-savings-<stage>` (for example, `feature/power-savings-build-profiles`) because Git cannot use `feature/power-savings` as both a branch and a branch-name directory. Merge the integrated feature into `develop` after verification.

- [ ] Verify the selected always-on profile at the installation location. Check HTTP after idle, AP reconnect, capture, wake-to-RF latency, and individual and CH6 STOP behavior. Compare USB data connected with power-only operation and use matched profiles to isolate CPU scaling and automatic light sleep if further diagnosis is needed. Record AP beacon and DTIM settings if available.

[Power-saving investigation and measurement plan](docs/DEVELOPMENT_PLAN.md#reachable-c3-power-saving)

## Known issues · separate follow-up

- [ ] Investigate intermittent CH6 STOP on a dedicated branch. Blind 3 missed STOP after UP in HW-101. Blind 1 missed STOP after DOWN in HW-103. The DevKit decoded and authenticated both STOP commands. Compare physical response to matched individual and group commands. [HW-101](docs/EXPERIMENTS.md#hw-101--first-ch6-group-up-and-stop) · [HW-103](docs/EXPERIMENTS.md#hw-103--ch6-two-second-up-and-down-checks)

## Deferred · optional features

- [ ] Verify recovery after access-point loss with the C3 continuously powered. Compare `WIFI_PS_MIN_MODEM` and `WIFI_PS_NONE` on the installation AP. Confirm uptime continuity, IPv4 recovery, and a fresh HTTP status response, and record reconnect timing. Branch `feature/c3-ap-reconnect`. [Modem-sleep bench results](docs/EXPERIMENTS.md#hw-110--minimum-wi-fi-modem-sleep-test-image) Minimum modem sleep recovered on the installation AP. The no-sleep comparison is deferred.
- [ ] Add **Hide channel**, guided **Unpair from blind**, or **Erase saved identity** if a channel management need comes up. The existing per-channel programming opener and PROG already support enrollment and removal. Preserve the ID, key and counter until removal is physically confirmed or a protected backup is made. Preserve the identity if the motor is unreachable or the result is uncertain, and require explicit confirmation before retrying PROG. [Enrollment recovery](docs/ONE_WAY_QA.md#q22-what-happens-to-a-motor-enrollment-if-we-erase-the-c3)
- [ ] Add favorite recall and save to the app if needed. Verify both on one authorized drive against the Situo capture before enabling them, and keep changes to the saved favorite explicit. [Situo control reference](docs/PROTOCOL.md#situo-control-reference-for-blind-5)
- [ ] Consider a shared CH6 RF identity only if a single group transmission is needed. It would occupy an additional control-point slot on each drive. [Somfy specifications](https://device.report/m/4d41c8c9b6a8a4d67d110869c2b4c610e5207e25cad78eabd552669ae9b2a316.pdf#page=19)
- [ ] Design network capture streaming if remote RF diagnostics are needed.

## Completed

### Controller enclosure

- [x] Design and print-fit the SuperMini and CC1101 enclosure. Branch `3D-enclosure-model`. Remove the rear lid latch and widen the four side latch pockets by 0.20 mm at each end before the print check. The operator accepted the result as [enclosure v1](enclosure/README.md#fit-and-assembly), with a slightly tight PCB fit and a lid that snaps together poorly.

### Firmware build provenance

- [x] Embed the source Git commit and tracked-working-tree dirty state at firmware build time. Keep the firmware version and ELF SHA-256. Report the full commit through USB `info` and HTTP diagnostics, and show a short commit with any dirty marker in the browser and Python desktop diagnostics. Report Git metadata as unavailable for builds outside a checkout, and verify that an incremental build after switching commits updates the reported revision. Branch `feature/firmware-git-provenance`. [HW-112](docs/EXPERIMENTS.md#hw-112--flashed-firmware-git-provenance)

### C3 system diagnostics

- [x] Show the running firmware build profile in browser and Python app diagnostics. Branch `feature/build-profile-diagnostics`.

- [x] Extend the browser Diagnostics panel and expose the same controller metrics over USB where practical. Show uptime and the last reset reason, including brownout and watchdog resets. [USB-open reset investigation](docs/EXPERIMENTS.md#hw-109--usb-open-causes-c3-tcp-connection-delay) Branch `feature/c3-system-diagnostics`. [HW-111](docs/EXPERIMENTS.md#hw-111--live-c3-system-diagnostics)
  - Show the active Wi-Fi power-save mode, Wi-Fi RSSI separately from CC1101 RSSI, time since the current connection started, disconnect count since boot, and the most recent disconnect reason.
  - Show current free heap and minimum free heap since boot to help investigate memory pressure over long runs.
  - Record the most recent command's firmware queue wait and RF send duration. Show browser request round-trip time for browser commands to help diagnose delayed STOP responses.
  - Refresh the metrics on demand. If the panel displays ticking uptime, advance it locally from the last firmware reading without adding background network requests.

### C3 power saving

- [x] Build, measure and document current consumption for `ps00` through `ps15` using a repeatable workload. Branch `feature/power-savings-testings`, based on `feature/power-savings`. Recorded minimum, average and maximum current at 5 V with USB disconnected, along with firmware revision and workload. AP beacon and DTIM settings were unknown. [HW-113](docs/EXPERIMENTS.md#hw-113--numbered-power-profile-current-measurements)

- [x] Prototype an opt-in controller mode that puts the CC1101 into IDLE, then tests SLEEP, when no capture or RF operation needs it. Keep HTTP discovery available from NVS and report the intended radio state. Wake and verify RX before channel access, transmission or capture. Measure wake-to-RF latency, verify that capture and queued STOP retain priority, and compare the savings with continuous RX. Branch `feature/c3-cc1101-standby`. Implementation integrated into `feature/power-savings`. Remaining measurements and live checks are tracked in the bench task.

- [x] Create distinct, named build profiles for the available power-saving levels. Make the selected level clear in build output and diagnostics so bench comparisons are repeatable and the savings options are easy to see. Retain `c3-supermini-usb-wifi-rx-tx` as the full-stack debug profile with continuous RX and TX. Production power profiles should use CC1101 IDLE or SLEEP between transmissions and omit continuous-RX variants. Branch `feature/power-savings-build-profiles`. Implementation integrated into `feature/power-savings`, including CPU frequency scaling, maximum Wi-Fi modem sleep and automatic light sleep.
  - Use `c3-supermini-usb-wifi-tx-ps00` as the full-power production baseline: Wi-Fi modem sleep off, CPU fixed at 160 MHz, and CC1101 in IDLE between transmissions.
  - Start power savings at `c3-supermini-usb-wifi-tx-ps01` and use `-ps01` through `-ps15` for the other production candidates. Spell out the Wi-Fi, CC1101 and CPU settings in the profile definition table. Treat the numbering as the provisional bench order and revisit it after measuring the candidates.

- [x] Benchmark opt-in `WIFI_PS_MIN_MODEM` against the existing `WIFI_PS_NONE` mode on the installation's access point. Preserve a documented source of entropy for new keys and identities. Keep the existing mode selectable and verify HTTP reachability after idle and AP reconnect, USB diagnostics, capture and STOP timing. Compare `WIFI_PS_MAX_MODEM` only if minimum mode leaves worthwhile savings on the table. Branch `feature/c3-wifi-min-modem`. Delivered as an opt-in feature. Idle current fell from 105 mA to about 42 mA and the browser STOP checks passed. AP reconnect is tracked above. [HW-110](docs/EXPERIMENTS.md#hw-110--minimum-wi-fi-modem-sleep-test-image)

### C3 control over Wi-Fi

- [x] Investigate intermittent TCP connection delays and timeouts before the C3 receives an HTTP request. Reproduce with read-only requests and collect TCP handshake timing, ARP state and access-point events. [HW-108](docs/EXPERIMENTS.md#hw-108--live-c3-usb-and-wi-fi-integration) Branch `feature/c3-wifi-connection-delays`. [HW-109](docs/EXPERIMENTS.md#hw-109--usb-open-causes-c3-tcp-connection-delay)
- [x] Verify request ordering from both interfaces, recovery from interrupted requests, coexistence with capture, and counter continuity after reboot. Branch `feature/c3-wifi-verification`. [HW-108](docs/EXPERIMENTS.md#hw-108--live-c3-usb-and-wi-fi-integration)
- [x] Match the USB diagnostic fields in the browser, show identity and transmission details per channel, and move Diagnostics below the control panel. Branch `feature/c3-browser-diagnostics-parity`. [HW-107](docs/EXPERIMENTS.md#hw-107--browser-and-usb-diagnostics-comparison)
- [x] Flash the C3 browser Diagnostics build and verify live channel readback. Branch `feature/c3-diagnostics-deployment`. [HW-106](docs/EXPERIMENTS.md#hw-106--live-browser-diagnostics)
- [x] Add a collapsible diagnostics panel below the browser channel selector, closed by default. Branch `feature/c3-browser-diagnostics`. [Verification](docs/STATUS.md#browser-controls)
- [x] Rename the browser slat controls to Tilt Up and Tilt Down with filled triangles. Make the UP and DOWN travel arrows more prominent. Branch `feature/c3-browser-direction-labels`. [HW-105](docs/EXPERIMENTS.md#hw-105--browser-direction-labels)
- [x] Install the C3 browser build with an application-only flash. Confirm the page loads over the LAN and discovery matches the existing USB identities and counters. Branch `feature/c3-browser-deployment`. [HW-104](docs/EXPERIMENTS.md#hw-104--c3-browser-deployment-and-read-only-lan-check)
- [x] Serve a basic browser control page from the C3 over HTTP. Provide UP, STOP, DOWN, CW and CCW controls for CH1–CH5 and CH6 All blinds. Use the local HTTP API and apply each CH6 action to all five enrolled channels. Branch `feature/c3-browser-controls`. [Verification](docs/STATUS.md#browser-controls)
- [x] Expose channel discovery, status, UP, DOWN, STOP and both tilt directions over HTTP. Keep PROG an explicit enrollment operation. Map an RF send result to transmission status and use the same enrolled C3 identities across interfaces. Branch `feature/c3-http-controls`. [Verification](docs/STATUS.md#http-control-api)
- [x] Add an opt-in `c3-supermini-usb-wifi-rx-tx` build profile with station-mode provisioning, an HTTP API for direct local Wi-Fi access and USB diagnostics. Keep the current build profiles selectable. Check binary size and preserve the NVS partition layout. Make identity generation use the active Wi-Fi entropy source while Wi-Fi runs. Verify that USB Wi-Fi status matches the live station connection. [ESP-IDF random number generation](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c3/api-reference/system/random.html) Branch `feature/c3-wifi-profile`. [Verification](docs/STATUS.md#verification)

[Current firmware boundaries and rationale](docs/ONE_WAY_QA.md#q19-can-the-c3-accept-commands-from-usb-and-a-future-http-interface)

### Firmware profiles

- [x] Rename the existing profiles to identify the board, host interface and RF capability. Make RF transmit support explicit in the build profile map. [Firmware profiles](docs/BUILD.md#firmware-profiles)
- [x] Remove legacy build arguments and USB profile names. Update the scripts and Python tools, reflash both USB boards with the current names, and verify C3 enrollment and counter continuity. [Verification](docs/STATUS.md#verification)

### Multiple blind channels and desktop panel

- [x] Add versioned per-channel storage. Map the existing blind 5 record directly to CH5 so its ID, key and last reserved counter carry over without a copy.
- [x] Enroll blind 1 on CH1 and verify CH1 and CH5 control independently with all blinds powered.
- [x] Enroll and verify CH2 and CH4 on blinds 2 and 4 with all blinds powered. [HW-097](docs/EXPERIMENTS.md#hw-097--enroll-the-remaining-c3-blind-channels)
- [x] Verify CH3 on blind 3 with a fresh identity and the standard firmware. Archive the previous identity. [HW-098](docs/EXPERIMENTS.md#hw-098--fresh-ch3-identity-restores-c3-control-of-blind-3)
- [x] Verify C3 unpairing and re-enrollment on blind 1 through its individual Situo channel with all blinds powered. Verify the Situo still works. [HW-095](docs/EXPERIMENTS.md#hw-095--ch1-unpair-and-re-enroll-with-the-same-c3-identity)
- [x] Verify that an enrolled C3 channel can open a J406 programming window for a different identity. [Standalone opener and CH2 cleanup](docs/EXPERIMENTS.md#hw-096--ch1-opens-j406-programming-for-ch2-add-and-removal)
- [x] Add and verify the multi-channel Python panel. [HW-100](docs/EXPERIMENTS.md#hw-100--multi-channel-python-panel-through-usb)
- [x] Add CH6 All blinds to the desktop panel. It sends through the existing CH1–CH5 identities, reports per-blind transmit results and cancels unsent moves when STOP is queued.

### Shared command service

- [x] Extract the shared one-way command service and verify the existing USB interface. Validate movement on all five channels, C3 programming and counter persistence before merge. [HW-099](docs/EXPERIMENTS.md#hw-099--shared-one-way-command-service-through-usb)
- [x] Give USB and HTTP a shared execution path that serializes access to the CC1101, RMT capture and the stored identity. Keep the existing USB commands and response format working with the Python tools. Branch `feature/c3-shared-command-execution`. [Dispatcher verification](docs/STATUS.md#shared-command-service)
