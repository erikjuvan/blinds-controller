# Experiments

## SW-001 — Native driver and RX-only bus contract

**Date:** 2026-12-01. **Environment:** Windows, MSVC 19.31 and CMake 4.1.2. **Method:** Build and run the CTest project in `tests/native` with the fake bus and 26/27 MHz configuration inputs. **Result:** 1/1 passed. The fake bus accepted only SRES, SIDLE and SRX, verified access to configuration and status registers, detected readback mismatch and exercised state, part and bus failures. An initial MSYS CMake invocation mixed native and MSYS paths. The working MSVC build found two explicit address-narrowing casts to add before the final pass.

## SW-002 — Host byte fixtures, pulse recovery and file integrity

**Date:** 2026-12-01. **Environment:** Windows, Python 3.10.7 and pySerial 3.5. **Method:** `python -m unittest discover -s host/tests -v` and `iohc summarize captures/examples/synthetic.jsonl`. **Result:** 10/10 tests passed. The exact upstream CSV blobs contain 24 Somfy first-capture frames, 52 Somfy up/down captures and 16 Velux frames. The CSV stores the command column in decimal. The test originally interpreted it as hexadecimal and was corrected to match the published bytes. The synthetic timing example gave one CRC-valid 2W frame. Serial exchange and capture shutdown were tested with fakes.

## SW-003 — ESP32-C3 cross-build and emulated boot

**Date:** 2026-12-01. **Environment:** ESP-IDF v5.5.6, RISC-V GCC 14.2.0, Windows. **Method:** Build and create an ESP32-C3 image with the bootloader, partition table and app. Boot the merged image in Espressif QEMU `9.2.2 esp_develop_9.2.2_20260417`, with GDB stopped at reset. Set a hardware breakpoint at `app_main` and continue. **Result:** GDB stopped in `app_main` from the FreeRTOS main task. The emulator does not model USB and there is no attached CC1101. Hardware acceptance remains pending.

The final firmware rebuild produced a 204,048-byte `iohc_rx.bin`, with 81% of the application partition free. esptool 4.14.0 validated the image checksum and embedded hash. The file SHA-256 for this build was `5dd1444a4dc36e7b2d1d493231a7d83c5c01e55c6ea4aa68cb8860f4878090ba`. This hash identifies the specific built image.

## SW-004 — Real off-air pulse replay

**Date:** 2026-12-01. **Input:** `g001_868.9M_300k.cu8`, unsigned 8-bit interleaved I/Q at 300 kS/s from the [rtl_433 issue #3403 attachment](https://github.com/user-attachments/files/23535541/Somfy.zip). The input file SHA-256 is `eb115105594a059d9dc899f30d2d18b571177a8d6ae8847fb7060154e36bff10`. The archive SHA-256 is `cedd3f66a9555e6a4ecb486db9ec85e4e1d0f15d4e74752545dd321aab37c661`. The archive remains available from the original author.

**Method:** Windows, Python 3.10.7 and the official [rtl_433 25.12 release](https://github.com/merbanan/rtl_433/releases/tag/25.12), source commit `ea7d504877df751a202432d47dbb0c425ab0a93c`. With the host package installed, extract the named CU8 file and run the [comparison script](../scripts/check_offair_capture.py) from the repository root.

```text
python scripts/check_offair_capture.py PATH_TO/g001_868.9M_300k.cu8 --rtl-433 PATH_TO/rtl_433
```

The script selects decoder 189, enables its byte dump with `189:vv`, and uses `-Y level=-27 -Y minmax` from the [source issue](https://github.com/merbanan/rtl_433/issues/3403). It feeds the FSK high/low durations from rtl_433's pulse export into the toolkit as 2 MHz run words, with the same 120-symbol block limit as the firmware. It compares all valid frames in order, including both CRC bytes.

**Result:** rtl_433 produced five CRC-valid 1W frames. Initially the toolkit found their sync markers but recovered zero frames. Each recoverable copy had a 297–880 µs high run that spanned the final UART stop bit and, for two frames, the final data bits. Treating every overlong run as an immediate break discarded the final CRC byte. With the fix, the toolkit recovered all five frames byte for byte with zero CRC-invalid candidates. The trailing copies in these pulse dumps ended before a high run was available and remained incomplete. The regression test also checks that a long high within the frame or a wrong CRC cannot complete a candidate. All 11 host tests passed and the host wheel built successfully.

**Scope:** Both decoders used rtl_433's SDR pulse demodulation. This is a check of the toolkit's run-to-frame decoding on measured timings. The CC1101, RMT capture timeout, and the project's remote and motors still require a bench capture.

## SW-005 — Offline two-way controller exchange

**Date:** 2026-12-10. **Environment:** Windows, MSVC 19.31, Python 3.10.7 and ESP-IDF v5.5.6. **Method:** Build and run the [native controller validation](TEST_PLAN.md#offline-controller-validation) and existing host suite. **Result:** 2/2 CTests and 11/11 Python tests passed. The controller used synthetic motor replies and fixed AES test vectors. Public J406 logs established the reference discovery and key-init headers. The host decoder calculated the CRC bytes independently because the logs omit them. Packing/unpacking and RMT edge timing were exercised in memory. The connected board stayed untouched, with no flash, RF transmission, enrollment or motion trial. [J406 reference](https://github.com/laberning/home_io_control/issues/19)

The default and opt-in ESP-IDF builds passed. The initial opt-in declaration inside the main component was skipped by ESP-IDF's early dependency scan. Selecting the controller explicitly in the top-level component list compiled its frame, exchange, AES and NVS sources. The receiver application has no controller entry point.

## SW-006 — CC1101 transmit and reply simulation

**Date:** 2026-12-10. **Environment:** Windows, MSVC 19.31, ESP-IDF v5.5.6 and Python 3.10.7. **Method:** Build the native project and run CTest, plus the existing Python suite. The fake SPI bus simulated RX, TX, CCA rejection and IDLE failure. The harness recovered outgoing commands from the generated RMT waveforms and generated reply captures with valid, corrupted and unrelated frames. **Result:** 3/3 CTests and 11/11 Python tests passed. The transport sent only discovery in the discovery-only case, completed directed enrollment in simulation, authenticated a movement exchange, retuned once before receiving a reply and attempted reset after simulated IDLE failure. No ESP32 was flashed and no hardware was operated.

The default and opt-in ESP-IDF builds passed. The opt-in archive contains both `radio.c` and `radio_esp.c`. Neither receiver ELF links the controller radio entry points.

## SW-007 — USB bench discovery command

**Date:** 2026-12-10. **Method:** Build the native and host tests, and cross-build the default and opt-in firmware with ESP-IDF v5.5.6. **Result:** 4/4 CTests and 13/13 Python tests passed. The native parser rejects malformed commands and missing PA arguments. The mocked host verifies one explicit request and checks that invalid input never opens a serial port. No hardware was connected to the tests. The command's pin handoff, diagnostic RX restoration and response to a physical motor remain unverified. [Bench validation](TEST_PLAN.md#offline-controller-validation)

Both firmware builds passed. ELF symbol inspection confirmed that the parser and discovery adapter are linked only into the opt-in image. The default receive-only image is 204,064 bytes and the opt-in bench image is 220,688 bytes.

## SW-008 — Shared SuperMini and DevKit builds

2026-12-11, Windows, ESP-IDF v5.5.6. Added the SDK manifest's Xtensa GCC esp-14.2.0_20260121 to the C3-only installation. The existing PowerShell profile omitted the new compiler path, so the profile script checks the SDK installation when needed. Three simultaneous clean builds slowed the host and were interrupted. Resumed each generated Ninja build individually with four jobs and reran the DevKit profile through the script. See [build instructions](BUILD.md#firmware-profiles).

All three application images passed esptool checksum and validation hash checks. Sizes in bytes were 208000 (devkit-rx), 204192 (supermini-rx) and 220816 (supermini-bench). The profile checker verified target architecture, pin defaults, console, tick rate, capture and transport symbols, and discovery linkage only on supermini-bench. CMake rejected esp32 with IOHC_BUILD_CONTROLLER enabled. Native CTest passed 4/4 and Python unittest passed 14/14, including a simulated burst split across four serial records.

No flash or radio commands were issued. Actual UART throughput, carrier threshold, RMT start and end timing, and capture reliability remain unverified. Run the [receiver acceptance checks](TEST_PLAN.md#board-profiles-and-second-receiver) next.

## HW-001 — Board bring-up and local Situo receive

**Date:** 2026-12-10, 16:10–16:15 UTC. Windows detected native USB Serial/JTAG on COM4 (VID 0x303a, PID 0x1001). The connected Tenstar K93 ESP32-C3 reported chip revision v0.4 and 4 MB embedded flash. The 26 MHz CC1101 module was wired by the operator according to [HARDWARE.md](HARDWARE.md#wiring). esptool 4.14.0 flashed and verified the app, bootloader and partition table. Firmware v0.1.0, firmware source `5ab614c`, running ELF SHA-256 `ee21ef7cdcb4a17f144ee157c9392904aae07d80d7e89b27a72499856ec2d4da`. App image checksum matches SW-003. The initial `info` request timed out before flashing. After flashing, the firmware reported both capture and radio ready.

**SPI:** PARTNUM `0x00`, VERSION `0x14`, MARCSTATE `0x0d`. The register dump matched the expected frequency word, modem, deviation, and GDO/packet settings. The CLI radio reset returned to RX with the same chip ID and profile. At 868.95 MHz nominal the programmed settings were 868,950,104 Hz, 2-FSK, 38,383 symbols/s, 19,043 Hz deviation and 270,833 Hz bandwidth.

**Background:** Requested no remote activity during each 60-second run. The RSSI values are uncalibrated CC1101 estimates sampled by the task, and carrier is the concurrently sampled GDO2 input.

| Nominal frequency | Captured blocks | RSSI min / median / max (dBm) | Carrier-high samples | CRC-valid |
| --- | ---: | --- | ---: | ---: |
| 868.95 MHz | 8,605 | −111.5 / −103 / −96.5 | 0 | 0 |
| 868.25 MHz | 8,660 | −112.5 / −103 / −95.5 | 0 | 0 |
| 869.85 MHz | 8,630 | −110.5 / −103 / −96.5 | 0 | 0 |

**Local remote:** The receiver returned to 868.95 MHz nominal for a separate 65-second session. Group 1 and roughly 1 m were requested. The operator reported about six short DOWN presses, normal LED flashes and no observed blind movement. The capture showed six clusters of carrier-high samples above −85 dBm, separated by 2.2–2.6 s. Cluster peaks were −69 to −61.5 dBm. The toolkit decoded 15 distinct CRC-valid 27-byte one-way frames from one source, with 2–3 frames in each cluster. Commands were `0x00` (8) and `0x20` (7). Replaying the same data with measured long-high completion disabled yielded zero valid frames. All four sessions ended normally with zero reported queue drops, no gaps between received blocks, and zero RMT rearm errors.

**Interpretation:** Native USB, SPI readback/reset, GDO0 capture, GDO2 activity and live decoding worked with this configuration. The local remote sent structurally valid frames during the test. The motor’s enrollment, command acceptance and state remain open, along with matched working-reference results and independently measured capture completeness.

**Data:** Unmodified JSONL recordings, register readback, summaries and derived frames are kept locally in `captures/local/20261210T161026Z_bench/`. Original file SHA-256 values:

| File | SHA-256 |
| --- | --- |
| `background_868950000.jsonl` | `fb0f5ed31a725f6addaa3601d699d736080e50f7e1e2f5e2066c001c6869f09c` |
| `background_868250000.jsonl` | `af1aeff386290f4af052b43325f8c92b7ad96b10f8cf4e0299fbdd1388e9d09b` |
| `background_869850000.jsonl` | `d0aae747ceb947bc61e2644aff6a7bfb2ecabf8a1eb51f1d017d841ec7995395` |
| `local_down_868950000.jsonl` | `bcd7341da1e4e56c6a8b5134415346a59796804b1774a777dbdbc68bdde8c883` |

## HW-002 — Channel 1 DOWN comparison with downstairs remotes

On 2026-12-10, 16:24–16:27 UTC, the receiver on COM4 stayed at HW-001 configuration 6, nominal 868.95 MHz. Reference A and B were recorded separately for 85 seconds each. Group 1 was confirmed for all three remotes. The operator reported five short DOWN presses per reference and about six for the local remote in HW-001. Approximately 1 m placement was requested. Reference A’s downstairs blinds moved normally. Reference B’s blinds did not visibly move and were likely already fully lowered. The upstairs blinds did not move in any trial. The exact reference model labels and selector positions were not recorded.

| Remote | Observed RF bursts | Peak RSSI (approx. dBm) | CRC-valid frames | `0x00` command data / full frame bytes |
| --- | ---: | ---: | ---: | --- |
| Local (HW-001) | 6 | −61.5 | 15 | `01 43 c8 00 80 c8 00 00` / 27 |
| Reference A | 5 | −54.0 | 8 | `01 43 c8 00 00 00` / 25 |
| Reference B | 5 | −54.5 | 10 | `01 43 c8 00 00 00` / 25 |

All decoded frames were one-way. Each remote had a distinct source and all used destination `00003f`. Both 27-byte `0x20` data variants, `02 ff 01 43 01 0c 00 00` and `02 ff 01 43 01 05 ff 00`, were present in all three sessions. The group 1 DOWN comparison therefore shows the same command IDs and different `0x00` data. A longer frame with `80 c8` also appears in public examples, including captures labeled DOWN, so the significance of this difference for the installed motors remains open. [rtl_433 example packets](https://github.com/merbanan/rtl_433/blob/6ef3587874323da3ff3c487f137f43cd6d4a7a61/src/devices/somfy_iohc.c#L37-L55)

Both reference captures closed with zero queue drops, no gaps between received blocks and zero rearm errors. For comparison, a burst is a cluster of carrier-high samples above −85 dBm separated from the next cluster by more than 600 ms. A’s third cluster had clear RF activity but yielded zero CRC-valid frames, including replay with both polarities and rates from 37.6 to 39.2 ksym/s. The decoded frame counts are lower bounds. The samples do not establish receiver sensitivity at the motors, their current enrollment or why the upstairs installation failed.

Original JSONL, summaries and derived frames are kept in `captures/local/20261210_downstairs_reference/`. The original-file SHA-256 values are `446a6fc81b1144461d0b6d8f13b7ee0d5b85a2c124e14686b061539b8f71f7b4` (A) and `1d8b606d4b00779d268653c7553e6b1bec5199f0f40d863f421adf395b97c9d6` (B).

## HW-003 — Group 1 MY/STOP and wheel comparison

The operator reported that the local and downstairs remotes are the same Situo model and that their front Auto/Manual selectors are all in Manual. The 2026-12-10 first local recording ran from 16:34:56 to 16:36:36 UTC at HW-001 configuration 6, nominal 868.95 MHz. Three short MY/STOP presses, a 10-second pause and three separate single wheel detents toward UP were requested. The recording captured 14,186 blocks, with no gaps, queue drops or rearm errors. RSSI ranged from −113 to −96.5 dBm and there were no carrier-high samples above −85 dBm or CRC-valid frames. The operator confirmed the requested actions had yet to be performed, so this recording is a background baseline.

The local retry ran from 16:38:40 to 16:40:20 UTC. Reference A ran from 16:40:32 to 16:41:57 UTC, at the same radio setting. The operator confirmed completion of both sequences. All 18 decoded frames were CRC-valid and one-way, from the same respective sources as HW-002. There were no queue drops, gaps between blocks or RMT rearm errors. Each wheel window showed three separated carrier-high bursts. Two bursts per remote yielded a valid frame in the wheel window. There was also an earlier local `0x20` frame outside the matched STOP and wheel windows, which is not attributed to either prescribed action.

| Action | Local group 1 | Reference A group 1 |
| --- | --- | --- |
| MY/STOP | `0x00`, 25 bytes, payload `01 43 d2 00 00 00` | `0x00`, 27 bytes, payload `01 43 d2 00 20 d2 00 00` |
| Wheel toward UP | `0x20`, 27 bytes, payload `02 ff 01 43 0e 0c 00 00` | `0x00`, 27 bytes, payload `01 43 d2 00 20 cc a2 00` |

Both MY/STOP windows also contained `0x20` traffic with data starting `02 ff 01 43 02`. The two-byte length difference for the `0x00` frame reverses between the DOWN and MY/STOP trials. Frame format differs by action, and the behavior of the upstairs motors remains unexplained. Wheel payload labels in the table are based on the timed action windows. Their fields remain opaque.

Original recordings and derived outputs are under `captures/local/20261210_stop_wheel/`.

| Original JSONL file | SHA-256 |
| --- | --- |
| `local_stop_wheel_868950000.jsonl` | `ae4dbf81370edfd36f8be5709a300df68dfefb28c1cdddb75d73cf9f4366a85f` |
| `local_retry_stop_wheel_868950000.jsonl` | `441af3d3b7db1d9821bc439912b3326ba45363d64590f5eb560a0aa1ad417530` |
| `reference_a_stop_wheel_868950000.jsonl` | `1c7bcd9e1dbd7a5e194482fb3e2716b3aa2cb10332f46faeb0044979e5209686` |

Somfy distinguishes the front Auto/Manual selector from the operating mode stored for each selected group. A brief press of rear button E displays that group's mode on the rear LEDs. The guide assigns mode 2 to lighting or heating intensity and mode 3, the documented factory default, to exterior Venetian blind slat adjustment. [Somfy Pure II manual, §§4.2 and 5.1](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1)

**Rear LED correction.** The operator read the PCB legend and confirmed that the third red LED from the left is marked mode 2. The operator inferred that the LEDs count from the right, which would put mode 3 second from the left. The operator clarified that the working remotes and the local remote were originally set to mode 2 and that the local remote was moved to mode 3 during testing. The initial local and reference A indications were reported as “LED 2” and “LED 3” respectively. If those reports counted from the left, they correspond to mode 3 on the local remote and mode 2 on A. The original notes treated the reported LED numbers as printed mode numbers. The captures have no contemporaneous photograph of the PCB legend and lit LED. Reference A moved the downstairs blinds with DOWN, and a separate trial captured its wheel frames. Slat motion with the wheel was not verified, so it remains open how the installed blinds respond to the wheel in the reported mode 2.

## HW-004 — Same-remote group 1 retest after a mode change

With the operator's agreement, button E was used to change the local remote’s group 1 operating mode. The operator reported “LED 3” before recording. If that meant the third LED from the left, the retest was in mode 2 by the PCB legend. The capture records the original interpretation in its label. Group 1 and the receiver configuration (COM4, config 6, nominal 868.95 MHz) matched the earlier comparison. The operator performed three short DOWN presses and three single wheel detents toward UP in separate time windows on 2026-12-10, 16:48:44–16:50:24 UTC, and reported no observed movement.

| Action | Local before mode change (HW-001/003) | Local after mode change (HW-004) | Downstairs A (HW-002/003) |
| --- | --- | --- | --- |
| DOWN execute (`0x00`) | 27-byte frame, payload `01 43 c8 00 80 c8 00 00` | 25-byte frame, payload `01 43 c8 00 00 00` | Same 25-byte frame shape and payload |
| Wheel toward UP | Valid `0x20` with payload `02 ff 01 43 0e 0c 00 00` | Valid `0x00` with payload `01 43 d2 00 20 cc 48 00`, plus `0x20` with the earlier payload | Valid `0x00` with payload `01 43 d2 00 20 cc a2 00` |

Both test windows had three visible carrier-high RF bursts. One further burst after the wheels was left unassigned. The receiver decoded 11 CRC-valid one-way frames from the same local source as the earlier tests, with zero queue drops, no gaps between blocks, and zero RMT rearm errors. After the setting change, the local DOWN payload matched the working references. The upstairs blind still did not move. The wheel payload fields, motor-side reception, enrollment and command acceptance remain open.

The unmodified recording, summary and derived frames are kept in `captures/local/20261210_local_mode3/`. The original `local_mode3_down_wheel_868950000.jsonl` has SHA-256 `27014e1feee77f55fe8c8facc160215ec6dbe871a6d4c656146d62744ed02683`.

## HIST-001 — Intermittent remote behavior before loss of control

The operator supplied additional history on 2026-12-10. See [the installation background](../PROJECT_SPEC.md#background-and-equipment) for the chronology. Indicator color, flash duration, exact jog travel and the intervals between blinds are unrecorded.

- **Manufacturer documentation.** The Pure II guide shows all four group indicators for group 5. The J4 io Protect guide uses a brief back-and-forth movement as feedback during control-point programming. The Pure II battery replacement instructions consist of replacing the CR2430 cell and closing the cover, with control-point programming covered separately. The documentation reviewed did not identify a normal operating sequence matching all five blinds jogging one after another after an ordinary DOWN press. [Situo Pure II guide, §§3, 4.1 and 8](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf) · [J4 io Protect guide, §4.5](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=32)
- **Local software audit.** All 39 decoded local frames from HW-001, HW-003 and HW-004 used the same group 1 source address with a nondecreasing sequence counter. They contained only `0x00` and `0x20`, the same command IDs observed on working references during ordinary operations. These were current captures at 868.95 MHz. No historical RF or motor-side authorization state is available for comparison.
- **Hypotheses.** The remote’s indicators changed during the episodes, and the group selector temporarily restored control. This makes intermittent remote input or control logic worth checking. A brief jog is consistent with programming feedback, while the actual trigger and whether enrollment changed remain unknown. The battery removal followed the intermittent symptoms. A [Somfy community thread](https://forum.somfy.fr/questions/3230707-situo5-4-voyants-clignotent-vert-rapidement-telecommande-marche) has similar reports of four blinking indicators and erratic control, without establishing this installation’s cause.
- **Next observation.** Use the front group selector alone to check whether the indicator pattern advances normally and whether it jumps or keeps flashing between presses. If the behavior recurs, use a video showing the LEDs and motion and a synchronized passive recording if available. Keep pairing and motor settings as they are during this check. Motor supply and existing control association remain separate checks.

## HW-005 — Local group selector fails with PCB exposed

On 2026-12-10 the operator reported that the local Situo stopped responding after refitting the enclosure. After removing the PCB again, a direct press on the selector made LED 1 blink for about five seconds. With the PCB still out, two quick taps left it on group 1. The first DOWN press blinked LED 1 once and subsequent DOWN presses produced no LED indication. This reproduced a local control fault independently of blind movement and makes enclosure alignment alone an insufficient explanation.

A 95-second capture from 17:11:40 UTC used COM4, receiver configuration 6, nominal 868.95 MHz. It saved 13,819 receive blocks with zero reported queue drops, gaps between blocks or RMT rearm errors. Three valid one-way frames from the previously observed local source were all `0x20`, with payloads `02 ff 01 43 02 0c 00 00` and `02 ff 01 43 02 05 ff 00`. These same data variants occurred in the earlier MY/STOP test. The normal `0x00` DOWN frame from HW-004 was absent from the decoded output. Individual packet-to-button attribution is unverified. The radio transmitted some valid frames in the faulty state. The selector switch, its solder joints, battery contacts and other causes in the remote remain open pending inspection.

Raw file `captures/local/20261210_local_selector/local_pcb_out_868950000.jsonl`, SHA-256 `cead8972556a4431956feb86fc8f8f5875ffb287e052f061a554cfc919b2145d`. The summary and decoded frames are stored alongside it.

## HW-006 — Intermittent control response on the exposed Situo PCB

Later on 2026-12-10, the operator reported that A, E and PROG produced no distinct expected response while the front indicator remained on group 1. In one interval only turning the wheel elicited a blink of LED 1, while pushbuttons elicited no indication. Group selection briefly resumed, then the active indicator became stuck on group 4. Presses then all appeared to blink LED 4. These observations were made at the remote, independently of any response from the blinds. The individual rear-button presses were not correlated with an RF recording.

Somfy documents separate operating-mode indicators for a brief E press. A short press of A consults autonomous mode using the front indicator, where a flash is a documented possibility. The strongest comparison is E, which elicited a rear mode indication earlier during HW-003 and HW-004. PROG is involved in enrollment and is excluded from further powered switch tests. [Somfy Situo Pure II guide, §§2–4](https://device.report/m/ffeb6a3b1fddce87624f91e8aed47020a280786d655e4b80a6f31c3103e02952)

With the remote requested untouched, the 45-second 868.95 MHz capture starting 17:17:59 UTC saved 6,406 blocks. There were no carrier-high samples, CRC-valid frames, queue drops or rearm errors. RSSI ranged from −111 to −96 dBm. The operator reported LED 4 dark at rest. The result establishes an idle window at the monitored frequency, while intermittent behavior of the pushbuttons remains open. The observed wheel response during a pushbutton failure prioritizes inspection of the pushbutton input path and battery contacts before replacing a specific component.

After removing and reinserting the battery, the operator reported that the selector initially produced no indication. A small wheel movement lit LED 4. After that, each selector tap again made LED 4 blink about 40 times without advancing the group. The reseat did not resolve the fault. The count is a visual estimate. Somfy documents the first selector tap as showing the current group and successive taps as changing it. The procedure does not assign a diagnostic meaning to this flash count. The continued failure to advance is the observable fault. The operator reported reference A and B behave normally. Flash durations and counts on the references were not measured. [Somfy Situo Pure II guide, §3](https://device.report/m/ffeb6a3b1fddce87624f91e8aed47020a280786d655e4b80a6f31c3103e02952)

Original recording `captures/local/20261210_local_selector/local_group4_idle_868950000.jsonl`, SHA-256 `fba3ae3ba672075fa6744f050c77b7ddf27ef85ad702d82a48e5d3c171869af7`.

The operator later reported about ten spontaneous flashes of all four front LEDs. The flash occurred before a 90-second follow-up at 868.95 MHz starting at 17:27:41 UTC. The operator reported pressing several buttons during that recording, so its original label does not describe an idle control. It recorded 12,919 blocks with no gaps or queue drops, a peak RSSI of −56 dBm, and 16 CRC-valid one-way frames (eight `0x00` and eight `0x20`, all from `c439c1`). The timing of individual inputs and any motor responses were not established. The capture cannot establish that the spontaneous flash was accompanied by RF activity. Original recording `captures/local/20261210_local_selector/local_idle_spontaneous_watch_868950000.jsonl`, SHA-256 `21f14ca6178f0e8b9499b428002c31303681edc8b2805a03b068a7f9a26acf28`, using the HW-001 receiver setup.

At the end of testing, only the wheel made LED 4 blink. The operator then reported two visibly damaged small components on PCB `401RXT-140-03E`, described as a resistor and a capacitor, and observed LED blinking when touching that area. The report localizes the next inspection. Component identity, values, circuit function and the effect on RF still need verification. Inspect and photograph the area with the battery removed, and compare the pads and neighboring parts against an intact PCB of the same revision if available.

**Historical programming hypothesis.** The sequential blind jogs in [HIST-001](#hist-001--intermittent-remote-behavior-before-loss-of-control) are compatible with programming feedback. Somfy documents a jog both when programming mode opens and when a control point is added or removed. The documented J4 io Protect factory reset additionally requires a specific mains interruption sequence and a sustained PROG command. The historical account and ordinary DOWN captures leave both the old command type and current motor enrollment unverified. [Situo guide, §4.1](https://device.report/m/ffeb6a3b1fddce87624f91e8aed47020a280786d655e4b80a6f31c3103e02952) · [J4 io Protect guide, §7.1](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=43)

## HW-007 — Single upstairs discovery from the desk

2026-12-11. The owner reported disconnecting downstairs, the second floor and all but one of the five local blinds. The remaining supply was not independently checked. The powered blind was thought to be 1 or 5. Blinds 1–4 were fully up and 5 fully down, correcting the earlier all-up description. Approximate range 10 m. No programming window was confirmed.

Flashed the opt-in ESP-IDF 5.5.6 image on COM4, verified flash hashes and matched the running ELF SHA-256 `b33b12bb5adc28046f2ef0f3466e510e9271728c4c63a11574c381662a0e48ad`. Standard SuperMini wiring, CC1101 version 0x14, 26 MHz crystal, 868950104 Hz programmed, 38383 baud, 19043 Hz deviation, 270833 Hz RX bandwidth, 2-FSK. Preflight RSSI −100 dBm, carrier clear. One `bench discover 0x50` request, 32-byte preamble, same-channel reply, two-second deadline. [TI reference setting, p. 60](https://www.ti.com/lit/ds/symlink/cc1101.pdf#page=60) is nominally 0 dBm at 868 MHz. [EU SRD decision, band 50](https://eur-lex.europa.eu/legal-content/EN/TXT/PDF/?uri=CELEX:02006D0771%2801%29-20250123) lists 25 mW ERP and a 0.1% duty-cycle option. No independent RF measurement.

USB returned `timeout` after 2.015 s with no source or frame. No retries, enrollment or motion commands. Config ID advanced from 1 to 2, MARCSTATE returned to 0x0d. A separate one-second background capture started and stopped with 142 blocks, zero drops and zero rearm errors. Private records in `captures/local/hw007-discovery-usb.log` and `captures/local/hw007-post.jsonl`. The latter was recorded after the reply window. The timeout alone cannot establish emission, range, motor power or discoverability. Confirm the target and supported discovery procedure before a further authorized trial.

## HW-008 — Three-channel discovery at nominal 10 mW

2026-12-11. Same COM4 board, verified ELF, modulation and reported desk setup as HW-007. One authorized `bench discover 0xC2` per channel, no retries. [TI CC1101 p. 60](https://www.ti.com/lit/ds/symlink/cc1101.pdf#page=60) lists +10 dBm at 868 MHz on its reference hardware. See [EU 2025/105, bands 48, 50 and 56b](https://eur-lex.europa.eu/legal-content/EN/TXT/PDF/?uri=OJ%3AL_202500105#page=15). Actual radiated power and waveform remain unmeasured.

| Programmed Hz in trial order | Preflight RSSI dBm | Same-channel result | USB elapsed seconds |
|---|---|---|---|
| 868249878 | −100 | timeout | 2.016 |
| 869849884 | −99.5 | timeout | 2.015 |
| 868950104 | −103 | timeout | 2.016 |

Carrier clear before each command. No source or frame returned. Verified RX state 0x0d after each, final config 8 at nominal 868.95 MHz with capture ready. No enrollment or motion commands. USB record in `captures/local/hw008-discovery-usb.log`. Cross-channel replies could be missed. Verify the outgoing frame independently and establish motor power and discoverability before drawing conclusions about the motor.

## HW-009 — Passive upstairs power restoration

2026-12-11 08:39:42 UTC. Same COM4 bench firmware and desk setup as HW-008, receive only. Recorded 120 seconds on 868950104 Hz with the HW-007 modem settings. Owner confirmed one off/on trial during recording with no movement or sound. Exact switching times, blind identity and voltage at motor unknown. Original session and metadata in `captures/local/hw009-power.jsonl`.

17,101 session blocks (17,243 cumulative minus 142 baseline), no sequence gaps, drops or rearm errors. Sampled RSSI −113.5 to −95.5 dBm, zero asserted carrier samples. Normal decode found no frame candidates and inverted decoding produced no frames. Verified RX state 0x0d after capture. No motor traffic identified on this channel. A quiet startup does not establish a supply or motor fault. Verify supply independently and check the discovery waveform before repeating active tests.

## HW-010 — Sequential upstairs power restoration

2026-12-11 08:47:22 UTC. Same COM4 setup and tuning as HW-009. Passive five-minute capture at 868950104 Hz from the desk. Owner confirmed completion during recording and later reported no movement or sound from any of the five blinds. Plan was to restore five upstairs supplies one at a time about 30 s apart, leaving each on. Actual switch mapping and event times were not reported. Original data and settings in `captures/local/hw010-sequential.jsonl`.

42,671 blocks spanning 299.989 s, no sequence gaps, drops or rearm errors. No carrier assertions sampled. RSSI ranged from −112.5 to −96 dBm. Both normal and inverted summaries found zero frame candidates. Recording stopped with the radio in RX (0x0d). No motor address identified. Other channels were unobserved. These results cannot establish motor power or health. Check a discovery transmission with an independent receiver before further motor trials.

## HW-011 — DevKit V1 flash and passive bring-up

2026-12-11, feature branch at 2af7f94. Windows reported a CP210x (10C4:EA60) as COM5, but QueryDosDevice resolved COM5 to the com0com emulator. Used the physical CP210x serial interface path from `pnputil /enum-interfaces /enabled` (class 86e0d1e0-8089-11d0-9ce4-08003e301f73) for esptool and the CLI. No Windows settings changed. COM4 was left untouched.

Confirmed ESP32-D0WDQ6 rev 1.0, 40 MHz MCU crystal and 4 MB flash. Wrote the SW-008 devkit-rx manifest (2 MB layout, DIO 40 MHz) with esptool 4.14.0 at 460800. All three hashes verified. UART0 115200 reported the expected profile and ELF SHA-256 `8d4e86d107b6c3a2728479e24a125aec2073dcf2a6497aa0f3e5210de504d3d0`. Standard [DevKit pin map](HARDWARE.md#second-receiver--esp32-devkit-v1). CC1101 PARTNUM 0, VERSION 0x04 (first board 0x14), MARCSTATE 0x0d before and after radio reset. Configured radio crystal 26 MHz, 868950104 Hz programmed, 38383 baud, 19043 Hz deviation, 270833 Hz bandwidth, 2-FSK. Twenty idle RSSI samples ranged from −101.5 to −95.5 dBm.

Two six-second passive sessions with no intentional stimulus. First quiet, second 15 RMT arms, 17 blocks and 965 symbols over about 92 ms of callback activity. Peak sampled RSSI −81.5 dBm. No sequence gaps, drops, full buffers, rearm errors or decoded frames. Source unknown. Capture stopped, RX confirmed. Private records under `captures/local/` with prefix `hw011-devkit-` (flash.log, usb.log, bg1.jsonl, bg2.jsonl). Next check reception of a known remote before relying on this monitor for discovery analysis.

## HW-012 — Simultaneous downstairs remote comparison

2026-12-11 12:20:11 UTC, 120 s per receiver, same radio settings as HW-011. Original files `captures/local/hw012-c3.jsonl` (COM4 config 8, HW-007 image) and `captures/local/hw012-devkit.jsonl` (direct CP210x path, config 2, HW-011 image), with derived sibling `.frames.jsonl` files. Requested group 1 at about 1 m, three short DOWN presses per remote. Operator reported a fourth UP on each. Movement and exact distance unconfirmed. Both boards only listened.

The C3 recorded 17611 blocks without drops and 23 CRC-valid frames including repeats, 10 from reference A and 13 from B (sources matched HW-002). Grouping samples above −70 dBm with gaps over one second gave four clusters for A and five for B. Last cluster of each has command 0x00 payload `01 43 00 00 00 00` consistent with the reported UP. Earlier decoded 0x00 payloads were `01 43 c8 00 00 00`. The extra B cluster is unexplained. Do not equate clusters to physical presses.

DevKit sampled nine corresponding activity clusters with peak −42.5 dBm (C3 −43.5). 267 blocks attempted, 225 saved, 42 queue drops, no full buffers or rearm errors. No frame candidates with either polarity. Strong RSSI confirms activity but does not validate GDO0 timing. Check carrier gating and the raw data path, including D21/D22 mapping, and address serial backpressure before using this receiver to assess discovery. Repeat with a single known remote. Neither recording can establish motor response.

## SW-009 — HW-012 pulse comparison and capacity replay

2026-12-11. Run `python scripts/compare_hw012.py` in the host environment with the HW-012 originals. SHA-256 C3 `11784f3195375b079f4fc5af37b0c7f9976ecc64acabd67bd5199921b6fcd3b9`, DevKit `bc855d731c7ccc21bcb72f5cd3b17fa42b3138faca5e3b37615e9f4ec8cdfc6d`. Group RSSI samples above −70 dBm with gaps over one second. Inspect callback records within ±520 ms of each group's first strong sample on that device. Device clocks are independent. Durations sum the nonzero stored runs, excluding unrecorded time. The registers matched except FSCAL2/1 at 0x24/25.

All 23 decoded C3 frames were in individual RMT arms of 309–321 words (20.546–21.307 ms). Repacking the first 448 words per reference arm into records of at most 120 words preserved all 23 frames by burst and exact bytes. Skipping 20 or 40 words first gave the same result. This tests capacity and record splitting only. The much longer initial preamble can exceed the classic ESP32 buffer.

Across all nine remote windows, the longest saved DevKit arm was 31 words by count or 1.166 ms rounded up by duration. In the first four windows there were no drops and callback-to-RSSI delay stayed below 0.1 ms. During B the delay peaked at 314 ms and 42 blocks were lost. The 12-block queue and UART backlog explain some loss but cannot explain A. At 38383 baud, a 25-byte frame alone needs about 6.51 ms with 8N1 framing.

The leading firmware suspect is the carrier gate in `rf_capture_service` (firmware/components/rf_capture/rf_capture.c). The task polls GDO2 and disables the GDO0 input on the first sampled low while armed. This can end a capture early. No gate timestamps or independent edge counts were saved, so premature gating, missing demodulated edges and RMT truncation remain distinguishable only with further measurements. Next log carrier transitions, GDO0 edge counts, arm times and end reasons independently of UART. Compare normal gating against a bounded receive window through brief carrier dips on a single known remote. No hardware commands during this analysis.

## HW-013 — Instrumented DevKit receiver

2026-12-11. ESP-IDF 5.5.6, HW-011 DevKit and direct CP210x path. Flashed the 212992-byte devkit-rx application with ELF SHA-256 `1d44d945cc2228d25310d3e6e9f20cfcbb9627cae0e276b9c477dcd534d04bbf`. All three flash regions verified and the running hash matched. No flash on COM4, no RF commands. Both radios stayed at the HW-012 settings. The DevKit now uses 921600 baud, 64 queued blocks, a 16 KiB UART TX buffer, 512 RMT words, a 2 ms carrier-low hold, a 24 ms window and independent PCNT measurements. See [capture details](ARCHITECTURE.md#devkit-v1-receiver). Offline tests passed 5/5 native and 15/15 host.

Two six-second passive sessions delivered 1 and 361 records. Both counters advanced. The second session showed up to 443776 µs between RMT callback and RSSI read, so use arm and callback timestamps for comparisons. A simultaneous four-second check delivered 17 DevKit and 583 C3 blocks. No drops, rearm errors or full DevKit buffers. Both stopped with MARCSTATE 0x0d. In these checks all 378 completed DevKit arms reported carrier_low. Other end reasons and known remote decoding still need hardware verification. Private files under `captures/local/` include `hw013-devkit-flash.log`, `hw013-devkit-bg1.jsonl`, `hw013-devkit-bg2.jsonl` and `hw013-{devkit,c3}-paired.jsonl`.

## HW-014 — Two remotes with instrumented DevKit

2026-12-11. HW-013 images, ports, rates and tuning, C3 config 8 and DevKit config 1. Both ESPs only listened. Preserve private originals under `captures/local/`. The initial 120 s `hw014-{devkit,c3}.jsonl` ran before the cue despite the planned stimulus in the metadata. No decoded frames. The 180 s `hw014-repeat-{devkit,c3}.jsonl` sessions started at 12:36:58.887 and 12:37:08.556 UTC respectively. Requested group 1 about 1 m away, three brief DOWN presses then one UP about 3 s apart, A then B with a 10 s gap. Operator confirmed completion. Actual distance and blind movement unreported.

Both receivers saw eight clusters above −70 dBm separated by gaps over 1 s. Align each board to its first strong RSSI sample, since device clocks differ. DevKit relative starts in seconds were 0, 3.781, 7.906, 11.179, 21.063, 24.139, 27.187 and 30.409. C3 starts agreed within 26 ms. Peak samples were −42 dBm on DevKit and −44.5 dBm on C3. C3 CRC-valid frame counts including repeats were 4/3/4/3 from A and 4/0/3/4 from B. B's second cluster had a preamble but no validated command. DevKit had no frame candidates.

For each cluster select callbacks 30–230 ms after its first strong sample. On DevKit all 64 arms ended by the window limit with zero GDO0 and GDO2 edges and one RMT word each. The first duration was zero, so ignore the trailing half-word. Over the same relative interval the C3 saved 7680 runs per cluster, about 199 ms of alternating data. DevKit GDO0 did count transitions in quiet periods and between repeats. In the interval from 30 ms before each start to 500 ms after, DevKit callback-to-RSSI delay was at most 124 µs. The longer gate and faster transport did not restore data at D21. These observations cannot distinguish frequency offset, radio demodulation, or electrical issues. Next compare small receive frequency offsets on the DevKit with the C3 fixed, then check GDO0 at the module and D21 if no improvement.

Both repeat files ended normally. Saved 211 DevKit and 26200 C3 blocks with zero drops or rearm errors on either board and no full DevKit buffers. DevKit end counts increased by 37 idle, 50 carrier_low and 124 window. Derived sibling `.frames.jsonl` files contain 0 and 25 records respectively.

## HW-015 — Receive frequency sweep

2026-12-11 12:42:38–12:43:51 UTC. HW-014 hardware, firmware and settings except DevKit frequency. Both boards only listened. Requested nine short group 1 UP taps with one downstairs remote about 1 m away. Either remote was allowed after the header note was prepared. All nine C3 captures identify **B** (the planned A in the immutable notes is incorrect). Actual distance and movement unconfirmed. Private runner `captures/local/hw015.py`, originals `hw015-{signed offset in kHz}-{devkit,c3}.jsonl` in the same folder (e.g. `hw015--15-c3.jsonl`), derived sibling `.frames.jsonl` files.

C3 stayed at 868950104 Hz. After five consecutive C3 blocks above −70 dBm, record another 1.05 s, stop both, retune DevKit and restart. One tap per setting. Edge counts use the same 30–230 ms interval as HW-014. CRC counts include repeats.

| Offset kHz | DevKit actual programmed Hz | D21 edges | DevKit valid | C3 valid |
|---:|---:|---:|---:|---:|
| 0 | 868950104 | 0 | 0 | 4 |
| −15 | 868935028 | 0 | 0 | 3 |
| +15 | 868965179 | 7702 | 0 | 2 |
| −30 | 868919952 | 0 | 0 | 4 |
| +30 | 868979858 | 7832 | 2 | 2 |
| −45 | 868904877 | 0 | 0 | 2 |
| +45 | 868994934 | 7809 | 3 | 3 |
| −60 | 868890198 | 0 | 0 | 3 |
| +60 | 869010010 | 7811 | 3 | 3 |

All eight DevKit frames matched the corresponding C3 raw bytes including multiplicity. No drops or rearm errors in any of 18 completed recordings. DevKit restored to 868950104 Hz, MARCSTATE 0x0d. This establishes frequency-sensitive reception and a working data path. It does not measure absolute oscillator error or identify an optimum. Next repeat at +45 kHz with both remotes before adopting a board-specific receive correction. Do not extrapolate to C3 transmission.

## HW-016 — Fixed +45 kHz with both remotes

2026-12-11 12:45:14–12:46:26 UTC. Same equipment and profiles as HW-015. DevKit requested 868995000 Hz (programmed 868994934 Hz), C3 unchanged at 868950104 Hz. Both boards only listened. Requested group 1 about 1 m away, four brief UP taps about 3 s apart per remote, with a 10 s pause between remotes. Operator confirmed completion. Source IDs show A first, then B. Private runner and originals in `captures/local/hw016.py` and `hw016-{devkit,c3}.jsonl`, with sibling `.frames.jsonl` files.

Each receiver decoded 3/2/2/2 CRC-valid frames for A and 1/4/1/2 for B. All 17 matched byte for byte including repeats. DevKit saved all 640 blocks. C3 attempted 10531 and saved 10528 complete capture records. Three sequence gaps correspond to two wire fragments and one reported queue drop. The gaps fell after the strong signal clusters for taps 1 and 7 (0.70, 24.86 and 24.97 s relative to first strong sample). Cause of fragmentation unknown. Neither receiver reported rearm errors. Both stopped and DevKit returned to 868950104 Hz in RX.

Use +45 kHz as the working receive correction for this DevKit on this channel. No firmware default changed. This does not establish a correction for other radios, channels or transmitters.

## HW-017 — DevKit startup correction

2026-12-11. ESP-IDF 5.5.6, HW-016 DevKit on the direct CP210x path. Added a DevKit-only startup offset with a +45000 Hz default. The initial incremental build reused a stale configuration and failed on the missing option. Added Kconfig.projbuild to CMake configure dependencies and rebuilt. All three profiles passed the firmware checks, including the stock offsets. Native tests passed 5/5 and host tests 15/15.

Flashed devkit-rx only. All three regions verified. After hard reset the running ELF SHA-256 matched `9bb669b6ad7dba94dc5d4959c6bd1b44ba1fc50b5762fabd7b8d3a09c76f9528`. Before any retune, config 1 requested 868995000 Hz and read back FREQ2..0 = 0x216c42 (868994934 Hz calculated), MARCSTATE 0x0d. Four seconds of passive background capture started and stopped cleanly with 175346 data edges, no carrier edges, blocks, drops or rearm errors. No remote retest or ESP transmission. Local evidence under `captures/local/` in `hw017-devkit-flash.log`, `hw017-boot.jsonl` and `hw017-bg.jsonl`.

## HW-018 — Independent reception of one C3 discovery

2026-12-11 12:59:43.488 UTC. Operator authorized Test 1 with motors connected. Board separation, individual motor power, programming state and physical reactions unconfirmed. HW-007 C3 image on COM4, HW-017 DevKit image on direct CP210x at 921600. Verified both running hashes. C3 programmed 868950104 Hz, DevKit 868994934 Hz, both 38383 baud, 19043 Hz deviation, 270833 Hz bandwidth, 2-FSK. Started an eight-second DevKit capture about 1.2 s before the command. C3 preflight −107.5 dBm, carrier low. One bench discovery with PA 0x50 (nominal 0 dBm per HW-007), 32-byte preamble, two-second deadline. No retries, pairing or movement commands.

DevKit recorded one burst in two blocks (225 RMT words, 12.863 ms of saved runs including trailing activity), zero drops or rearm errors. Normal polarity decoded one 2W discovery request at sync bit offset 246. Command 0x28, destination 00003b, empty payload, received and calculated CRC 0x2130, consistent with `iohc_discovery_request` in `firmware/components/iohc_controller/exchange.c`. Inverted decode empty. Both RSSI samples occurred after carrier fell. No second burst or decoded response. C3 returned timeout after 2.015 s, config 8 to 9, MARCSTATE 0x0d, capture ready. A one-second C3 post-check produced 139 blocks with no new drops or rearm errors. DevKit also reported RX. This verifies a locally decodable transmission and subsequent receive recovery. It does not measure radiated power, exact frequency, motor reception or timing of the C3 reply capture.

Private originals under `captures/local/` are `hw018-c3.jsonl`, `hw018-devkit.jsonl` and `hw018-post.jsonl`. Derived frames in `hw018-devkit.frames.jsonl`. Next compare saved timing with the expected discovery waveform offline and investigate the supported discovery window before another authorized test.

## SW-010 — Offline waveform comparison for Test 2

2026-12-11. The operator subsequently confirmed no visible or audible reaction to HW-018. No new RF activity for this analysis. Run `python scripts/compare_hw018.py` in the project environment with the HW-018 and HW-016 DevKit originals. Both used the same receiver, 2 MHz tick clock and radio settings. The DevKit firmware changed its startup default between trials. HW-016 explicitly selected the same tuning.

| Source | CRC-valid frames | Type and bytes including CRC | Uninterrupted alternating bits before FF 33 | Median symbol period |
|---|---:|---|---:|---:|
| C3 | 1 | 2W discovery, 11 | 248 | 26.0475 µs |
| A | 9 | 1W, 25 or 27 | 502–508 | 25.8675 µs |
| B | 8 | 1W, 25 or 27 | 499–510 | 25.9225 µs |

For each decoded arm average the last 200 alternating runs before the FF start bit, then take the median across frames. The 24-bit sync marker includes four preamble bits. Counts are visible suffixes, since carrier triggering can clip the start. In HW-018 the 32-byte setting implies 256 alternating bits (6.67 ms) and 386 total symbols (10.06 ms at 38383 baud). The 12.863 ms saved run span includes trailing activity. All 130 quantized sync and frame bits matched the UART encoding in `firmware/components/iohc_controller/frame.c:iohc_pack_symbols`, including stop bits. Measured 3356 µs for 129 symbols to the leading edge of the final stop bit, which can merge into idle. The timing check uses edges, independently of the CRC result.

Separately, all eight HW-016 button clusters began with ten successive carrier-high windows spanning about 250 ms, each with over 900 data transitions. This long initial activity is distinct from the roughly 13 ms alternating suffix on individually decoded remote frames. The single C3 discovery had no comparable lead-in. These are different transaction types. A longer wake-up or repeat requirement for discovery remains unverified. The shared receiver decoded all three sources at one setting, which cannot measure absolute carrier, deviation, shaping, radiated power, or the motor's listening state. Compare a verified 2W discovery procedure or trace before changing the on-air sequence. All 15 host and five native tests passed.

## EXP-001 — Reference CC1101 receive and activity

**Status:** Planned. **Objective:** Compare a known working remote with the background and validate the on-air profile and original pulse recording.

- Record SuperMini revision, radio PCB/crystal and antenna, firmware ELF hash, GPIO assignment, active frequency, rate, deviation, bandwidth and mode.
- Record distance, antenna placement, selected group, button, duration and the time of each press. Start at 868.95 MHz, 2-FSK, 38.4 ksym/s, 19.2 kHz deviation and 270.833 kHz receiver bandwidth.
- Save equal-duration background and reference sessions. Record five normal DOWN presses and whether the authorized blind moves. Save an independent GDO0/2 or SDR trace if available. Compare the original RMT pulses and any valid frame bytes.
- Save originals under `captures/local/` and note the paths and results here. Interpret queue drops, partial chunks, and near-noise-floor RSSI before drawing conclusions.

## EXP-002 — Local versus working installation

**Status:** Planned after EXP-001. Follow [DIAGNOSTICS.md](DIAGNOSTICS.md) for matched remote and motor trials. The depleted-battery history, previously observed motion after a power interruption, apparent cross-control and failed jog attempts are observations recorded in the [specification](../PROJECT_SPEC.md). Their causes have not been established.
