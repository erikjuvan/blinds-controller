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

## SW-011 — Recorded multi-channel discovery, offline only

2026-12-11. Built all three ESP-IDF 5.5.6 profiles and verified the ELF checks, including absence of the new probe and scan parser from both passive images. C3 bench ELF SHA-256 `33f946f7503a51a4d83c8ed6bcebef1f1f8f63dae557ed05f7ece976a7589e80`. No flash, serial connection, RF activity or motor interaction. Native CTest passed 5/5, host unittest 25/25. The mock tests exercise waveform generation through 512 preamble bytes, channel choices, dwell limits, loss and failure handling and candidate replies from either board. Applying `iohc_toolkit.discovery.analyze` to temporary copies of HW-016 and HW-018 DevKit recordings reproduced 17 and 1 frames byte for byte with no eligible 0x29, as expected.

The [scan implementation](ARCHITECTURE.md#c3-discovery-recording) reuses the C3 partial recorder so decoding does not depend on an idle gap. Raw channel-tagged records allow review of unexpected commands and invalid CRC candidates. The ESP-IDF capture loop itself is cross-compiled only. Actual turnaround, retune latency, carrier detection, USB throughput, clipped final blocks and DevKit tuning on alternate channels still need measurement. See [hardware checks](TEST_PLAN.md#recorded-discovery-scan).

## HW-019 — C3 scan firmware flash and passive checks

2026-12-11, first recording 13:38:33 UTC. Confirmed HW-007 firmware and inactive capture on COM4 before flashing the SW-011 supermini-bench build (ESP-IDF 5.5.6, branch tip 4c5f691). All three region hashes verified. After hard reset the running ELF SHA-256 matched SW-011, with bench_scan true, valid pins, capture ready, CC1101 version 0x14 and MARCSTATE 0x0d. Same SuperMini wiring and PHY as HW-018.

Four six-second background recordings without intentional stimulus. Read back the frequency registers for each session against the 26 MHz crystal calculation. Programmed Hz and saved blocks in order were 868950104 (869), 869849884 (883), 868249878 (873) and 868950104 (870). Ten pre-capture RSSI readings per session ranged from −107.5 to −99.5 dBm overall. All 3495 blocks accounted for, no sequence gaps, wire fragments, queue drops, rearm errors or decoded frames. Each stop interrupted one open arm. Final config 4, capture inactive and radio in RX. Private records under `captures/local/hw019-c3-*` include flash log, USB checks and four original recordings.

No discovery or other transmit command issued. These checks cover separate passive retunes and capture restart. Known-source decoding on this build, live scan switching and motor responses remain untested.

## HW-020 — Passive C3 reference remote check

2026-12-11 13:42:28 UTC. HW-019 C3 on COM4, verified SW-011 image, config 4 at 868950104 Hz. Requested either downstairs remote, group 1, three short UP presses about 3 s apart at roughly 1 m. Operator confirmed completion. Three clusters above −70 dBm at relative times 0, 3.85 and 7.51 s peaked at −56, −57 and −56.5 dBm. Reference A produced 2, 4 and 3 CRC-valid frames respectively, including repeats. Each cluster contained command 0x00 with the same UP payload as HW-016. All 8719 blocks accounted for with no wire fragments, gaps, drops or rearm errors. Capture stopped in RX (0x0d). No ESP transmission requested. Private original and derived output are `captures/local/hw020-c3.jsonl` and `captures/local/hw020-c3.frames.jsonl`. This was a fixed-channel passive check only.

## HW-021 — First rotating discovery

2026-12-11 13:44:35 UTC. All motors powered per operator, no confirmed programming window. HW-019 C3 (COM4, SW-011) and HW-017 corrected DevKit (direct CP210x at 921600). Both in RX, carrier clear across eight samples each. Peak RSSI was -101.5 and -98.5 dBm respectively. 2-FSK, 38383 baud, 19043 Hz deviation, 270833 Hz bandwidth. One authorized bench-scan attempt at 868950104 Hz, PA 0x50 (nominal 0 dBm, unmeasured), 32 preamble bytes, listen other for two seconds, monitor held at 868994934 Hz. No retry, enrollment or movement command. The operator reported no movement or sound from any blind.

DevKit saved one burst (226 words, two blocks, no loss), CRC-valid 2W 0x28 `c80000003b2d213c283021` matching HW-018. No same-channel reply captured. C3 returned a receive restoration error. Config ID 4 to 291, bursts 170 to 456 and stopped arms 5 to 291 imply 286 interrupted visits alternating 869.85 and 868.25 MHz plus restoration. Block count stayed at 12214 with no drops or rearm errors. No scan summary or first RX latency. Alternate-channel replies remain unknown.

Radio back in RX at original frequency, capture unavailable. A hard reset via esptool read_mac restored the recorder without flashing. Two-second passive checks at 869.85, 868.25 and 868.95 MHz saved 286, 278 and 290 blocks respectively without drops or rearm errors. Both boards finished idle in RX at their original tuning. Private evidence under `captures/local/hw021/` includes incomplete 1-c3.jsonl, empty results.jsonl, independent 1-devkit.jsonl and separately decoded frames, post-scan.jsonl and post-8*.jsonl. Sibling hw021-pre.jsonl and hw021-post.jsonl preserve state checks.

## SW-012 — Scan recorder recovery

2026-12-11, offline after HW-021. In firmware/main/main.c, scan_replies initialized the recorder but bench_discover tried to initialize it again on restoration. Reuse the allocated stopped channel. The 5 ms idle dwell also ended before typical 120-word callbacks (median spacing 6.97, 6.96 and 6.87 ms in recovery order). This likely explains zero blocks. Rotating scans now use 48 words. ESP-IDF v5.5.6 components/esp_driver_rmt/src/rmt_rx.c delivers partial data when the next half-bank exceeds remaining space. Summing the first 144 pulse durations of each nonfinal 120-word recovery block at 2 MHz estimates time to the 72-word interrupt. 842 of 850 were below 5 ms. This excludes scheduling latency and cannot establish actual coverage. The host stops retries on zero C3 blocks.

All three profiles built and passed tests/check_firmware.py. Five native and 26 host tests passed, including simulated retry suppression. Bench ELF SHA-256 `0a155550b64b9a701f25ddfce25bdf0f6726d3183deb05149e0d6053730e3e3f`. Unflashed. Next exercise the rotating path without TX, check saved blocks per channel and verify ordinary capture restart.

## HW-022 — Passive rotating capture and restart

2026-12-11 13:57:58 UTC. Flashed COM4 C3 SuperMini (ESP-IDF v5.5.6, supermini-bench, 4c5f691 plus SW-012 and passive scan changes). Flash hashes verified and USB info matched local ELF SHA-256 `02266de4339b7959b19d715ba2f1bff97c47b8a24470aad28ea471ad8d171f64`. All three builds and profile checks passed, along with five native and 26 host tests. DevKit untouched. Motors powered. No TX command or deliberate RF stimulus.

Starting at 868950104 Hz with HW-021 PHY settings, issued `capture scan` three times, checking RX, stopped capture and readiness after each. Each two-second run visited 869849884 and 868249878 Hz alternately 143 times each. First RX delays from passive start were 4417, 4491 and 4512 us. Saved blocks in channel order were 153/149, 152/154 and 148/149. All 905 blocks matched the expected channel by config ID. Each run saved data on visits 1 through 285. Visit 286 had no completed block, consistent with the two-second cutoff. The coverage count measures visits with data, not continuous listening time.

Three seconds of ordinary capture immediately afterward saved 440 blocks including 438 full 120-word blocks. All 1345 sequence numbers contiguous, zero wire fragments, drops, rearm errors or decoded frames. Final config 862, RX 0x0d at 868950104 Hz, capture stopped and ready. Originals and flash log in `captures/local/hw022/`. This verifies switching and recorder reuse with background RF. TX adapter release, turnaround and motor reply detection remain unverified on this image. Any live discovery needs separate authorization.

## HW-023 — Corrected rotating discovery

2026-12-11 14:01:03.860 UTC. Operator reported all motors powered. Repeated HW-021 once with the HW-022 C3 and unchanged HW-017 DevKit. Verified both ELF hashes, RX state and PHY settings against the originals. Eight preflight samples each, carrier clear, peak -101 and -97 dBm respectively. COM4 `bench scan 0x50 32 other`, one 0x28 at 868950104 Hz, 32 preamble bytes, nominal 0 dBm (unmeasured). Direct CP210x monitor at 921600, corrected 868994934 Hz. No retries, enrollment or movement commands. The operator reported no movement or sound from any blind.

DevKit recorded only one burst (203 words in two blocks), CRC-valid `c80000003b2d213c283021` identical to HW-021. C3 reported 4529 us from probe function return to first RX arm, not a measured on-air interval. In two seconds it visited 869.85 then 868.25 MHz 143 times each, saving 155 and 150 blocks respectively. Config IDs matched the expected channel for all blocks. Only the last visit lacked a completed block, as in HW-022. No C3 frame candidates, peak sampled RSSI -96 dBm, carrier low on all block samples. No detected loss or rearm errors on either board. Both returned to idle RX with capture ready at the original frequencies, C3 config 1149.

No reply captured. Early replies, activity between visits or incomplete frames can still escape detection. Motor discovery readiness remains unknown. Preserve private originals, frame files and results under `captures/local/hw023/` and sibling hw023-pre.jsonl and hw023-post.jsonl. Review discoverability requirements and fixed-channel coverage before considering a separately authorized follow-up.

## HW-024 — Upstairs Situo RF with silent LEDs

2026-12-11 19:06:38.955 UTC. Original upstairs Situo, requested distance about 1 m. Requested three short presses each of UP, MY/STOP and DOWN in separate batches, then three wheel detents and one brief front group-selector press. Exact press times and movement unreported. The operator said the LEDs basically stopped blinking after the first UP press. They tentatively associate R8 with the MY button and C1 with wheel filtering. Connections and component functions remain unverified.

C3 COM4, HW-022 bench ELF 02266de4339b7959b19d715ba2f1bff97c47b8a24470aad28ea471ad8d171f64, config 1149 at 868950104 Hz, 38383 baud, 19043 Hz deviation and 270833 Hz bandwidth. Passive 120-second capture. 17836 contiguous blocks, zero wire fragments, drops or rearm errors. Final idle RX at original tuning. Original `captures/local/hw024-local-inputs.jsonl`, SHA-256 `5bd5bdd505be2ee859d8534b70a74af6f4c81558e34e35689171d0e8d170e54f`, and sibling .frames.jsonl.

Six RF clusters using carrier-high or RSSI at least -85 dBm, grouped by gaps under 400 ms. Starts at 31.095, 34.163, 46.908, 86.154, 88.994 and 92.792 s from first block. Peak -47 dBm. Twelve CRC-valid one-way frames (ten 00 and two 20, including repeats) from C439C1 and C439C2 to 00003F. Early C439C2 execute at 32.903 s has payload 015BD2000000FF00FF. C439C1 sends an execute at 34.264 s and MY/STOP-associated 20 frames around 44.25 s. Burst at 46.908 s had no decoded frames. Final three clusters each have C439C1 execute payload 0143D20020CCA200 matching the prior wheel-toward-UP signature, with one wheel-associated 20. No definite UP or DOWN frame identified. No 2E observed. LEDs went quiet but RF and valid frames persisted. CRC checks framing, with no evidence of acceptance at a motor. Exact input-to-frame mapping remains open. Next isolate individual controls in separate recordings and compare idle RF before and after each press.

## HW-025 — Single presses on the upstairs Situo

2026-12-11 19:10:32 to 19:13:59 UTC. One short press each of UP, MY/STOP and DOWN in separate captures, original upstairs Situo from the same requested position as HW-024 (about 1 m). The operator reported no LED or movement for UP and confirmed completion for the other two presses without reporting LEDs or motion. Same COM4 firmware, tuning and config as HW-024. No ESP RF transmission.

| Input | Capture length | Blocks | Peak RSSI |
| --- | ---: | ---: | ---: |
| UP | 120 s | 17741 | -96.0 dBm |
| MY/STOP | 38 s | 5605 | -96.0 dBm |
| DOWN | 28 s | 4103 | -96.5 dBm |

Zero carrier-high block samples, decoded candidates, gaps, fragments, drops or rearm errors in all three sessions. No transmission detected at 868.95 MHz. This does not isolate a specific PCB fault. The previous mixed capture had strong wheel-like bursts. A separate single wheel detent under the same conditions would provide a within-remote comparison. Preserve originals and empty derived frame files under `captures/local/hw025-{up,my,down}*`.

## HW-026 — Situo MY input pull-up repair

2026-12-11. The owner measured 0 V on the released MY input and about 2.7 V on the other button inputs. After adding a 1 MΩ pull-up to the MY input, it measured about 2.7 V and the owner reported that all buttons worked normally. This supports a stuck active-low MY input as the cause of the earlier button symptoms. The firmware response to a held input, the factory value of R8 and the function of C1 remain unverified. No post-repair RF capture was made.

## HW-027 — Repaired Situo front control reference

2026-12-11 20:11:46 to 20:17:01 UTC. Original upstairs Situo after HW-026. One input per recording except two selector taps. Operator observed LED 3 until moving to group 4, then LED 4. No blind movement reported. C3 HW-022 on COM4, 868950104 Hz. Independent HW-017 DevKit via direct CP210x at 921600, corrected 868994934 Hz. Both used 38383 baud, 19043 Hz deviation and 270833 Hz bandwidth. No ESP RF command. Both returned to idle RX. No sequence gaps, wire fragments, reported drops or rearm errors in any paired capture.

| Input | Group | Valid command and payload | C3 / DevKit frames |
| --- | ---: | --- | ---: |
| UP | 3 | Carrier on both, no decoded frame | 0 / 0 |
| MY/STOP | 3 | Carrier on both, no decoded frame | 0 / 0 |
| DOWN | 3 | 00 0143C8000000 and 20 02FF0143010C0000 | 4 / 4 |
| Wheel toward UP | 3 | 20 02FF01430E0C0000 | 1 / 1 |
| Wheel toward DOWN | 3 | 00 0143D20020CD2E00 and 20 02FF01430D0C0000 | 2 / 2 |
| Group selector, two taps | 3 to 4 | No carrier or decoded frame | 0 / 0 |
| UP | 4 | 00 014300000000 (C3 only) and 20 02FF0143000C0000 | 2 / 1 |
| MY/STOP | 4 | 20 02FF0143020C0000 | 2 / 2 |

Counts include repeats. Every DevKit decoded frame was byte-identical to one decoded by C3 in the same capture. All decoded frames were CRC-valid 1W to 00003F. Source C439C0 on group 3 and C439C1 on group 4. MY/STOP association is based on the single recorded press. Its complete transmission sequence remains unknown. Rear settings controls and PROG were outside this test. Original and derived files under captures/local/hw027-*.jsonl. The paused initial hw027-up.jsonl capture was excluded. The test verifies RF output from the repaired handset. Motor enrollment and acceptance are unresolved.

## HW-028 — Repaired Situo five-group control check

2026-12-11 20:21:51 to 20:23:46 UTC. Same two receivers, tuning, and PHY as HW-027. Operator completed the requested sequence of one DOWN tap each on groups 1 through 4 followed by UP on group 5. No movement or sound from any blind. Both boards listened without transmitting. C3 16924 blocks and DevKit 385 blocks with zero gaps, wire fragments, drops or rearm errors. Five strong clusters on both channels as tuned, with C3 onset times 52.337, 62.298, 71.790, 80.570 and 89.948 s relative to first capture block. Peak RSSI -60 dBm C3 and -50 dBm DevKit. Both ended idle in RX.

| Group | Input | Source | Decoded commands | C3 / DevKit frames |
| --- | --- | --- | --- | ---: |
| 1 | DOWN | C439BE | 00 DOWN | 3 / 3 |
| 2 | DOWN | C439BF | 00 DOWN and 20 | 3 / 3 |
| 3 | DOWN | C439C0 | 00 DOWN | 2 / 2 |
| 4 | DOWN | C439C1 | 20 with DOWN-associated payload | 1 / 1 |
| 5 | UP | C439C2 | 20 with UP-associated payloads | 2 / 1 |

All decoded frames CRC-valid 1W. DOWN execute payload 0143C8000000. Companion payloads 02FF0143010C0000 on group 2, 02FF01430105FF00 on group 4, and 02FF0143000C0000 and 02FF01430005FF00 on group 5. No 00 decoded on groups 4 or 5. Device acceptance, range at each motor, and motor supply remain unverified. Next check supply at one upstairs motor and identify its individual isolator before testing association recovery. Private originals and derived frames in captures/local/hw028-groups-*.jsonl.

## HW-029 — Nearby group 3 DOWN check

2026-12-11 20:33:10 to 20:34:22 UTC. Repaired Situo, requested one DOWN tap on group 3 from near an upstairs blind with room to lower. All blinds left powered per operator, with supply assumed normal. No movement or sound reported. Both receivers used the HW-028 configuration, 868950104 and corrected 868994934 Hz. No ESP RF command. C3 10372 blocks at peak -71 dBm, DevKit 89 at peak -48.5 dBm. Both observed carrier, with zero gaps, wire fragments, drops or rearm errors. No decoder candidates with nominal settings or when reprocessing carrier-associated arms at 38000, 38400 and 38800 baud (normal polarity) and 38383 baud (inverted). Both stopped capture normally. HW-028 independently verified group 3 DOWN frames earlier. The press in HW-029 has no packet-level confirmation. Original and derived files under captures/local/hw029-nearby-*.jsonl.

## HW-030 — Situo group 3 PROG hold

2026-12-11 20:42:30 to 20:43:48 UTC. Operator performed one requested roughly two-second rear PROG hold on group 3, saw no definite LED indication and reported no jog, movement or sound. Downstairs remained powered. Upstairs power configuration was not confirmed. No ESP RF command, follow-up PROG press or enrollment action recorded. HW-029 receiver settings unchanged. C3 11427 blocks at peak -80 dBm, DevKit 210 at -60 dBm. One sustained cluster on each, spanning 2.754 and 2.544 s by block timestamps. No gaps, wire fragments, drops or rearm errors. Original and derived files under captures/local/hw030-prog-*.jsonl.

Standard decoder returned zero candidates at nominal and checked alternate bitrates and polarity. Offline prefix comparison groups capture blocks by RMT burst, joins pulse_bits(record, 38383, False), finds SYNC and runs uart_bytes on each following segment. Both recordings produced the same 32 prefixes including repeats (14 distinct). All had 1W CTRL0 and group 3 source C439C0 to 00003F. In observed order the stream included 39, 30, a series of short 20 payloads, 2E, and further 20 frames. The 20 series contains 0203050500 and 2E has candidate payload 00, matching the corresponding external J406 trace payloads. 39 and 30 are enrollment-related labels upstream. Their motor effects here are unverified. Keep sensitive 30 data in ignored original captures.

Every prefix contains all declared bytes and the first CRC byte, which agrees with crc_kermit. Neither receiver delivered a complete final UART byte for full CRC validation. The visible high-CRC bit prefixes for 2E agree with the calculated byte for the first five or six bits, then truncate or diverge. Report this as corroborated partial framing. The gesture produced the suspected RF sequence, while a programming window at the motor remains unconfirmed. Follow-up compared the expected high-CRC UART cell against the independently measured tails on both boards. The 2E copies agree on the first five or six bits and then end or diverge. There is no complete measured cell to validate, and filling it from the calculated CRC would provide no independent check. On both boards the first 2E arm ended about 2.497 s after the first 39 arm. These are receive callback times. Physical press and release times were not measured.

## HW-031 — Close-range Situo PROG repeat

2026-12-11 20:52:46 to 20:53:25 UTC. Requested the repaired Situo on group 3, 0.5 to 1 m from both receivers, one rear PROG hold of about two seconds. Operator confirmed completion and reported no LED indication, movement or sound. Exact distance and hold duration unreported. Both radios kept HW-030 settings. C3 5711 blocks, peak -52.5 dBm. DevKit 136 blocks, peak -47.5 dBm. Zero gaps, fragments, drops or rearm errors. Both recordings ended with capture inactive. No ESP RF command.

Each receiver decoded the same single CRC-valid 1W 39 frame (source C439C0, destination 00003F, payload 00). Offline burst-prefix comparison found matching first CRC bytes on 26 prefixes per receiver, including repeats, comprising four 39, four 30 and eighteen short 20. The 20 series again included 0203050500. No 2E prefix found this time. The carrier spans about 2.19 s on both boards, shorter than HW-030, whose first 2E completed about 2.50 s after the first 39 completion. This is consistent with the shorter RF sequence ending before the 2E portion. Actual button timing and cause are unverified. Keep sensitive data and originals under captures/local/hw031-prog-*.jsonl. No reason to infer a motor programming window from this capture alone.

## HW-032 — Situo PROG across all five groups

2026-12-11 21:02:24 to 21:04:15 UTC. Requested the repaired Situo 0.5 to 1 m from both receivers, one roughly two-second PROG hold per group in order, and five seconds of rest between holds. Operator completed groups 1 through 5. No LED flash during the holds. All front LEDs blinked once after group 5 release. Actual hold times, distance and any blind response unreported. Both receivers used HW-031 tuning. No RF command from the ESPs. C3 16101 blocks, peak -57.5 dBm. DevKit 657 blocks, peak -38.5 dBm. Zero gaps, fragments, drops or rearm errors. Both recordings ended with capture inactive.

Both decoders produced the same two CRC-valid frames, group 1 command 39 and group 5 short command 20 with payload 0203050900. The independent UART prefix comparison from HW-030 found the following per receiver. Counts include repeats and the fully decoded frames. All matched the first CRC byte. Times span the first through last prefix by receive callback.

| Group | Source | RF span | 39 | 30 | 20 | 2E |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | C439BE | 1.841 s | 4 | 4 | 16 | 0 |
| 2 | C439BF | 1.784 s | 4 | 4 | 14 | 0 |
| 3 | C439C0 | 1.764 s | 4 | 4 | 14 | 0 |
| 4 | C439C1 | 1.914 s | 4 | 4 | 16 | 0 |
| 5 | C439C2 | 2.678 s | 4 | 4 | 20 | 4 |

Group 5's four partial 2E copies ended at relative 2.497, 2.519, 2.543 and 2.567 s on both receivers. First 2E completion relative to the first recorded frame is consistent with the earlier group 3 result in HW-030. The grouped frames and single LED flash support comparing the longer handset sequence across groups. They do not measure actual hold time or show that group 5 has an exclusive behavior. No full 2E CRC. Private originals and derived frames under captures/local/hw032-prog-*.jsonl. In a separate follow-up, the operator reported that holding PROG for about three seconds lights the selected group LED indication on all five groups. The operator later observed that continuing to hold PROG until about seven to eight seconds turns off the LEDs. No synchronized RF recording accompanied these observations. The LED transitions do not establish the RF commands sent at those times or a motor reset. The documented J4 io Protect reset includes a preceding double power interruption.

## HW-033 — Long group 3 PROG hold

2026-12-11 21:19:04 to 21:19:58 UTC. Repaired Situo on requested group 3. Requested one hold until LED 3 extinguished and ten seconds of follow-up. Operator confirmed completion. Actual press duration, LED timing, distance and any motor response unreported. Both receivers used HW-032 tuning. C3 7908 blocks, peak -51 dBm. DevKit 554 blocks, peak -43 dBm. Zero gaps, fragments, drops or rearm errors. Both recordings ended with capture inactive. No ESP RF command.

Both receivers independently decoded the same CRC-valid group 3 2E with payload 00. In the first RF sequence, prefix analysis (HW-030 method) gave 39, 30 and short 20, four 2E copies at 2.496 to 2.571 s (the last fully decoded), then 20 bursts about every 250 ms. From 7 to 8 s after the first packet, the only decoded prefixes were 20 with advancing fourth payload bytes 1B through 1E. The primary sequence ended with two 20 prefixes carrying 020305FF00 around 10.07 to 10.09 s. Times derive from receiver callbacks, independent of physical button and LED timing. Undecodable traffic cannot be excluded.

Both recordings also contain a separate short same-source sequence at 13.95 to 14.24 s with 39, 30 and 20, without 2E. Operator input generating that sequence is unidentified. Across both sequences each board yielded the same 104 prefixes with matching low CRC bytes, including repeats (84 of 20, eight each of 39 and 30, four of 2E). Store originals and derived results under captures/local/hw033-prog-*.jsonl. No separate command identified around the previously reported 7-to-8-second LED change. Motor programming state remains unverified.

## HW-034 — Blind 5 double power cut

2026-12-11 22:24:04 to 22:25:49 UTC. The operator reported blind 5 fully lowered, the only motor powered, with supply confirmed and an individual mains switch. Requested at least 15 s ON, OFF 2 s, ON 7 s, OFF 2 s and leave ON. The operator confirmed that blind 5 gave a brief back-and-forth jog after the final switch to ON. No PROG step requested or ESP RF command issued.

The two receivers used HW-033 tuning. C3 15171 blocks, peak -96.5 dBm. DevKit two blocks, peak -98.5 dBm. Zero carrier-high samples, decoded candidates, gaps, fragments, drops or rearm errors. Both captures stopped normally. No detectable RF on the monitored channel. Observation of motor motion is independent of RF reception. Original and derived files under captures/local/hw034-power-*.jsonl.

## HW-036 — Blind 5 discovery after power-cut jog

2026-12-11 22:39:49 UTC. Operator reported blind 5 was the only motor powered and confirmed its jog after the final ON. DevKit RX started before the power sequence. Triggered one C3 command \`bench scan 0x50 32 other\` on receipt of the chat cue. Physical jog to TX interval unmeasured. Same hardware hashes and PHY as HW-023, 868950104 Hz transmit and corrected 868994934 Hz DevKit receive. PA byte 0x50 and 32-byte preamble. No PROG, retries or enrollment follow-up.

DevKit independently decoded CRC-valid 2W 28 from 2D213C to 00003B, then CRC-valid 2W 29 from A38F05 addressed to 2D213C with payload 0440A38F0502DC036E. End callbacks differ by about 1.194 s. This is the first local discovery response. The operator also confirmed that blind 5 made one additional up/down jog after the discovery request, distinct from the jog on the final power restoration. With only blind 5 powered per operator, A38F05 is attributed to that motor. Physical jog timing relative to the reply was not measured. Response was recorded by the independent same-channel receiver. C3 armed alternate RX 4540 us after probe return and completed 143 visits per alternate channel. Saved 150 blocks on 869849884 and 157 on 868249878, spanning 285 visits. No decoded C3 candidates. No gaps, drops, fragments or rearm errors on either board. Both verified idle RX at original tuning.

Preserve captures/local/hw036-discovery-c3.jsonl and hw036-armed-devkit.jsonl and their derived frame files. The trial shows discovery succeeds after the specific power sequence. It does not establish duration of the discoverable state, motor key or enrollment, stored travel limits, or whether the existing Situo is accepted.

## HW-037 — Same-channel discovery repeat

2026-12-11 22:45:05 UTC. Operator reported the blind 5 power-cut jog. DevKit RX running before the cue. Single authorized C3 `bench scan 0x50 32 same` at 868950104 Hz. Jog-to-transmit latency unmeasured. C3 armed RX 4544 us after probe return and recorded 288 blocks in one two-second window on the transmit channel. DevKit at 868994934 Hz recorded three blocks. Neither capture had gaps, fragments, reported drops or rearm errors. Both boards verified idle in RX afterward.

Nominal decoding returned no candidates. Reprocessing the DevKit recording with a 37600-baud decoder override recovered the exact CRC-valid 28 from 2D213C to 00003B seen in HW-036. This override only changes offline run rounding and is not a measured baud rate. No reply decoded on either board. C3 peak -98.5 dBm and no carrier-high samples. No retries, PROG, pairing or movement commands. Operator reported two jogs in the trial, one after the power sequence and another after the probe. The physical response was observable even though neither receiver decoded a reply. The repeat verifies that the C3 stayed on the requested channel, without a reply available for comparing the two receivers. Originals and derived files under captures/local/hw037-*.jsonl.

## HW-038 — Operator-observed short PROG response

Following HW-037 the operator repeated the blind 5 power sequence without ESP discovery. Blind 5 jogged once after the power sequence. About 30 seconds later the operator briefly pressed PROG on the Situo and blind 5 jogged again. The operator confirmed group 5. A subsequent ordinary UP press on group 5 caused no movement, so MY/STOP was not tested. No synchronized RF recording for either press. The short PROG produced a motor-side response, while ordinary operation is still unverified. Capture a repeat UP press before inferring an enrollment change.

## HW-039 — Verified group 5 UP after short PROG

2026-12-11 22:52:05 to 22:52:43 UTC. Requested one ordinary UP tap on Situo group 5 following HW-038, with only blind 5 powered. Operator confirmed the press caused no movement or sound. Both ESPs received at HW-038 nominal channel settings (same as HW-037). C3 5448 blocks, peak -55.5 dBm. DevKit 75 blocks, peak -54 dBm. No gaps, fragments, drops or rearm errors. Both captured CRC-valid 1W frames from C439C2, one 00 with UP payload 014300000000 and two companion 20 packets with payloads 02FF0143000C0000 and 02FF01430005FF00. No ESP RF command. Original and derived files under captures/local/hw039-up-*.jsonl. A valid UP packet reached both receivers, with no motor response reported.

## HW-040 — Recorded short PROG repeat on blind 5

2026-12-11 22:55:21 to 22:57:23 UTC. Blind 5 isolated. Operator reports same response as HW-038, with a jog after short group 5 PROG and no reaction to subsequent UP, simultaneous UP+DOWN, and UP. Approximate requested delay from final ON to PROG was 30 s. Actual switch and jog times were not measured. No ESP RF command. Both receivers used HW-039 configuration and stopped successfully. C3 17387 blocks, peak -64.5 dBm. DevKit 265 blocks, peak -49.5 dBm. Zero gaps, fragments, drops or rearm errors.

There were four RF clusters in the reported input order. Relative to the first cluster the C3 onsets were 0, 5.984, 14.111 and 15.860 s. All recovered frames were 1W from C439C2 to 00003F. Both receivers fully decoded 39 and 30 during short PROG. UART prefix extraction with matching low CRC bytes showed four copies each of 39 and 30, and four short 20 including the FF-ending payload. No 2E in the short tap. The first UP cluster had four 00 prefixes carrying 014300000000 on each receiver and a complete companion 20 on both. In the UP+DOWN cluster, both recovered only 20 prefixes with 02FF0143040C0000 and 02FF01430405FF00. The final UP cluster included a complete CRC-valid 00 with the expected UP payload on both receivers. The capture demonstrates a valid UP transmission and no observed movement after the short PROG jog. It does not identify whether or how motor enrollment changed. Keep captured 30 data private. Original and derived files under captures/local/hw040-sequence-*.jsonl.

## HW-041 — Pairing firmware passive bring-up

2026-12-12. C3 COM4 app-only flash from feature/single-motor-pairing (based on bdab810 plus working-tree pairing changes), ELF SHA-256 a0dc0b96601f4c45e8dc8b0f9aabc47502a3fe7bafc6a8be9f57873ad9c45cfc. esptool verified the application hash. The partition table matched the previous build and was left in place, along with bootloader and NVS. USB info reported bench_pair true. Three seconds of background capture at 868950104 Hz saved 429 blocks with no dropped blocks, wire fragments or rearm errors. C3 idle RX after capture. DevKit unchanged, idle RX at 868994934 Hz. No RF command or pairing trial. Recording in captures/local/hw041-pairing-build-passive.jsonl. All three builds and their profile checks passed, five native tests and 26 host tests passed. Temporary host NVS mock passed for key reuse, target mismatch, failed commit and confirmed save.

### Offline check of Situo rolling counters

2026-12-12. CRC-valid ordinary 1W group 5 frames from C439C2 showed candidate sequence counter 42207 in HW-024, 42260 and 42261 in HW-028, 42507 to 42509 in HW-039, and 42516 and 42521 in HW-040. The observed progression contains no backward jump or wrap. Earlier counters when the motor last accepted a command and the motor's stored counters remain unavailable. Local chronology cannot exclude pre-existing desynchronization or a changed association. [Home IO Control ADR 0120](https://github.com/laberning/home_io_control/blob/b6a4bf76cb7edeea0d6580c344ec0574b432d469/docs/adr/0120-a-one-way-counter-that-wraps-is-lost-to-a-somfy-receiver.md) reports acceptance of forward jumps up to 32000 and rejection across wrap on an Izymo dimmer. This is not a measured J406 window. Separate local input fault confirmed before the repair in HW-026. No RF or memory writes for this check.

## HW-042 — First isolated pairing attempt

2026-12-11 23:33:06 UTC (2026-12-12 local). Operator confirmed blind 5 as the sole powered drive and reported its jog after the cut. One C3 `bench pair 0x50 A38F05` using HW-041 firmware. Same corrected DevKit monitoring as HW-036. DevKit decoded outgoing 28 from 2D213C to 00003B and CRC-valid 29 from A38F05 to 2D213C. Reply callback followed request callback by 29.578 ms. No 31, 32 or 33 observed. The C3 timed out after eight seconds and reported confirmed false, saved false. Pairing did not reach confirmation. The firmware should already have prepared a pending local key before discovery. Neither runtime NVS contents nor motor storage read back. Both boards returned to idle RX. No movement command or retry. The operator later confirmed there was no second jog after the discovery request.

The C3 status target text had extra characters. The result encoder passed seven input bytes instead of the three-byte node size, causing an out-of-bounds read and write confined to response formatting after the exchange. Corrected in the pairing worktree, unflashed. The outbound discovery and inbound reply addresses are established from the independent capture. Reprocessing the captured DevKit reply runs at the C3 pairing adapter's 1 MHz tick rounding and 38383 baud recovered 29 with either floor or ceiling conversion. That comparison does not measure what the C3 received. Pairing uses GDO2 and transaction capture, while the verified diagnostic path uses GDO0 and partial RMT capture. The cause of the C3 reply miss is unresolved. Inspect the pairing receiver offline or passively before repeating. Originals and derived recordings in captures/local/hw042-*.jsonl.

## HW-043 — Passive C3 pairing receive path

2026-12-11 23:38:13 to 23:39:28 UTC (2026-12-12 local). App-only C3 flash from feature/single-motor-pairing with target output fix and new passive receive command, ELF SHA-256 4be695819a0ebe586474519d666e8b58b9a296d8065540aec4c38b97c2194322. All three builds, profile checks and 31 tests passed. C3 GDO2 used the live pairing adapter native 1 MHz RMT receiver, with TX channel omitted. DevKit RX unchanged. Requested two group 5 UP taps about five seconds apart. Operator confirmed completion. No ESP RF command and no motor response reported for this test.

Both receivers decoded four identical CRC-valid frames from C439C2, two UP execute frames and two accompanying 20 frames. The two UP command timestamps on each receiver were about 5.28 s apart. C3 266 blocks over 147 completed arms with 98 zero-word arms, largest nonempty arm 2179 words. Zero words may reflect overflow or an empty capture. The adapter does not distinguish them yet. DevKit 327 blocks. Neither capture had gaps, dropped records or wire fragments. Sampled peaks -70 dBm C3 and -50 dBm DevKit. Both stopped and returned to their original idle RX.

GDO2 and the RMT topology can receive normal Situo traffic with the radio already listening. This passive test leaves the immediate TX-to-RX transition, buffer saturation, and live motor reply decoding unresolved. Instrument the discovery-only path to examine capture results after TX before another pairing attempt. Keep originals and derived files under captures/local/hw043-*.jsonl.

## HW-044 — Traced fixed-channel discovery after TX

2026-12-11 23:51:42 UTC (2026-12-12 local). Tracing build on C3 COM4, ELF SHA-256 1652a3f07347fd86d7fbf9b39f0ff9e4c8167c3c04bde662a7b63459a36dfb4a. All firmware profiles and 31 tests passed. App-only flash, matching startup tuning. Initial monitor timed out before the operator returned, without triggering RF. Rearmed as hw044b. Operator confirmed power-cut jog on isolated blind 5. One `bench trace 0x50` (32-byte preamble, 868950104 Hz) with chat-trigger delay unmeasured. No pairing or movement command.

C3 reported CRC-valid 29 from A38F05 addressed to 2D213C, byte-identical to the DevKit's decoded reply (payload 0440A38F0502DC046C). DevKit used corrected 868994934 Hz. Its capture did not yield a complete CRC-valid 28 this time, even over multiple offline decoder bitrates. Both boards returned to idle RX. No wire gaps or fragments. The operator later confirmed there was no second jog after the discovery request.

C3 RMT armed 124 us after TX completion as measured by host timer calls on the C3. First two completed arms both reported 2229 words, one over the software limit, and the live receive adapter discarded each whole capture. The third reported 323 words, completed 691813 us after TX and produced the valid reply. The debug raw budget of 4096 words saved the first arm and part of the second, so no raw third arm was saved. The final C3 result still contains the fully decoded third-arm packet. This establishes that receive at this channel works after the TX handoff and that long noisy arms can fill the buffer. It does not show whether the earlier HW-042 motor reply fell in a discarded C3 arm. Next preserve decoding across saturated buffers, preferably with bounded partial reception and a regression test spanning a buffer boundary. Private originals and derived files under captures/local/hw044b-*.jsonl.

## HW-045 — Continuous C3 receiver discovery trial preflight

2026-12-12 local. Flashed the C3 app on COM4, bench ELF SHA-256 8ee89a6766665b282424946ef7cbeb103183978649fabd10fdc55e68dfe09ee3. DevKit stayed at 868994934 Hz. The operator reported one unexpected jog before performing the double power cut. The C3 trigger was absent and the discovery command had not run. The available DevKit recording had 11 raw blocks and yielded zero frames at 38.4 ksym/s. The moving blind and cause were unconfirmed. Keep this observation separate from the deliberate power-cut discovery trial. Raw passive capture under captures/local/hw045-armed-devkit.jsonl.

After rearming as hw045b, the operator reported blind 5's jog following the deliberate double power cut. At 00:04:07 UTC the host triggered one traced discovery-only request at 868950104 Hz. The C3 armed GDO2 RX 126 us after TX completion and processed 143 callbacks, of which 139 were partial, with zero detected queue gaps. The trace saved its first 4096 RMT words. The C3 timed out without a discovery reply. The DevKit's nine saved blocks yielded no independently decoded request or reply at nominal settings or 38.4 ksym/s. Both captures closed normally and the C3 reported restored ordinary RX. This verifies chunk delivery on hardware. Successful hardware decoding of a reply across chunks remains to be verified. No pairing was tried. Originals are under captures/local/hw045b-*.jsonl.

## HW-046 — Passive comparison with continuous C3 RMT reception

2026-12-12 00:05:54 to 00:07:17 UTC. C3 COM4 at 868950104 Hz, ELF SHA-256 8ee89a6766665b282424946ef7cbeb103183978649fabd10fdc55e68dfe09ee3. DevKit stayed at 868994934 Hz. The operator tapped group 5 UP twice about five seconds apart on the repaired original Situo. No ESP transmission, power cut or PROG command.

Host decoding found three byte-identical CRC-valid frames from C439C2 on both boards (counters 42539, 42540 and 42542). The DevKit also decoded counter 42538. The C3 delivered 10666 blocks across 5382 callbacks, with no gaps or dropped blocks reported. Each matching C3 burst delivered a partial callback before its final callback. Each frame decoded from its final callback alone, so the trial verified preservation of real RF after a full receive chunk. It did not demonstrate a frame split across callbacks or a valid 2W reply accepted by the live firmware decoder.

The C3 restored the original idle RX settings. The host timed out because the capture summary omitted a comma between the dropped and chunks fields. The malformed response is retained as a wire fragment. Both boards' original captures and derived frames are under captures/local/hw046-*.jsonl.

Follow-up hw046b fixed the missing comma, rebuilt all profiles, passed symbol checks and 31 tests, and flashed the C3 app on COM4. Installed ELF SHA-256 71cf3afc48411250d4b523451849744c6e50717c9e4976c6ff9dfdeb7ebf5cd9. A 75-second passive capture with no requested remote input completed normally with a parseable summary, 10697 blocks, 5375 callbacks, zero dropped blocks and zero detected RX gaps. The C3 restored idle RX. No TX. Raw data under captures/local/hw046b-direct-c3.jsonl.

## HW-047 — On-device decoding across partial callbacks

2026-12-12 00:15:13 to 00:16:28 UTC. C3 COM4 at 868950104 Hz with 48-word passive diagnostic callbacks, ELF SHA-256 943c804aacfd2ba2f8869cab1c203a7db0e82ee5a2ca86644c3a152daaf8d88b. DevKit stayed at 868994934 Hz. The operator tapped group 5 UP twice about five seconds apart. No ESP TX, power cut or PROG command.

C3 processed 26807 callbacks across 169 arms with zero detected RX gaps. It counted five CRC-valid split frames. The USB diagnostic only preserved the last because pending reports could overwrite each other in the single USB output buffer. The surviving frame was captured in burst 82, callback 10258, and matched the independent DevKit decode byte for byte (source C439C2, command 20, counter 42548). DevKit decoded five CRC-valid frames. Both receivers completed and restored idle RX. Raw DevKit and C3 diagnostic records are under captures/local/hw047-*.jsonl.

The C3 now drains pending output during split capture and counts a report dropped if the USB buffer is still occupied. Rebuilt, passed profile checks, flashed app-only and confirmed idle RX on ELF SHA-256 4335d731e38957a44e9a0a13abf742f3be8ff99ee08af5d8c156efd76f9ae395. Streaming several reports was not rechecked with the remote. The next controlled test is discovery only on isolated blind 5, with the DevKit capturing the outgoing request and the C3 listening for the reply.

## HW-048 — Verified discovery-only request and reply from blind 5

2026-12-12 00:18:35 UTC (01:18:35 local). The operator reported the deliberate double-power-cut jog with only blind 5 powered. The C3 bench build on COM4, ELF SHA-256 4335d731e38957a44e9a0a13abf742f3be8ff99ee08af5d8c156efd76f9ae395, ran one traced discovery-only request at 868950104 Hz. The independent DevKit captured a CRC-valid request 28 from 2D213C to 00003B and a CRC-valid reply 29 about 806 ms later by callback timestamps, using 868994934 Hz. The reply hex d1002d213ca38f05290440a38f0502dc0abe6495 from A38F05 to 2D213C matched the live C3 result byte for byte.

The C3 armed GDO2 RX 126 us after TX completion. It processed 58 callbacks, 56 partial, with zero detected RX gaps. The raw trace retained the first 4096 words, before the reply, so the exact callback boundary for the reply cannot be reconstructed. Both boards completed capture. This meets the discovery-only verification criterion after HW-047. No pairing command was issued. Originals under captures/local/hw048-*.jsonl.

## HW-049 — Addressed pairing timed out after blind 5 replied

2026-12-12 00:20:47 UTC (01:20:47 local). Only blind 5 powered per test setup, operator reported the deliberate double-power-cut jog. One addressed pairing attempt from C3 COM4 with ELF SHA-256 4335d731e38957a44e9a0a13abf742f3be8ff99ee08af5d8c156efd76f9ae395 at 868950104 Hz. DevKit monitor at 868994934 Hz decoded a CRC-valid outgoing request 28 identical to HW-048, followed about 494 ms later by a CRC-valid reply 29 from A38F05 to 2D213C. No valid follow-up, challenge or key confirmation was observed. The C3 timed out after eight seconds, with confirmed and saved both false. No retry or movement request.

The reply's source, destination, command and CRC satisfy the static checks in iohc_accept_reply in firmware/components/iohc_controller/exchange.c for IOHC_WAIT_DISCOVERY. The build used in HW-049 exposed only the final result, so this trial cannot distinguish a missed decode from failure after an accepted reply. The HW-050 build adds callback counts and gaps, valid frame and acceptance events, and follow-up TX outcomes. Keep frame payloads private during any key exchange. Raw originals under captures/local/hw049-*.jsonl.

## HW-050 — Pairing diagnostics bring-up and isolated blind 5 trial

2026-12-12 local. Windows enumerated the SuperMini on COM4 as native USB Serial/JTAG (303A:1001). esptool confirmed ESP32-C3 revision v0.4 with 4 MB embedded flash and an eFuse MAC ending in `2D:21:3C`, matching the USB device and the controller observed in HW-049. Rebuilt `supermini-bench` from `55a1097` with ESP-IDF 5.5.6. The installed partition table matched the build. Used esptool 4.14.0 with `@app-flash_args` and verified the application write at `0x10000`. The app-only write preserved the bootloader, partition table and NVS.

USB reported the rebuilt ELF SHA-256 `40442a6c80624734689e3c7a04cc1fdfa50d432619288f51ec3332e3f634186b`, `bench_pair: true`, radio and capture ready, and idle RX (MARCSTATE `0x0d`, capture inactive) at 868950104 Hz. The unchanged receive-only DevKit on the direct CP210x path recorded in HW-049 at 921600 baud matched its prior ELF and confirmed idle RX at 868994934 Hz. The rebuilt bench image checksum and validation hash passed. All three existing local firmware artifacts passed profile checks. Five native and 26 host tests passed. No RF command during bring-up.

At 08:00:11.814 UTC (09:00:11.814 local), with the trial authorized for isolated upstairs blind 5, the host recorded the operator's double-power-cut jog cue and issued one `bench pair 0x50 A38F05`. The DevKit capture and C3 command session were armed before the cut. The DevKit decoded one CRC-valid `0x28`, byte-identical to HW-049, from two blocks in one burst. It decoded no `0x29` or later pairing traffic. The recording had zero sequence gaps, wire fragments, dropped blocks or rearm errors. Offline replay from 37600 to 39200 symbols/s in 400-symbol/s steps also decoded no reply. The DevKit listened on the corrected discovery channel with carrier-gated capture.

The C3 logged only discovery (phase 1). TX returned `sent` and RX armed 911 µs after TX. It processed 585 callbacks, 578 partial, with zero empty callbacks and zero detected gaps. It counted zero CRC-valid, addressed or discovery candidates and accepted no reply. No follow-up stage was reached. The eight-second attempt returned `timeout` with `confirmed=false`, `saved=false`, `diagnostic_complete=true` and `stages_omitted=0`. Both boards confirmed idle RX at their preflight tuning. No movement test or retry.

The trial stopped while waiting for discovery. With no independently decoded reply, it remains unknown whether the motor replied in HW-050. HW-049 had a valid reply on the monitor, so its failure remains unresolved. A future authorized trial needs a monitor-confirmed `0x29` to distinguish a C3 decode miss, a protocol rejection and a later send failure. Original captures and the bench helper remain private under ignored `captures/local/hw050*`.

## HW-051 — Second instrumented blind 5 attempt

2026-12-12 08:03:51.894 UTC (09:03:51.894 local). One separately authorized `bench pair 0x50 A38F05` after the operator reported the isolated blind 5 power-cut jog. Both boards armed before the cut and used the same firmware, ports and tuning as HW-050. No separate discovery probe on this cycle. The time recorded is the host cue, and the time of the physical jog was not measured.

The DevKit decoded one CRC-valid request `0x28`, byte-identical to HW-049 and HW-050. Its four capture blocks had zero sequence gaps, drops, wire fragments or rearm errors. Two blocks contained the request. The other bursts were 6.146 s before and 2.030 s after the request callback, each with no nominal io-homecontrol sync or decodable frame. A replay sweep from 37600 to 39200 symbols/s found no reply.

The C3 logged only the discovery stage. TX returned `sent` and RX armed after 910 µs. Of 582 callbacks, 575 were partial, with zero empty callbacks and zero detected gaps. It recorded zero CRC-valid candidates and no acceptance. The result was `timeout`, with `confirmed=false`, `saved=false`, `diagnostic_complete=true` and `stages_omitted=0`. Both boards confirmed idle RX at their preflight tuning. No movement test. Originals and helper are private under ignored `captures/local/hw051*`.

HW-050 and HW-051 both transmitted the same request as HW-049 and ended before reply acceptance. Neither had an independently decoded `0x29`, so the C3 failure in HW-049 remains unresolved. Pause pairing. The next suggested experiment, subject to separate authorization, is one discovery-only trial after a fresh isolated jog with a recorded cue and an independent monitor, to test whether the valid reply seen in HW-048 can be reproduced under the current bench conditions.

## HW-052 — Passive blind 5 Wi-Fi relay trial

2026-12-12 15:50:33 to 15:51:15 UTC (16:50 local). The operator confirmed only blind 5 was powered and that nobody was observing the blind. Both RF boards started passive capture before the relay command, with the same firmware, ports and tuning as HW-051. The relay initially reported ON. The sibling client ran one power sequence and acknowledged OFF, ON, OFF, ON. Time between acknowledgments was 2.138 s, 7.154 s and 2.113 s. Final ON was acknowledged at 15:50:44.699 UTC, and a separate status read also reported ON with GPIO25 high. The timing measures host receipt of the acknowledgments. Relay contacts, motor voltage and the physical jog were unobserved.

Both receivers recorded for about 30 s after final ON and returned to idle RX. The C3 saved 8144 raw blocks with no sequence gaps, wire fragments, dropped blocks or rearm errors. The carrier-gated DevKit saved no blocks. Neither receiver decoded an io-homecontrol frame. No discovery, pairing or other C3 RF command was issued. This verifies the relay command and reported-state path. It leaves the physical response unknown, consistent with HW-034, where the operator saw a jog without a decoded RF frame. Raw files and relay timestamps are private under ignored `captures/local/hw052b*`.

The next separately authorized active experiment can use one discovery-only request at a measured delay from final ON. A CRC-valid reply from blind 5 would verify discoverability after the sequence. A physical observation is needed to verify the jog.

## HW-053 — Relay-timed discovery reply from blind 5

2026-12-12 15:54:44 to 15:55:02 UTC (16:54–16:55 local). One separately authorized discovery-only request after the Wi-Fi relay power sequence on isolated blind 5. The DevKit was capturing and the C3 command session was ready before the cut. The relay initially reported ON and acknowledged OFF, ON, OFF, ON. Consecutive acknowledgment intervals were 2.234 s, 7.121 s and 2.157 s. Final ON was acknowledged at 15:54:55.593 UTC. The host issued `bench trace 0x50` 5.016 s after that acknowledgment by its monotonic clock. The physical jog and exact on-air time relative to the relay acknowledgment were unmeasured.

At the established tuned frequencies (C3 868950104 Hz, DevKit 868994934 Hz), the DevKit decoded one CRC-valid request `0x28`, identical to HW-051, followed by one CRC-valid reply `0x29` from blind 5 (A38F05) to the C3. The receive callbacks were 726.456 ms apart. Both boards decoded the reply byte for byte. The DevKit captured six blocks with no sequence gaps, wire fragments, dropped blocks or rearm errors. The C3 armed GDO2 RX 128 µs after TX and processed 53 callbacks, 51 partial, with zero empty callbacks and zero detected gaps. Its saved trace reached the 4096-word limit.

Offline RSSI check. The DevKit sample for the final block of the decoded reply came 2.339 ms after its receive callback and reported −97.5 dBm with carrier low. The corresponding HW-049 sample came 2.540 ms after callback with carrier high and reported −87.5 dBm. These delayed samples do not establish the reply power during the frame or the link margin at the C3. Moving only the independent monitor nearer the motor is the first proposed placement comparison. Keep C3 position, power and relay timing fixed for that comparison.

Both boards returned to idle RX. The relay reported ON on a separate final status read. No pairing, movement or additional request. This establishes that blind 5 answered discoverably after the relay sequence at the measured host delay. A separately authorized pairing trial can use the same delay with the DevKit monitor and C3 `pair_stage` logging to locate any stall after discovery. Originals and the relay timing helper are private under ignored `captures/local/hw053*`.

## HW-054 — Relay-timed pairing stopped at discovery

2026-12-12 16:26:40 to 16:27 UTC (17:26–17:27 local). One separately authorized pairing command for isolated blind 5 (A38F05), after the same relay sequence and nominal five-second delay as HW-053. Both radio sessions were ready before the sequence. Relay acknowledgment intervals were 2.088 s, 7.171 s and 2.185 s. Final ON was acknowledged at 16:26:52.219 UTC. The host issued `bench pair 0x50 A38F05` 5.000 s afterward by its monotonic clock. The physical jog and command-to-air latency were unmeasured.

The DevKit decoded one CRC-valid request `0x28`, byte-identical to HW-053, in two capture blocks. It captured no additional burst or decoded reply on that channel. No sequence gaps, wire fragments, dropped blocks or rearm errors. Both commands specify a 32-byte initial preamble and call the same send/RX loop in `firmware/components/iohc_controller/radio.c`. The two trials establish matching decoded bytes at the monitor.

The C3 logged only the initial stage with `tx_result=sent` and `rx_armed=true`. Stage diagnostics measured 910 µs from send-routine completion to RX arm. It processed 575 callbacks, 553 partial, with zero empty callbacks and zero detected gaps. It recorded zero CRC-valid candidates, accepted no frame, and sent no follow-up. The result was `timeout` with `confirmed=false`, `saved=false`, `diagnostic_complete=true` and `stages_omitted=0`. Both boards confirmed idle RX at their preflight tuning and the relay still reported ON. No movement test or retry. Originals and helper are private under ignored `captures/local/hw054*`.

The five-second host delay yielded a reply in HW-053 and no decoded reply in HW-054. The trial does not distinguish an unheard request, an unanswered request, or a reply missed by both monitors. The HW-049 stall remains unresolved. Before another pairing attempt, improve independent RF observation near the motor and establish whether discovery is repeatable with a separately authorized discovery-only baseline.

## SW-013 — Offline check of the first directed pairing frame

2026-12-12. Decoded the original HW-049 DevKit recording and fed its CRC-valid A38F05 discovery reply into the current native controller after `iohc_begin_pairing(..., false, ...)`. The controller accepted the reply for blind 5, ignored it for a different selected motor and generated the directed `0x31`. The complete generated frame matched the J406 reference layout after substituting our addresses and calculating CRC independently with the Python decoder. The five native tests passed, including the byte comparison against the public J406 case and a mock exchange with a blocked follow-up. The local replay is under ignored `build/hw049-offline/`. No hardware or RF action.

The frame source is `create_key_init()` in the [pinned Home IO Control source](https://github.com/laberning/home_io_control/blob/b6a4bf76cb7edeea0d6580c344ec0574b432d469/components/home_io_control/proto_commands.cpp). The [public J406 pairing report](https://github.com/laberning/home_io_control/issues/19) logs the same start and low-power flags and an empty `0x31` body. It records `0x28` at 868.95 MHz and `0x31` at 869.85 MHz in that successful session. The report does not establish a required channel for blind 5. The local bench uses one channel and skips discovery confirm, while the [pinned upstream discovery flow](https://github.com/laberning/home_io_control/blob/b6a4bf76cb7edeea0d6580c344ec0574b432d469/components/home_io_control/pairing_engine.cpp) has a configurable directed `0x2C` confirm before key initiation. Neither difference can explain an attempt that stops before accepting `0x29`.

No local trial has independently recorded an outgoing `0x31`. To verify the next step on hardware, correlate a monitor-confirmed `0x29` with C3 reply acceptance and independent capture of the directed follow-up. Compare the emitted bytes, frequency, preamble and response timing to a known-good two-way session. Preserve raw pairing captures privately.

## HW-055 — Linux blind 5 passive preflight blocked at host access

2026-12-12. Linux USB sysfs enumerated the C3 native USB Serial/JTAG device (`303a:1001`) and the DevKit CP2102 bridge (`10c4:ea60`). Neither USB serial driver was bound. The running kernel reported `7.1.5-arch1-2`, and the visible module tree contained `7.3.8-arch1-1`, including `cdc_acm` and `cp210x`. No `ttyACM*` or `ttyUSB*` device was exposed to the session, and `PYTHONPATH=host python3 -m iohc_toolkit ports` returned `[]`. All 26 host tests passed with pySerial 3.5. Board firmware, tuning, RX state and capture statistics remain unverified.

The session denied IPv4 TCP socket creation, and the current relay address was unavailable. Relay status, motor isolation and antenna placement remain unverified. No motor power changes or RF transmissions occurred. Resume with both USB serial devices exposed and LAN access to the relay, then complete the [passive preflight](HANDOFF.md#passive-preflight) before requesting authorization for one discovery-only trial.

After the laptop reboot, the running kernel matched the `7.3.8-arch1-1` module tree. `cdc_acm` bound to the C3 and registered `ttyACM0`, and `cp210x` bound to the DevKit and registered `ttyUSB0`. Both devices were visible in `/sys/class/tty`, but the session's `/dev` mount omitted their device nodes, so `iohc ports` still returned `[]`. IPv4 TCP socket creation was still denied. No power changes or RF transmissions occurred during the retry.

After resuming with per-command approval, the host exposed both ports and the operator account had `uucp` access. The C3 reported `supermini-bench` and ELF SHA-256 `40442a6c80624734689e3c7a04cc1fdfa50d432619288f51ec3332e3f634186b`. Initial DevKit requests timed out. A persistent connection read the ESP32 ROM boot output at 115200, waited three seconds from open, switched to 921600 on the same connection, and then verified `devkit-rx` ELF SHA-256 `9bb669b6ad7dba94dc5d4959c6bd1b44ba1fc50b5762fabd7b8d3a09c76f9528`. Both radios were ready in idle RX (`marcstate=13`), at 868950104 and 868994934 Hz respectively, with capture inactive. The relay's read-only status reported ON.

## HW-056 — Linux timed discovery at the Windows bench placement

2026-12-12 20:56 UTC. The operator confirmed only blind 5 was powered and authorized the relay sequence and one discovery transmission. Both boards stayed at the Windows bench placement by operator choice. Distances and antenna angles were unmeasured. The operator reported one jog during the run, with no jog timestamp recorded.

The DevKit was capturing and the C3 command session was open before the cut. The relay acknowledged OFF, ON, OFF, ON, with intervals of 2.143 s, 7.031 s and 2.051 s. At 20:56:24.941 UTC the final ON was acknowledged. The host issued `bench trace 0x50` 5.000 s afterward by its monotonic clock. The DevKit decoded one CRC-valid `0x28` in two blocks. Five later bursts had callbacks 647–728 ms after the request callback, with no decodable frame or attribution to blind 5. The DevKit recorded seven blocks with zero drops, sequence gaps, wire fragments or rearm errors.

The C3 returned `timeout`. It armed RX 129 µs after TX and processed 142 callbacks, 137 partial, with zero empty callbacks and zero detected gaps. Its saved trace reached the 4096-word limit. Neither receiver decoded an A38F05 `0x29`. Both returned to idle RX with capture inactive, and a separate read confirmed the relay reported ON. No pairing, movement command or retry. Originals and derived decodes are private under `captures/local/blind5-2026-12-12T205610.426382+0000/`, with the private runner at `captures/local/blind5_timed_discovery.py`. The close-range comparison and the HW-049 pairing stall remain open.

## HW-057 — Linux close-range timed discovery

2026-12-12 21:02 UTC. Both ESP32 and CC1101 assemblies were approximately 2–3 m from blind 5 per the operator. Antenna angles were unrecorded. The operator confirmed isolation, authorized one relay sequence and one discovery transmission, and reported a single jog. The same firmware, tuning and PA byte as HW-056 were used. Both radios passed idle RX and inactive-capture preflight, and the relay reported ON.

The relay acknowledged OFF, ON, OFF, ON at intervals of 2.146 s, 7.423 s and 2.239 s. Final ON was acknowledged at 21:02:27.130 UTC. The host issued `bench trace 0x50` 5.000 s afterward. The C3 timed out after arming RX 128 µs after TX and processing 141 callbacks, 140 partial, with zero empty callbacks and zero detected gaps. Its saved trace reached the 4096-word limit.

The DevKit recorded ten blocks with zero drops, sequence gaps, wire fragments or rearm errors. Its first burst shared a contiguous 287-bit run with the CRC-verified HW-056 request capture at the nominal decode setting. Eight subsequent bursts had callbacks 670–694 ms after the first callback. No CRC-valid request or reply decoded on either board at the recorded bitrate or during an offline sweep of 36–40.5 kbit/s in 100 bit/s steps at both polarities. The later bursts remain unattributed.

Both boards returned to idle RX with capture inactive, and a separate read confirmed the relay reported ON. No pairing or retry. Originals and derived decodes are private under `captures/local/blind5-2026-12-12T210211.996527+0000/`. The close-range run leaves the HW-049 pairing stall unresolved. Independent wideband capture could establish whether a reply appeared on a candidate channel that neither board monitored.

## HW-058 — Blind 5 discovery reply on the alternate channel

2026-12-12 21:22 UTC. With no SDR available, used both CC1101 boards at the HW-057 placement (approximately 2–3 m from blind 5). The operator confirmed isolation and authorized one relay sequence and one discovery transmission. C3 TX and RX stayed at 868950104 Hz. The DevKit listened at 869895111 Hz, using the nominal 869.85 MHz channel with the provisional +45 kHz correction previously validated on 868.95 MHz. No receiver monitored 868.25 MHz.

The relay acknowledged OFF, ON, OFF, ON at intervals of 2.139 s, 7.035 s and 2.051 s. Final ON was acknowledged at 21:22:43.995 UTC. The host issued `bench trace 0x50` 5.000 s afterward. The operator reported only the power-on jog.

The DevKit decoded one CRC-valid `0x29` from A38F05 addressed to the C3, in capture blocks 4–6 at the nominal decode rate. The DevKit recorded seven blocks with zero drops, sequence gaps, wire fragments or rearm errors. No monitor independently decoded the outgoing `0x28` on its transmit channel, and the two boards' clocks were unsynchronized, so the request-to-reply time was unmeasured. The C3 timed out on 868.95 MHz after arming RX 128 µs after TX and processing 147 callbacks, 146 partial, with zero empty callbacks and no detected gaps. Its saved trace reached the 4096-word limit.

Both boards returned to idle RX with capture inactive. The DevKit was restored to 868994934 Hz, and a separate read confirmed the relay reported ON. No pairing or retry. Originals and derived decodes are private under `captures/local/blind5-2026-12-12T212229.417463+0000/`. HW-053 established an earlier reply on the request channel, so this run establishes an alternate-channel reply without establishing a fixed channel rule or the cause of the HW-049 stall.

## HW-059 — Both receivers listening on the alternate channel

2026-12-12 21:29 UTC. The operator confirmed blind 5 was isolated and authorized one relay sequence and one discovery transmission. Both boards stayed at approximately 2–3 m. The relay acknowledged OFF, ON, OFF, ON at intervals of 2.116 s, 7.062 s and 2.046 s. The host issued `bench scan 0x50 32 3` 5.000 s after the 21:29:11.382 UTC final ON acknowledgment. The operator reported only the power-on jog.

The C3 sent on 868950104 Hz and held one receive dwell on 869849884 Hz. The scan reported the first RX start 4522 µs after its send routine returned. This command uses ordinary diagnostic capture after TX. The DevKit was already listening at 869895111 Hz with the provisional +45 kHz trim. The C3 recorded 300 blocks and the DevKit seven, with zero drops, sequence gaps, wire fragments or rearm errors on either board. Neither recording yielded a CRC-valid request or reply at its recorded settings or in the offline 36–40.5 kbit/s sweep at either polarity. Neither receiver monitored the outgoing request channel in this setup.

Both boards returned to idle RX with capture inactive and original tuning, and the relay reported ON. No pairing or retry. Originals and derived decodes are private under `captures/local/blind5-2026-12-12T212856.805204+0000/`. The C3's channel switch and capture worked. Because the DevKit also had no decoded reply in this run, the comparison did not establish whether the C3 can decode the alternate-channel reply seen in HW-058.

## HW-060 — Alternate-channel discovery after a 20-second delay

2026-12-12 21:33 UTC. Repeated the HW-059 setup at approximately 2–3 m from isolated blind 5. The operator authorized one relay sequence and one discovery transmission. Relay acknowledgment intervals were 2.109 s, 7.069 s and 2.048 s. The host issued `bench scan 0x50 32 3` 20.000 s after final ON at 21:33:14.995 UTC. The operator reported one jog.

The C3 sent on 868950104 Hz and reported starting its 869849884 Hz receive dwell 4523 µs after the send routine returned. The DevKit listened at 869895111 Hz with the same provisional trim. The C3 saved 300 blocks and the DevKit nine, with zero drops, sequence gaps, wire fragments or rearm errors on either board. Neither recording yielded a CRC-valid request or reply at its recorded settings or in the offline 36–40.5 kbit/s sweep at either polarity. The outgoing request channel was unmonitored, as in HW-059.

Both boards returned to idle RX with capture inactive and original tuning, and the relay reported ON. No pairing or retry. Originals and derived decodes are private under `captures/local/blind5-2026-12-12T213300.441172+0000/`. Neither the 5-second nor the 20-second run with this layout yielded a monitor-confirmed reply for comparing the C3 and DevKit receivers.

## HW-061 — Ten repeats of split-channel discovery

2026-12-12. The operator confirmed only blind 5 was powered and authorized ten repetitions of HW-058. Both assemblies stayed approximately 2–3 m from the motor. The C3 sent `bench trace 0x50` and listened at 868950104 Hz. The DevKit listened at 869895111 Hz with the existing provisional trim. In each trial the host sent one discovery command 5.00018–5.00034 s after the final relay ON acknowledgment. Between trials, the relay reported ON for 70.292–73.468 s from the prior final ON acknowledgment to the next OFF acknowledgment. Per-trial jog observations were unavailable.

| CRC-valid blind 5 discovery reply | Trials | Count |
| --- | --- | ---: |
| DevKit, nominal 869.85 MHz | 1, 7, 9 | 3 |
| C3, nominal 868.95 MHz | 4, 6 | 2 |
| Neither monitored channel yielded a decoded reply | 2, 3, 5, 8, 10 | 5 |

All five accepted replies were `0x29` from A38F05 addressed to the C3. Offline CRC verification confirmed both C3 firmware results, and decoding the saved C3 pulse trace independently recovered the trial 4 frame. No additional valid frame appeared in the offline 36–40.5 kbit/s sweep at either polarity. Across the ten trials the DevKit reported zero drops and rearm errors, the C3 reported zero trace gaps, and neither receiver recorded sequence gaps or wire fragments.

The same configured conditions yielded replies on two nominal channels across separate trials. The five trials without a decode do not establish whether the motor stayed silent, replied on the unmonitored 868.25 MHz channel, or sent a reply neither receiver could decode. The probe was not independently monitored on its transmit channel. Every trial ended with both boards back in idle RX at their original tuning, capture inactive, and the relay reporting ON. No pairing. Originals and derived files are private under `captures/local/blind5-repeat-2026-12-12T214022.334688+0000/`, including the per-trial `results.jsonl`.

## HW-062 — Pairing sent the directed key initiation and timed out

2026-12-12 22:04 UTC. One authorized pairing attempt targeting blind 5 (A38F05), isolated per the operator, with both assemblies approximately 2–3 m away. The C3 stayed at 868950104 Hz and the DevKit monitored at 868994934 Hz. The relay acknowledged OFF, ON, OFF, ON at intervals of 2.117 s, 7.060 s and 2.051 s. The host sent `bench pair 0x50 A38F05` 5.000 s after the 22:04:08.262 UTC final ON acknowledgment.

The DevKit decoded three CRC-valid frames in order: the C3 discovery request `0x28`, the blind 5 reply `0x29` addressed to the C3, and the C3's empty-payload directed key initiation `0x31` addressed to blind 5. Intervals between the corresponding DevKit receive callbacks were 186.010 ms and 20.955 ms. This independently verifies the directed frame on air. The monitor recorded eight blocks with zero drops, sequence gaps, wire fragments or rearm errors. No further valid frame was decoded on the monitored channel, including with the offline bitrate and polarity sweep.

C3 stage 1 armed RX 910 µs after TX and accepted the one valid `0x29` candidate 195.909 ms after the send routine completed. Stage 2 sent `0x31`, armed RX after 849 µs, and processed 573 callbacks, 566 partial, with zero valid candidates or detected gaps. The expected key challenge `0x3C` was not decoded. Final result was `timeout`, with `confirmed=false`, `saved=false`, complete diagnostics and no omitted stages. The alternate channels were unmonitored, so the trial cannot determine whether a challenge was sent elsewhere. The pinned upstream J406 example reports its directed `0x31` on 869.85 MHz. See [SW-013](#sw-013--offline-check-of-the-first-directed-pairing-frame).

Both boards returned to idle RX with capture inactive, and a separate read confirmed the relay reported ON. The operator was away from the blind, so jogs were unobserved. No movement command or retry. Originals and derived decodes are private under `captures/local/blind5-2026-12-12T220353.732975+0000/`.

## HW-063 — Pairing discovery reply captured on the alternate channel

2026-12-12 22:08–22:12 UTC. Three authorized pairing attempts targeting isolated blind 5 (A38F05), both assemblies approximately 2–3 m away. The C3 transmitted and listened at 868950104 Hz. The DevKit monitored nominal 869.85 MHz at 869895111 Hz with the existing provisional trim. In each trial the host sent `bench pair 0x50 A38F05` 5.000 s after final relay ON. The relay reported ON for 112.067 s and 74.592 s between trials, measured from final ON to the next OFF acknowledgment.

The C3 logged only the initial `0x28` send and discovery receive stage in all three trials. Each had zero CRC-valid candidates, no detected RX gaps and complete stage diagnostics. The DevKit decoded no valid frame in trials 1 and 2. In trial 3 it decoded a CRC-valid `0x29` from blind 5 addressed to the C3 on the alternate channel. Its nine-byte body and CRC decoded at nominal settings and in the offline timing sweep. The C3 was on the request channel and timed out. No trial reached `0x31`, so this series did not test the challenge frequency after a key initiation.

No confirmation or saved enrollment was reported. Both boards returned to idle RX at their original tuning with capture inactive, and the relay reported ON after every trial. The DevKit saved 6, 11 and 7 blocks with zero drops, sequence gaps, wire fragments or rearm errors. No movement command or reset. Private originals and derived decodes are under `captures/local/blind5-2026-12-12T220820.871258+0000/`, `captures/local/blind5-2026-12-12T221024.223278+0000/` and `captures/local/blind5-2026-12-12T221149.942096+0000/`.

## HW-064 — Alternate pairing reply channel firmware and passive bring-up

2026-12-12. Exposed the existing radio adapter's post-discovery retune as an optional numeric reply channel on the USB bench pairing command. With the C3 configured for 868.95 MHz, `bench pair 0x50 A38F05 3` sends `0x28` on 868.95 MHz and waits for `0x29` on 869.85 MHz. The directed frames and their receive windows stay on the reply channel until diagnostic RX is restored. Pair stage records now report the programmed TX and RX frequencies. The no-argument reply-channel behavior remains fixed to the configured channel.

Five Linux native tests and 26 host tests passed. The native fake-SPI pairing test verified a discovery send on the original channel and directed sends and receive windows on the selected reply channel. Both C3 profiles built with ESP-IDF v5.5.6 and RISC-V GCC 14.2.0 and passed the profile symbol and pin checks. The receive-only profile excluded the controller radio.

Read and verified the existing factory application and partition table before updating. Flashed only the application at `0x10000` and preserved the separate NVS partition. The C3 reported bench ELF SHA-256 `37f683072bd686856e962a0bacd19da9fd62281b11a24f5d2fdd1ef78d6d4354` and advertised `bench_pair_reply_channel`. Its passive scan captured 151 blocks at 869849884 Hz and 157 at 868249878 Hz with zero drops or rearm errors. Both boards then confirmed idle RX at their normal tuning, with capture inactive. The relay reported ON. No motor power change or RF transmission. The app-only rollback image and original partition table are private under `captures/local/c3-before-reply-channel-8XTAVW/`.

## HW-065 — First split-channel pairing attempt

2026-12-12 22:31 UTC. One authorized attempt with the HW-064 firmware and isolated blind 5. The relay acknowledged OFF, ON, OFF, ON with intervals of 2.076 s, 7.071 s and 2.044 s. The host sent `bench pair 0x50 A38F05 3` 5.000 s after final ON at 22:31:45.736 UTC. Jogs were unrecorded.

The C3 logged a sent discovery request at 868950104 Hz and armed RX at 869849884 Hz 1443 µs after the send routine returned. It processed 583 callbacks, 573 partial, with zero valid candidates or detected RX gaps. The DevKit monitored at 869895111 Hz and recorded six blocks without drops, sequence gaps, wire fragments or rearm errors. No valid reply decoded at nominal settings or in the offline 36–40.5 kbit/s sweep at either polarity. Neither receiver monitored the outgoing request channel.

The C3 timed out in discovery with complete diagnostics and no omitted stages. The attempt verified the live post-probe retune. It did not reach `0x31`, confirm enrollment, or save it. Both boards returned to idle RX at their original tuning with capture inactive, and the relay reported ON. Private originals and derived decodes are under `captures/local/blind5-2026-12-12T223131.248260+0000/`.

## HW-066 — Split-channel pairing reached key initiation on 869.85 MHz

2026-12-12 22:34–22:35 UTC. Ran two of up to three authorized repeats of HW-065, stopping after the second reached `0x31`. Blind 5 was isolated per the operator. Each run issued `bench pair 0x50 A38F05 3` 5.000 s after final relay ON. The relay reported ON for 68.355 s from the first final ON acknowledgment to the second run's first OFF acknowledgment. The C3 sent discovery on 868950104 Hz and listened at 869849884 Hz. The DevKit monitored at 869895111 Hz with the existing provisional trim.

The first attempt timed out in discovery. The C3 reported zero valid candidates, and the DevKit decoded no valid frame. In the second attempt the C3 armed alternate-channel RX 1443 µs after the send routine returned and accepted an addressed `0x29` after 536.554 ms on the same clock. The DevKit independently decoded the blind 5 reply and the C3's directed `0x31` on 869.85 MHz, with a 14.321 ms interval between their recorded RX callbacks. The `0x31` bytes matched HW-062 exactly. The request channel was unmonitored, so the discovery request was not independently decoded in this run.

After `0x31`, the C3 armed RX at 869849884 Hz after 849 µs, processed 543 callbacks (537 partial) and found zero valid candidates and no gaps. The DevKit decoded no `0x3C` on 869.85 MHz, including in the offline timing and polarity sweep. The other channels were unmonitored during key initiation. Both attempts ended with complete diagnostics, no confirmation or saved enrollment, both radios restored to idle RX at their original tuning, and the relay reporting ON. The DevKit reported zero drops, sequence gaps, wire fragments or rearm errors in both captures. Jogs were unrecorded. Private originals and derived decodes are under `captures/local/blind5-2026-12-12T223411.517401+0000/` and `captures/local/blind5-2026-12-12T223531.158145+0000/`.

## HW-067 — Key challenge monitored on both observed reply channels

2026-12-12 22:41–22:47 UTC. Five authorized attempts on isolated blind 5. Each issued `bench pair 0x50 A38F05 3` 5.000 s after final relay ON. Steady ON intervals between trials were 69.543–70.700 s. The C3 sent discovery at 868950104 Hz and listened and sent follow-up frames at 869849884 Hz. The DevKit continuously monitored the request channel at 868994934 Hz with its established correction.

The DevKit independently decoded the outgoing `0x28` in all five attempts. In trial 2 it also decoded the motor's `0x29` on 868.95 MHz while the C3 was on the alternate channel. Trials 2 and 4 stopped at discovery. In trials 1, 3 and 5 the C3 accepted `0x29` on the alternate channel and reported sending `0x31` there. It armed RX on that channel 845–847 µs after each `0x31` send returned and recorded zero CRC-valid candidates in the challenge stage. The DevKit decoded no subsequent frame after those initiations on its channel, including in the offline 36–40.5 kbit/s sweep at either polarity. The C3's `0x31` transmissions were logged by firmware in this series. HW-066 independently verified that transmission on the same channel.

Neither receiver decoded a key challenge. The 868.25 MHz channel was unmonitored. The C3 reported no detected gaps and complete diagnostics. DevKit captures had zero drops, sequence gaps, wire fragments or rearm errors. No confirmation or saved enrollment. Each attempt ended with both boards restored to idle RX at their original tuning and the relay reporting ON. The series stopped at three attempts that reached `0x31`. Jogs were unrecorded.

Originals and derived decodes are private under `captures/local/` in the five directories with UTC timestamps `2026-12-12T224133.759515+0000`, `2026-12-12T224255.079005+0000`, `2026-12-12T224416.244791+0000`, `2026-12-12T224538.242776+0000` and `2026-12-12T224659.151152+0000`. The current bench pairing path skips the optional directed discovery confirmation. Testing `0x2C` before key initiation is a separate comparison. [Reference pairing engine](https://github.com/laberning/home_io_control/blob/b6a4bf76cb7edeea0d6580c344ec0574b432d469/components/home_io_control/pairing_engine.cpp)

## HW-068 — Optional discovery confirmation firmware and passive bring-up

2026-12-12. Exposed the existing directed `0x2C` frame as an opt-in `confirm` suffix for bench pairing. An addressed `0x2D` advances the exchange to `0x31`. Silence during the 1.5-second confirmation window also advances to `0x31` under the original eight-second exchange deadline. A directed refusal ends the exchange. The stage record exposes confirmation timeout independently of the final result.

Five Linux native tests and 26 host tests passed. The native radio test verified ordered `0x28`, `0x2C`, `0x31` and `0x32` sends for acknowledgment and silence, and verified that explicit refusal prevents key initiation. Both C3 profiles built with the pinned ESP-IDF toolchain and passed their profile checks. The matching partition layout allowed an application-only flash with NVS preserved.

The C3 reported bench ELF SHA-256 `eb9fdaa16e8ea35ee903c398ad0561186359b036f0aba385fee744e21b1157b0` and advertised `bench_pair_discovery_confirm`. Both boards confirmed idle RX at their normal tuning with capture inactive. The relay reported ON. The prior application image is private under `captures/local/c3-before-discovery-confirm-E1F4Y7/`. This bring-up used only passive checks.

## HW-069 — Split-channel confirmation trials stopped at discovery

2026-12-13 local, 2026-12-12 23:01–23:04 UTC. Ran three authorized attempts on isolated blind 5 with the HW-068 firmware. Each issued `bench pair 0x50 A38F05 3 confirm` 5.000 s after final relay ON. Steady ON intervals between trials were 72.611 s and 77.561 s. The C3 sent `0x28` at 868950104 Hz and armed RX at 869849884 Hz after 1450–1452 µs. The DevKit listened at 869895111 Hz with the existing provisional trim.

All three attempts ended in discovery with zero valid C3 candidates and no detected RX gaps. The DevKit captured 8, 2 and 7 blocks with zero drops, sequence gaps, wire fragments or rearm errors. No valid reply decoded at the nominal setting or during the offline 36–40.5 kbit/s sweep at either polarity. The outgoing request channel was unmonitored. The C3 sent no `0x2C`, so the optional confirmation step remains untested on air.

All three attempts ended with complete diagnostics, no confirmation or saved enrollment, both boards restored to idle RX at their original tuning, and the relay reporting ON. Jogs were unrecorded. Private originals and derived decodes are under `captures/local/blind5-2026-12-12T230127.297484+0000/`, `captures/local/blind5-2026-12-12T230251.140767+0000/` and `captures/local/blind5-2026-12-12T230419.923110+0000/`.

## HW-070 — Directed discovery confirmation verified on air

2026-12-13 local, 2026-12-12 23:06 UTC. The first of up to three authorized repeats of HW-069 reached the `0x2C` stage, meeting the stop condition. The host issued `bench pair 0x50 A38F05 3 confirm` 5.000 s after the 23:06:24.690 UTC final relay ON acknowledgment. The C3 sent discovery at 868950104 Hz and switched to 869849884 Hz. The DevKit monitored at 869895111 Hz.

C3 diagnostics recorded an accepted `0x29`, followed by a sent `0x2C`. The DevKit independently decoded the blind 5 reply, the directed empty-payload `0x2C` with control bytes `48 00`, and the ensuing directed `0x31`. DevKit receive callback intervals were 24.283 ms from `0x29` to `0x2C` and 1511.956 ms from `0x2C` to `0x31`. The `0x31` bytes matched HW-066. The C3 detected no valid candidate for `0x2D`, recorded `confirm_timed_out=true`, and sent `0x31` using the configured fallback. Neither board decoded an acknowledgment or key challenge. The other channels were unmonitored in this run.

The DevKit recorded ten blocks with zero drops, sequence gaps, wire fragments or rearm errors. Its offline timing and polarity sweep yielded the same three valid frames. C3 stage diagnostics were complete with no gaps or omitted stages. Pairing timed out without confirmation or saved enrollment. Both radios returned to idle RX at their original tuning with capture inactive, and the relay reported ON. Jogs were unrecorded. Private originals and derived decodes are under `captures/local/blind5-2026-12-12T230610.105355+0000/`.

## HW-071 — Blind 4 discovery after an ordinary power restoration

2026-12-13 local, 2026-12-12 23:53 UTC. The operator confirmed only blind 4 was connected to the HTTP relay output and all other drives were disconnected. The relay was already OFF at preflight. With both receivers armed, the host held that state at least two more seconds, then turned the relay ON at 23:53:05.469 UTC. The total prior OFF interval was unmeasured. The host sent one discovery-only `bench trace 0x50` 5.000 s after the ON acknowledgment. This run used an ordinary restoration of power, without the blind 5 double interruption.

The C3 sent and listened at 868950104 Hz. It armed RX 132 µs after TX and processed 144 partial callbacks with zero detected gaps. Its saved trace reached 4096 words. The DevKit listened at 869895111 Hz with the provisional correction and recorded two blocks with zero drops, sequence gaps, wire fragments or rearm errors. Neither board decoded a valid `0x29` at nominal settings or during the offline timing and polarity sweep. There was no independently decoded `0x28` in the monitor capture. Both boards returned to idle RX at their normal tuning with capture inactive, and the relay reported ON.

Jogs were unrecorded. Originals and derived decodes are private under `captures/local/blind4-20261212T235259Z/`. One run with no decoded reply does not establish a difference from blind 5's intermittent discovery. The relay assignment is per the operator for this session and should be confirmed before another power change.

## HW-072 — Blind 4 discovery after a measured ordinary off/on

2026-12-13 local, 2026-12-12 23:56 UTC. Repeated the HW-071 setup after the operator reconfirmed blind 4 isolation and authorized an ordinary relay cycle. Both receivers were armed before the cut. The relay started ON. It acknowledged OFF and ON 2.136 s apart, with final ON at 23:56:12.961 UTC. The host sent one discovery-only `bench trace 0x50` 5.000 s afterward.

The C3 sent and listened at 868950104 Hz. It armed RX 132 µs after TX and processed 143 callbacks, 142 partial, with zero detected gaps. Its saved trace reached 4096 words. The DevKit listened at 869895111 Hz and recorded two blocks with zero drops, sequence gaps, wire fragments or rearm errors. Neither receiver decoded a valid reply at nominal settings or during the offline timing and polarity sweep. There was no independently decoded `0x28` in the monitor capture. Both boards returned to idle RX at their normal tuning with capture inactive, and the relay reported ON.

The operator observed no movement or sound. Originals and derived decodes are private under `captures/local/blind4-20261212T235607Z/`. This test verified the commanded interruption interval and repeated the absence of a decoded reply after an ordinary power restoration. A matched comparison with the blind 5 double interruption remains open.

## HW-073 — Blind 4 jogged after the full double interruption

2026-12-13. The operator ran the relay client's `power-sequence` action on blind 4. It implements OFF for 2 s, ON for 7 s, OFF for 2 s and then sustained ON, with timers starting after relay acknowledgments. The operator reported that blind 4, previously fully raised, descended approximately 20–30 cm and then moved briefly up and down. This is the first reported movement following this sequence on blind 4. The earlier ordinary off/on in HW-072 yielded no movement or sound.

The operator supplied the procedure and motion observations. The motor motion and relay acknowledgment timings were not recorded by the RF bench, and no bench RF probe or capture accompanied this run. A separate read after the report found the relay ON. The result establishes a physical response to the full interruption sequence and gives a cue to record in a future separately authorized discovery comparison.

## HW-074 — Blind 4 discovery after the full double interruption

2026-12-13 00:12 UTC. Both receivers were armed before one authorized double interruption on isolated blind 4. The relay acknowledged OFF, ON, OFF and ON, with intervals of 2.112 s, 7.063 s and 2.045 s. Final ON was acknowledged at 00:12:06.621 UTC. The host issued one discovery-only `bench trace 0x50` 5.000 s afterward.

The C3 sent and listened at 868950104 Hz. It armed RX 132 µs after TX and processed 155 callbacks, 140 partial, with zero detected gaps. Its saved trace reached 4096 words. The DevKit listened at 869895111 Hz and recorded two blocks with zero drops, sequence gaps, wire fragments or rearm errors. No valid reply decoded at nominal settings or during the offline timing and polarity sweep. There was no independently decoded `0x28` in the monitor capture. Both boards returned to idle RX with capture inactive and original tuning, and the relay reported ON.

The operator heard no movement during the run, then observed that blind 4 was visibly farther down afterward. The movement timing and any jog were unobserved. Originals and derived decodes are private under `captures/local/blind4-20261213T001151Z/`. The double-interruption trial did not identify blind 4's address. The 868.25 MHz channel was unmonitored.

## HW-075 — Observed-position repeat of blind 4 double-cut discovery

2026-12-13 00:14 UTC. Repeated HW-074 once with the operator in position to watch isolated blind 4. The relay acknowledged OFF, ON, OFF and ON, with intervals of 2.113 s, 7.060 s and 2.052 s. Final ON was acknowledged at 00:14:12.373 UTC. One discovery-only `bench trace 0x50` went out 5.000 s afterward.

The C3 sent and listened at 868950104 Hz. It armed RX 132 µs after TX and processed 140 callbacks, 137 partial, with zero detected gaps. Its saved trace reached 4096 words, with no valid reply at nominal settings or during the offline timing and polarity sweep. The DevKit listened at 869895111 Hz and recorded no blocks or capture errors. Blind 4's address remains unknown. Both boards returned to idle RX at their normal tuning with capture inactive, and the relay reported ON.

The operator watched the blind descend about 30 cm after final ON and estimated that it finished 60–70 cm below the top. Exact motion timestamp relative to the discovery probe and any distinct jog were unreported. Originals and derived decodes are private under `captures/local/blind4-20261213T001357Z/`.

## HW-076 — Original Situo group 5 recovered ordinary control of blind 4

2026-12-13. The operator reported that the relay was connected to blind 4 and that a double power interruption produced a jog. The operator deliberately selected group 5 on the repaired original Situo, pressed PROG and observed another jog. Subsequent ordinary handset operation controlled blind 4. This is the first reported return of ordinary control of an affected blind in this investigation. The observed mapping is Situo group 5 to physical blind 4. The exclusivity of that mapping and the status of the other blinds remain unverified.

The operator performed the sequence independently. The bench did not record RF, exact relay timing, PROG duration or delay, or a button-by-button control check. No factory reset was reported. The success establishes functional control with the original handset, while the exact change to stored associations and blind 4's two-way radio address remain unknown. The Situo's PROG operation can add or remove a control when the application is in programming mode. [Somfy Situo guide §4.1](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1)

The operator later recalled that all drives except blind 5 had previously been sent to the topmost position and raised a prior-reset hypothesis. The timing of that event and the stored drive settings at the time are unknown. Somfy distinguishes the brief control-programming gesture from the factory reset, which uses a sustained PROG hold after the double interruption. [J4 io Protect reset guide §7.1](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=43)

## HW-077 — Ordinary group 5 commands verified with blind 4 moving

2026-12-13 08:15–08:16 UTC. The operator confirmed only blind 4 was powered and used the original Situo on group 5. The operator observed DOWN, STOP, UP, STOP as four physical actions. Both ESP32s stayed in diagnostic receive at nominal 868.95 MHz, with the C3 programmed to 868950104 Hz and the DevKit to 868994934 Hz.

The DevKit decoded six CRC-valid one-way frames from handset group address `C439C2` to `00003F`. The two `0x00` execute payloads were `0143C8000000` for DOWN and `014300000000` for UP. Both observed stops aligned with a `0x20` frame carrying `02FF01430205FF00`. Other `0x20` companion frames occurred with UP. This association describes the captured transmissions and observed motion. No frame sourced from the motor was decoded on the monitored channel. The ordinary commands identify the handset group rather than the motor's individual two-way address.

The C3 saved 9873 blocks and reported seven drops and matching sequence gaps. The DevKit saved 322 blocks with zero drops or gaps. Both had zero wire fragments and rearm errors. Five CRC-valid frames matched byte for byte between receivers. Both boards returned to idle RX with capture inactive. The ESP32s only received and the relay was not operated. Originals and derived decodes are private under `captures/local/blind4-working-group5-20261213T081528Z/`.

## HW-078 — Blind 4 moved from Situo group 5 to group 4

2026-12-13. The operator reported successfully adding blind 4 to group 4 on the original Situo, verifying ordinary control, and removing it from group 5 using the handset's add/remove procedure. The current reported mapping is physical blind 4 to Situo group 4. The bench did not record RF or independently observe this operation. [Somfy Situo guide §4.1](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1)

## HW-079 — Situo group 3 captured without recovery of blind 3 control

2026-12-13, 08:43–08:49 UTC. The operator confirmed only blind 3 was powered before the second recording window. The operator reported a jog during the attempt, unsuccessful PROG, and no response to ordinary group 3 buttons, including several presses afterward. The jog was not timestamped and its position relative to PROG is unconfirmed. The operator handled the power sequence and handset. Both ESP32s stayed receive-only at 868950104 Hz (C3) and 868994934 Hz (DevKit), with ELF hashes `eb9fdaa16e8ea35ee903c398ad0561186359b036f0aba385fee744e21b1157b0` and `9bb669b6ad7dba94dc5d4959c6bd1b44ba1fc50b5762fabd7b8d3a09c76f9528`, respectively.

The first window recorded nine matching CRC-valid one-way frames from group 3 source `C439C0` to `00003F` on both receivers, including one `0x30` at approximately 08:44:41.800 UTC, five `0x20` frames, and three ordinary `0x00` frames. The second window recorded 23 matching CRC-valid frames, including one `0x39` at approximately 08:48:26.767 UTC, plus one `0x20` seen only on the DevKit. No `0x30` decoded in the second window. The captures establish that group 3 transmitted. They do not establish which recorded frame corresponded to the reported PROG press or whether blind 3 accepted it. Every valid frame came from the handset group, so blind 3's individual radio address remains unknown.

The C3 and DevKit saved 22,606 and 344 blocks in the first window and 14,351 and 931 blocks in the second. The DevKit reported one full buffer in the second window. Neither board reported drops or rearm errors in either window. Both returned to idle RX with capture inactive. Originals, clock samples and frame decodes are private under `captures/local/blind3-programming-group3-20261213T084350Z/` and `captures/local/blind3-programming-group3-20261213T084726Z/`.

## HW-080 — Situo group 5 restored ordinary control of blind 3

2026-12-13, 08:50–08:52 UTC. The operator retried blind 3 with the repaired original Situo on group 5, which had previously controlled blind 4 before the transfer in HW-078. After the trial the operator confirmed ordinary group 5 control of blind 3. Individual jog timings and the exact PROG press time were unreported. The reason group 3 failed in HW-079 remains unknown.

Both ESP32s stayed receive-only with the firmware and tuning from HW-079. Both decoded two `0x20` frames at about 08:51:35.3 UTC and an ordinary `0x00` frame at about 08:51:42.184 UTC. The DevKit also decoded an ordinary `0x00` frame at about 08:51:44.598 UTC, followed by two `0x20` frames seen by both boards. Five CRC-valid frames matched between the receivers. All six valid frames came from group 5 source `C439C2` to `00003F`. Neither receiver decoded a CRC-valid `0x30` or a frame from another source. The operator's functional test establishes the group 5 mapping. The RF recording alone leaves the programming exchange and blind 3's individual radio address unresolved.

The C3 saved 10,323 blocks and the DevKit saved 214. Neither reported drops, full buffers, or rearm errors. Both returned to idle RX with capture inactive. Originals and decodes are private under `captures/local/blind3-programming-group5-20261213T085045Z/`.

## HW-081 — Blind 3 moved from Situo group 5 to group 3

2026-12-13, 08:53–08:55 UTC. The operator used the repaired original Situo after restoring ordinary blind 3 control on group 5 in HW-080. After additional handset actions, the operator confirmed that group 3 controlled blind 3 and group 5 no longer did. The full button sequence and individual jog times were unreported.

Both receivers decoded a CRC-valid one-way `0x30` from group 3 source `C439C0` at about 08:54:31.906 UTC. Both subsequently decoded group 3 ordinary commands and also recorded normal group 5 traffic from source `C439C2`. All CRC-valid frames targeted `00003F`. The user-observed control test establishes the final mapping. The recording does not identify which transmission removed the group 5 association or reveal the motor's individual address.

Both ESP32s stayed receive-only with the firmware and tuning from HW-079. The C3 saved 17,295 blocks and decoded 15 CRC-valid frames. The DevKit saved 1,227 blocks and decoded 14 CRC-valid frames. Thirteen matched byte for byte between the boards. Both reported zero drops, full buffers, and rearm errors and returned to idle RX with capture inactive. Originals and decodes are private under `captures/local/blind3-transfer-group5-to-group3-20261213T085337Z/`.

## HW-082 — Blind 2 recovered on Situo group 5 and transferred to group 2

2026-12-13, 09:01–09:04 UTC. The operator ran the blind 2 double cut and reported that group 5 controlled blind 2, including a DOWN and STOP test. The operator then reported completing the transfer after being asked to verify that group 2 moved blind 2 and that group 5 no longer did. Individual jogs and exact button timings were unreported.

Both receivers decoded group 5 source `C439C2` sending `0x39` at about 09:02:11.502 UTC, followed by the reported normal command test starting at about 09:02:20.295 UTC. Neither decoded a CRC-valid `0x30` in the recovery phase. During the transfer, both decoded ordinary commands from group 2 source `C439BF` at about 09:03:35.749 UTC and a group 5 `0x30` at about 09:03:47.304 UTC. A group 5 ordinary command followed. This is consistent with the reported transfer and final handset check. RF alone cannot establish which programming transmission the motor acted on. Every CRC-valid frame was one-way handset traffic to `00003F`. The motor address remains unknown.

Both ESP32s stayed receive-only with the firmware and tuning from HW-079. The C3 saved 21,873 blocks and the DevKit 1,009 blocks. Each decoded 18 CRC-valid frames, of which 16 matched byte for byte between receivers. Both reported zero drops, full buffers, and rearm errors and returned to idle RX with capture inactive. Originals and decodes are private under `captures/local/blind2-recovery-group5-transfer-group2-20261213T090129Z/`.

## HW-083 — Blind 1 recovered on Situo group 5 and transferred to group 1

2026-12-13, 09:06–09:12 UTC. The operator moved power from blind 2 to blind 1, announced a double cut after about 30 seconds of initial power, and then reported that the handset procedure and control checks all worked. The reported outcome is recovery on group 5 followed by ordinary control on group 1 and removal from group 5. Individual jogs and exact power and button times were unreported.

Both receivers decoded group 5 source `C439C2` sending `0x39` at about 09:11:10.763 UTC, an ordinary `0x00` at 09:11:13.409, and another `0x39` at 09:11:23.776. Both then decoded a group 1 ordinary command from source `C439BE` at 09:11:37.311 and a group 1 `0x2E` at 09:11:41.861. The `0x2E` frame's role in this sequence is unresolved. Both recorded a later ordinary group 5 command followed by ordinary group 1 commands. Neither decoded a CRC-valid `0x30`. All valid frames were one-way handset traffic to `00003F`. The control outcome comes from the operator, and the motor's individual address remains unknown.

Both ESP32s stayed receive-only with the firmware and tuning from HW-079. The C3 saved 48,131 blocks and decoded 15 CRC-valid frames. The DevKit saved 1,130 blocks and decoded 17 CRC-valid frames. Fifteen matched byte for byte between receivers. Both reported zero drops, full buffers, and rearm errors and returned to idle RX with capture inactive. Originals and decodes are private under `captures/local/blind1-recovery-group5-transfer-group1-20261213T090632Z/`.

## HW-084 — Blind 5 recovered on Situo group 4 and transferred to group 5

2026-12-13, 09:17–09:20 UTC. The operator ran the blind 5 recovery using the double cut and temporary group 4 on the repaired original Situo, then transferred it to group 5. The operator explicitly confirmed that group 5 moves blind 5 and group 4 no longer does. This completes the reported recovery of ordinary handset control on all five matching groups. Exact power, PROG, and jog times were unreported.

Both receivers decoded three ordinary group 4 `0x00` frames from `C439C1` beginning at about 09:17:45.479 UTC, a group 4 `0x2E` at 09:17:58.234, a group 5 `0x39` from `C439C2` at 09:18:09.033, and ordinary group 5 commands beginning at 09:18:26.979. All 13 valid frames matched byte for byte and were one-way handset traffic to `00003F`. Neither receiver decoded a CRC-valid `0x30`. The user-observed control check establishes the mapping. The recording leaves the role of the individual programming transmissions unresolved and provides no new evidence of independent-controller enrollment.

Both ESP32s stayed receive-only with the firmware and tuning from HW-079. The C3 saved 31,515 blocks with zero drops. The DevKit saved 1,343 blocks and reported 73 drops. Both reported zero rearm errors and full buffers and returned to idle RX with capture inactive. Originals and decodes are private under `captures/local/blind5-recovery-group4-transfer-group5-20261213T091701Z/`.

## HW-085 — One-way C3 enrollment trial on blind 5

2026-12-13, 09:44–09:51 UTC. Built the opt-in C3 app and ran five native suites and 26 host tests. Backed up the existing app partition before an application-only flash. The running C3 reported ELF `efb2e870c5bd2ae126c7066eea916566ddab390a9adf5d1260f310381ca5fa05`, 868950104 Hz, and idle RX before and after the trial. The DevKit monitored at 868994934 Hz. The operator confirmed only blind 5 was powered and reported a jog from holding PROG on the working Situo group 5. The operator did not see or could not distinguish a second jog after the C3 burst. No relay cycle was performed.

At 09:49:20.906 UTC the host requested one `bench oneway prog 0x50`. The C3 reported eight copies from its own source `51039D`. The DevKit decoded three CRC-valid `0x39` and all four `0x30` copies. With separate operator approval, the host requested UP at 09:50:23.791 UTC and STOP at 09:50:24.558 UTC. The C3 reported four copies each. The DevKit decoded three copies of each command, including sequence 3 (UP) and 4 (STOP). The operator reported no movement from the C3 and confirmed the original Situo still worked. Enrollment remains unconfirmed and a reboot control test was deferred.

The DevKit decoded one Situo group 5 `0x30` at 09:49:54.004 UTC, about 33 seconds after the C3 burst. That frame cannot independently verify the timing of the earlier operator-reported jog. The working Situo and C3 UP frames used the same six-byte command payload. Immediately preceding sync, the captured alternating portion of handset UP/DOWN bursts was 504–506 bits, and the handset `0x30` also had 506 captured bits. The C3's `0x30` copies had 30–54 such bits and its UP/STOP copies had 23–54. These are captured lengths and may undercount the transmitted preamble. The prototype was configured for 64 preamble bits. The difference is a measured candidate for a controlled follow-up. Neither a CRC match nor this comparison establishes whether blind 5 received or accepted the C3 frames.

The DevKit saved 841 blocks without reported drops, full buffers, or rearm errors and returned to idle RX. Raw traces and sanitized transaction summaries are private under `captures/local/blind5-c3-oneway-bench-20261213T094459Z/`. The prior app image is private under `captures/local/c3-before-oneway-20261213T094434Z.bin`.

## HW-086 — Blind 5 accepted the independent one-way C3 controller

2026-12-13, 09:59–10:02 UTC. Flashed the C3 application only and verified ELF `ee023e037274e6a5b899656e123e22790ec2a1b6b89aedcca3098fa02fbb113a`. The updated one-way bench image used a 512-bit preamble and nominal 30 ms copy spacing at 868950104 Hz. The DevKit monitored at 868994934 Hz. The operator confirmed only blind 5 was powered and had room for a short UP movement. No power cycle was performed on the motor.

- **Before enrollment.** With the programming window closed, the operator reported no movement on the C3 UP and STOP check. The DevKit decoded four UP copies (sequence 5) and three STOP copies (sequence 6) from the existing C3 source `51039D`.
- **Enrollment and coexistence.** After a separately authorized trial, the operator held Situo group 5 PROG, reported a jog, and released it. The C3 sent one programming action at 10:01:24.721 UTC. The DevKit decoded all four `0x39` and all four `0x30` copies, with 469–503 captured alternating bits before sync. No matching CRC-valid Situo PROG frame decoded, so the jog-to-C3 delay is based on the operator cue and has no independent RF timestamp. The operator reported a second jog, confirmed that the C3 moved blind 5 up and stopped it, and verified the Situo still worked. Four copies each of C3 UP and STOP decoded with sequences 9 and 10, followed by ordinary Situo group 5 traffic.
- **After reboot.** Reset the C3 without touching motor power or NVS. A separately authorized UP and STOP check again moved and stopped blind 5. The DevKit decoded four copies of each action from the same C3 address with sequences 11 and 12, confirming the counter advanced through the reboot.

The DevKit saved 670 blocks with no reported drops, full buffers, or rearm errors. Both radios returned to idle RX. One-way coexistence and reboot persistence are confirmed for blind 5. DOWN, tilt, position feedback, and independent access to blinds 1–4 were outside this test. The changed waveform and the fresh enrollment occurred in the same trial, so the result does not isolate the cause of the earlier failure. Originals and decodes are private under `captures/local/blind5-c3-long-preamble-20261213T095957Z/`.

### What changed between the two one-way attempts

| Comparison | HW-085, first attempt | HW-086, successful attempt |
| --- | --- | --- |
| C3 preamble before sync | 64 bits configured, about 1.7 ms at 38.383 ksym/s. The DevKit captured 30–54 alternating bits ahead of the C3 add frames. | 512 bits configured, about 13.3 ms. The DevKit captured 469–503 alternating bits ahead of the C3 programming frames, close to the 506 captured ahead of the Situo add frame. |
| Copy timing | 18 ms delay between completed transmissions and the next send. Decoded adjacent programming copies were about 27–30 ms apart. | Scheduled starts about 30 ms apart to keep a similar cadence with the longer preamble. |
| Programming window | Operator reported a jog after holding Situo PROG, then saw no distinct second jog after C3 PROG. The only decoded Situo programming frame was about 33 seconds after the C3 burst. It does not timestamp the earlier jog. | Operator reported the Situo jog and released PROG on cue. One C3 programming action followed, and the operator reported a second jog. The Situo jog still has no independent RF timestamp. |
| Ordinary C3 control | DevKit decoded UP and STOP, and blind 5 stayed still. | The long-preamble UP and STOP check **before** fresh enrollment also left blind 5 still. After the fresh enrollment, UP and STOP worked and passed again after reboot. |

Both trials used the same saved C3 identity and key, RF center frequency, PA byte, and `0x39` then `0x30` programming sequence, with four copies per burst. The second flash preserved NVS, and the rolling sequence continued from the first trial. The C3 requested no motor reset or power cut in either trial.

The first attempt verified that the C3 generated decodable frames at the DevKit. The largest measured waveform mismatch with the working handset was the short preamble, which may have affected reception or synchronization at the motor. The capture also leaves the first programming-window timing uncertain. The long-preamble commands still failed before the second enrollment, so the direct evidence is that control began after the motor accepted the fresh enrollment. The two trials leave open whether the longer preamble enabled that acceptance, the timing of the fresh enrollment made the difference, or both. Preserve the successful waveform and use the observed jog and subsequent movement as acceptance checks.

## HW-087 — Situo channel 5 PROG with motors off

2026-12-13, about 14:59 UTC. The operator reported all blinds off and one channel 5 rear PROG hold lasting about two seconds, with an LED change. The exact press, release and LED timing were unreported. Both ESP32s only received. The C3 listened at 868950104 Hz with ELF `e76bc1995e9e496c768a24ad8ccd938add1e86a8ffa20bd2e3687ff0e52b3aa1` and the DevKit at 868994934 Hz with ELF `9bb669b6ad7dba94dc5d4959c6bd1b44ba1fc50b5762fabd7b8d3a09c76f9528`.

Both receivers decoded the same CRC-valid `0x39` from Situo source `C439C2` to `00003F`. At 38383 symbols/s, both independently recovered the same 34 byte-for-byte prefixes through the low CRC byte, in order. Relative to the first callback, these comprised four `0x39` at 0–0.072 s, four `0x30` at 0.105–0.191 s, 16 short `0x20` at 0.218–2.033 s, four `0x2E` with payload `00` at 2.498–2.573 s, and six final short `0x20` at 2.603–2.983 s. The last two `0x20` prefixes carried `02 03 05 FF 00`. The CRC-valid `0x39` used the ordinary decoder's CRC-guarded terminal-high handling. The other prefixes lack independent full-CRC confirmation. Times are receiver callbacks, independent of the operator's approximate hold duration.

The C3 saved 16,796 blocks with no gaps or wire fragments. The DevKit saved 229 blocks, with one sequence gap and one wire fragment despite the firmware reporting zero queue drops. Neither reported rearm errors. Both returned to idle RX. An earlier preflight stopped before the gesture when the DevKit was unavailable. The observed one-way traffic agrees with the earlier `0x2E` timing in HW-032 and HW-033. This trial identifies the handset's transmitted sequence with the motors off. It cannot establish when a powered J406 enters programming or which frame triggers it. Private originals and decodes are under `captures/local/blind5-situo-prog-opener-20261213T145732Z/`.

## HW-088 — Powered blind 5 jog during a captured Situo PROG hold

2026-12-13, about 15:02 UTC. For the powered repeat the operator was cued to use only blind 5, select Situo channel 5, hold rear PROG once until the first jog and then release. The operator reported about three seconds of hold, blinking LEDs, and a blind 5 jog. The exact jog and release times and the other blinds' power states were not independently logged. Both ESP32s only received at the HW-087 tunings and firmware. No ESP RF transmission, second PROG press or enrollment action occurred during the recording.

Both receivers recovered the same 34 byte-for-byte prefixes through the low CRC byte from `C439C2` to `00003F`. Relative to the first callback, these comprised four `0x39` at 0–0.072 s, four `0x30` at 0.105–0.193 s, 16 short `0x20` at 0.223–2.034 s, four `0x2E` with payload `00` at 2.498–2.573 s and six final short `0x20` at 2.603–3.043 s. The last two carried `02 03 05 FF 00`. Command order, counts and `0x2E` timing matched the unpowered run. No full frame met both CRC bytes at nominal settings or during the offline 37800–39000 symbols/s check in the carrier-associated interval. The prefixes describe the handset sequence, and the jog provides physical evidence that the gesture worked on the powered motor. The jog was not synchronized with RF, so the frame that triggered it remains unknown.

The C3 saved 9,139 blocks and the DevKit 208. Neither reported drops, gaps, wire fragments or rearm errors. Both returned to idle RX. Raw captures and decodes are private under `captures/local/blind5-situo-prog-powered-20261213T150147Z/`.

## HW-089 — Situo MY/STOP while moving and stationary

2026-12-13, about 15:28 UTC. The operator used Situo channel 5 to raise blind 5, then tapped MY/STOP and reported that it stopped. In a separate window, the operator tapped MY while stationary and reported that the blind started upward, reversed and ended fully down. The exact reversal time and whether other blinds moved were not resolved. Both boards received at the HW-087 tunings and firmware. Private originals and decodes are under `captures/local/blind5-situo-my-stop-20261213T152721Z/`.

Both receivers independently decoded the same CRC-valid frames from `C439C2` to `00003F` for the two MY taps. The Execute (`0x00`) payload was `01 43 D2 00 20 D2 00 00` in both cases, with counters 43032 and 43035. Both windows also yielded `0x20` payload `02 FF 01 43 02 0C 00 00`. The stationary tap yielded an additional decoded `0x20` with payload `02 FF 01 43 02 05 FF 00`. The captures do not establish whether the same companion was transmitted during the moving tap and missed. About 37.7 seconds after the stationary MY Execute, the C3 decoded a DOWN Execute (`01 43 C8 00 00 00`) from a different, unassigned source, `2EB9F3`. Both boards decoded its companion. The capture does not establish a cause for the reversal or identify the original favorite position.

Each board decoded nine CRC-valid frames, eight shared. The C3 saved 18,193 blocks and finished with no gaps, drops, fragments or rearm errors. The DevKit saved 326 blocks with no sequence gaps and two wire fragments. Its final stats request timed out, so the file is marked incomplete. A subsequent passive query confirmed idle RX and capture inactive on the DevKit. The C3 also returned to idle RX.

## HW-090 — Situo favorite save and recall on blind 5

2026-12-13, about 15:38–15:41 UTC. The operator placed blind 5 at a new partway position on Situo channel 5. The operator reported a confirmation jog during one long center MY hold. After moving away and briefly tapping MY from rest, the operator confirmed the new favorite worked. The exact height, slat angle, jog timestamp and any intermediate reversal during recall were unreported. Both ESP32s received at the HW-087 tunings and firmware. Private originals, timing markers, decodes and partial-frame summaries are under `captures/local/blind5-situo-my-favorite-20261213T153801Z/`. The earlier waiting window was closed cleanly before the test began.

| Part of gesture | Command and payload from `C439C2` to `00003F` | Counters |
| --- | --- | --- |
| Save hold, opening Execute | `00` · `01 43 D2 00 20 D2 00 00` | 43052 |
| Save hold, initial companion | `20` · `02 FF 01 43 02 0C 00 00` | 43053 |
| Save hold, updates | `20` · `02 FF 01 43 02 05 xx 00`, with `xx` advancing from `02` to `16` hex | 43054–43074 |
| Save hold, closing companion | `20` · `02 FF 01 43 02 05 FF 00` | 43075 |
| Short recall after moving away | The same opening Execute, initial companion and closing companion. No advancing updates recovered. | 43082–43084 |

Both receivers independently reconstructed identical prefixes through the low CRC byte for all 24 save counters and all three recall counters. In the save window the C3 recovered 52 prefixes including repeated copies, and the DevKit recovered 42. The first advancing update followed the first Execute prefix by about 0.50 seconds. Updates advanced every 0.25 seconds through about 5.50 seconds, with the last closing copy at about 5.58 seconds. The recall prefixes spanned about 0.48 seconds. These are receive callback intervals. Both standard decodes fully validated the save opening Execute and the initial and closing companions. The advancing updates and this particular recall are supported by the matching partial prefixes. The only opcodes recovered during the save were `00` and `20`. The extended `20` sequence distinguishes the hold from the tap. The experiment leaves open the exact frame or hold threshold that triggers the write and whether the DIY C3 can reproduce the save or recall.

The C3 saved 24,628 blocks and the DevKit 982. Both captures completed with zero sequence gaps, reported drops or rearm errors. Both returned to idle RX. No bench RF transmission or motor power change was needed. [Somfy Situo favorite procedure](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=2) · [Somfy J4 io Protect favorite recall](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=42)

## HW-091 — Situo wheel direction and blind 5 slat motion

2026-12-13, about 16:06–16:07 UTC. The operator held the Situo upright and facing them, with channel 5 selected and blind 5 stationary. A turn of the exposed wheel surface toward the top of the handset slightly straightened the slats. A later turn toward the bottom tilted them the opposite way and may have crossed several detents. The operator reported no height change. The A/M position, per-group mode and exact number of detents in the second gesture were unreported. Both ESP32s received at the HW-087 tunings and firmware. Private originals, timing markers and decodes are under `captures/local/blind5-situo-wheel-20261213T160153Z/`.

| Exposed wheel surface | Execute `00` payload | Companion `20` payload | Distinct Execute counters |
| --- | --- | --- | --- |
| Toward the top, slats toward open | `01 43 D2 00 20 CC A2 00` | `02 FF 01 43 0E 0C 00 00` | 43085 |
| Toward the bottom, slats toward closed | `01 43 D2 00 20 CD 2E 00` | `02 FF 01 43 0D 0C 00 00` | 43087, 43089, 43091 |

All rows came from handset source `C439C2` to `00003F`. Both receivers decoded the toward-open Execute with a full valid CRC. The DevKit fully validated closing Execute copies at counters 43087 and 43091. Both receivers reconstructed the closing Execute at counter 43089 through the low CRC byte. The DevKit recovered four Execute copies and two companion copies per command in the prefix comparison. The three closing commands used the same `CD 2E` value with advancing counters, showing three separate steps rather than a larger value in one command. The observed directions and Execute parameters agree with the C3 tilt encoding carried into `develop` in commit `59c2a29`. The two transmitters use independent identities, and the C3 tilt commands do not copy the Situo's companion frames.

The C3 saved 50,077 blocks, and the DevKit saved 270. Both completed with zero sequence gaps, wire fragments, reported drops or rearm errors and returned to idle RX. No bench RF transmission or motor power change occurred during the session.

## HW-092 — Situo UP and DOWN change tilt before travel

2026-12-13, about 16:08 UTC. In a separate recording after HW-091, the operator briefly pressed UP on Situo channel 5. The slats straightened to horizontal before blind 5 began rising. The operator pressed MY/STOP, then DOWN. The slats tilted toward vertical before the blind began descending. A second MY/STOP burst followed on air. The final physical stop and A/M selector position were unreported. Both ESP32s received at the HW-087 tunings and firmware. Private originals, timing markers and decodes are under `captures/local/blind5-situo-travel-20261213T160748Z/`.

| Sequence | Execute `00` payload | Counter |
| --- | --- | --- |
| UP | `01 43 00 00 00 00` | 43093 |
| MY/STOP | `01 43 D2 00 20 D2 00 00` | 43096 |
| DOWN | `01 43 C8 00 00 00` | 43099 |
| MY/STOP | `01 43 D2 00 20 D2 00 00` | 43102 |

All recorded frames with valid CRC came from channel 5 source `C439C2` to `00003F`. They included the usual `20` companion frames. The C3 fully validated UP, and the DevKit independently recovered its prefix through the low CRC byte. Both fully validated DOWN and the first MY/STOP Execute. Both recovered the second MY/STOP Execute through the low CRC byte. No separate wheel Execute decoded in the labeled sequence. The slats' initial tilt was observed as part of ordinary travel, with the shorter UP and DOWN payloads distinct from the wheel Execute payloads in HW-091.

The C3 saved 15,381 blocks with six CRC-valid frames. The DevKit saved 317 blocks with five CRC-valid frames, all shared with the C3. Both captures completed and both boards returned to idle RX. Neither capture had sequence gaps or wire fragments, and neither board reported drops or rearm errors. No bench RF transmission or motor power change occurred during the session.

## HW-093 — C3 channel upgrade preserves blind 5 control

2026-12-13, about 21:00 UTC. The running single-identity C3 reported source `51039D` and last reserved counter 48 before the upgrade. A private USB export and local flash backup were saved. The partition table read from the board matched the build, and the flash command wrote only the application at `0x10000`. New ELF `1b162574b307e2fd78e7ff4a048875bf9f6d8d00a96c77c8ad94ae89284516a4` mapped the existing `oneway` record to CH5 in place. Passive readback matched the old source, key and counter. CH1–CH4 were empty and CH6 was rejected. The default unnumbered status mapped to the same CH5 record.

The operator confirmed all blinds powered and authorized two CH5 UP/STOP checks with a C3 reboot between them. The DevKit at 868994934 Hz decoded CRC-valid frames from `51039D` carrying counters 49/50 before reboot and 51/52 after it. The operator confirmed blind 5 rose and stopped twice and saw no other blind move. The C3 returned to idle RX after both command pairs. Motor power was untouched. Raw DevKit recording and sanitized command results are under `captures/local/c3-blind-channels-20261213T210026Z/`.

## HW-094 — Two C3 channels with all blinds powered

2026-12-13, about 21:03 UTC. With all blinds powered, the operator confirmed Situo channel 1 controlled only blind 1. Holding its rear PROG opened the window with only blind 1 jogging. CH1 started empty and generated source `47B1A5`. The C3 sent the one-way PROG sequence and the DevKit decoded four full copies each of `0x39` and `0x30`. The operator saw a second jog on blind 1 and none on the other blinds. The C3 retained CH1's credentials in its own NVS record and a private copy was saved.

The DevKit decoded CH1 UP and STOP with counters 3/4, followed about six seconds later by CH5 UP and STOP with counters 53/54. The operator confirmed only the corresponding blind rose and stopped for each check, and that ordinary Situo channel 1 and 5 control still worked. Both ESP32s retained the HW-093 setup and motor power was untouched.

## HW-095 — CH1 unpair and re-enroll with the same C3 identity

2026-12-13, about 21:05–21:07 UTC. All five blinds remained powered. The operator used the already enrolled Situo channel 1 to open the programming window. Only blind 1 jogged. The C3 sent the same CH1 PROG gesture as enrollment using source `47B1A5`, with `0x39` at counter 5 and `0x30` at counter 6. Only blind 1 gave a second jog. The DevKit fully validated the subsequent C3 UP and STOP at counters 7/8, and the operator reported blind 1 stayed still on both. Ordinary Situo channel 1 still controlled blind 1. This verifies removal by the shared PROG gesture for this J406.

The operator opened a fresh window using Situo channel 1. Only blind 1 jogged after the opener and after the C3 sent the same gesture again at counters 9/10. After a C3 reboot, the DevKit decoded CH1 UP and STOP at counters 11/12. The operator observed only blind 1 rise and stop, and confirmed the Situo still worked. CH5 retained the same source and counter 54. CH2–CH4 remained empty. A private USB backup of both identities was refreshed with the final reserved counters. No motor power was switched and both boards returned to idle RX.

The shared HW-093 through HW-095 DevKit recording completed with 1,396 blocks, zero wire fragments and zero sequence gaps. Offline replay recovered 67 CRC-valid C3 frames and confirmed both PROG frame types for all three CH1 bursts. These tests establish the add/remove behavior of the gesture on this installation. The specific frame that caused each motor-side change is unresolved. Originals and decodes are in `captures/local/c3-blind-channels-20261213T210026Z/`.

## HW-096 — CH1 opens J406 programming for CH2 add and removal

2026-12-13, about 21:16–21:18 UTC. Replayed the existing HW-088 and HW-094–095 DevKit captures offline. The Situo on groups 1 and 5 sent a one-way `0x2E` with plain payload `00` and CTRL1 `0x20` about 2.5 seconds into the hold. Offline MAC checks agreed with the existing one-way signing algorithm for the captured `0x2E`, `0x20` and `0x39` frames. The bench build added `bench oneway open-window 0xNN CHANNEL` to test `0x2E` alone, signed with the selected controller's own existing identity. The C3 application-only upgrade preserved CH1 and CH5. ELF `0197defe41e13631e57e032b8c21ab18149690a762fff5bab10941b26d54d347` was used at 868950104 Hz. The DevKit listened at 868994934 Hz. All five blinds stayed powered, and the Situo stayed untouched during both programming windows.

| Step | C3 identity and counter | Observed outcome |
| --- | --- | --- |
| Open the first window | CH1 `47B1A5`, `0x2E` at 13 | Only blind 1 jogged. |
| Add and verify CH2 | New CH2 `59D0FB`, `0x39` and `0x30` at 1/2, then UP/STOP at 3/4 | Only blind 1 jogged, then rose and stopped on CH2. |
| Open the second window | CH1 `47B1A5`, `0x2E` at 14 | Only blind 1 jogged. |
| Remove and check CH2 | CH2 `59D0FB`, `0x39` and `0x30` at 5/6, then UP/STOP at 7/8 | Only blind 1 jogged. It stayed still on CH2 UP/STOP. |
| Check the original controls | CH1 UP/STOP at 15/16, then ordinary Situo group 1 | Only blind 1 rose and stopped on CH1. The Situo still worked. |

The DevKit decoded four CRC-valid copies of each standalone opener and at least two valid copies of every other listed C3 frame. The CH2 gestures followed the respective opener command results by about 21 and 9 seconds. This establishes that on this J406, the authenticated `0x2E` burst from a controller already enrolled on the motor is sufficient to open a window for both add and removal. The full window duration and behavior on other models were outside this test. CH2's local identity was retained and was not controlling blind 1 at the end. Both boards returned to idle RX. The DevKit saved 183 blocks with zero drops, gaps, rearm errors or wire fragments. Originals and decodes are private under `captures/local/c3-prog-window-20261213T211550Z/`.

## HW-097 — Enroll the remaining C3 blind channels

2026-12-13 UTC. All five blinds remained powered. The SuperMini ran the existing HW-096 build (`0197defe41e13631e57e032b8c21ab18149690a762fff5bab10941b26d54d347`) at 868950104 Hz. The DevKit monitored at 868994934 Hz. Before each enrollment the operator checked that normal operation of the matching Situo group moved only the intended blind, then opened its programming window with rear PROG. The C3 sent the enrollment gesture only after the operator confirmed a jog on that blind alone. This trial used the currently flashed firmware without reflashing or switching power to any motor. Private originals and command records are under `captures/local/c3-enroll-remaining-20261213T213043Z/`.

- **CH2 on blind 2.** Reused source `59D0FB`, which had been removed from blind 1 in HW-096. The operator reported only blind 2 jogged at both the opener and C3 enrollment. The DevKit decoded the enrollment frames at counters 9/10 and UP/STOP at 11/12. Only blind 2 rose and stopped, and Situo channel 2 still worked.

- **CH3 on blind 3, initial attempt.** Situo channel 3 source `C439C0` sent the long PROG sequence and the operator reported only blind 3 jogged. The C3's newly stored source `75D7B9` sent PROG at counters 1/2, about 7.4 seconds after the Situo's `0x2E`, then UP/STOP at 3/4. The DevKit decoded both C3 enrollment frame types and both movement commands. The operator could not confirm a second jog and reported no movement on the C3 test or on the subsequent Situo commands. The DevKit decoded intact Situo channel 3 UP and tilt frames after the test. The operator confirmed blind 3 was fully down with room to rise. The saved C3 identity was retained. No cause established.

- **CH4 on blind 4.** Created source `52F807` and sent PROG at counters 1/2. Only blind 4 jogged when the Situo opened programming, and only blind 4 gave the enrollment jog. The C3 sent two authorized UP/STOP checks at 3/4 and 5/6. The operator confirmed only blind 4 rose and stopped on the second check and confirmed Situo channel 4 still worked.

- **CH3 retest.** The operator later confirmed Situo channel 3 worked again. A C3 UP/STOP recheck using the same identity at counters 5/6 produced no motion. The C3 stayed at its original placement. A fresh Situo-opened window and one retry reused `75D7B9` at counters 7/8, about 7.7 seconds after the Situo's `0x2E`. A second jog was unconfirmed and UP/STOP at 9/10 did not verify C3 control. The operator clarified that an apparent later jog followed a brief Situo channel 4 PROG press. Ordinary channel 3 control returned after that event. They initially found no channel 4 association from that press. In a separate subsequent handset test, the operator successfully added channel 4 to blind 3, then removed it again and restored one Situo channel per blind. The later handset observations were not synchronized to the RF trace. The programming window duration and the reason the C3 was not accepted remain unresolved.

The DevKit recording completed with 3,598 blocks, zero reported drops or rearm errors, zero sequence gaps and zero wire fragments. Offline replay decoded 72 CRC-valid C3 frames across CH2–CH4. All decoded C3 MACs matched the saved identity records, and each decoded `0x30` carried the corresponding wrapped key. This verifies the content as received at the DevKit, with motor reception still unknown. A private USB backup contains all five identities and their final reserved counters. CH3's local identity exists and enrollment is unverified. CH1, CH2, CH4 and CH5 have verified ordinary C3 control across the bench trials.

## HW-098 — Fresh CH3 identity restores C3 control of blind 3

2026-12-14, about 08:57–09:04 UTC. With all five blinds powered, the operator held the Situo next to the C3 antenna and verified that its channel 3 moved and stopped only blind 3. The DevKit recovered associated UP and MY/STOP companion traffic. A USB disconnect interrupted an earlier arming attempt. The monitor reconnected at a different Linux port and the test used its stable serial-by-ID path.

The C3 radio placement and RF settings were held constant from HW-097. The application-only trial build (`8ea807daac5831199089c3dc0a28711336b5fd73aafa38e3c57a4698d216a4f4`) stored a fresh CH3 identity in `oneway3trial`, separate from the original `75D7B9` record. After the Situo opened a window on blind 3, the C3 enrolled the fresh source `689A9D` at counters 1/2. Only blind 3 gave the enrollment jog. The operator confirmed only blind 3 moved and stopped on C3 UP/STOP at 3/4 and the Situo still worked.

A temporary adoption build (`c6a1f761a024569361d1ce725a56f200f5af29414239654ccb84c84bf9d28f15`) committed an archive of the original record at `oneway3orig`, then copied the working identity with counter 4 to the normal CH3 record. The original standard ELF (`0197defe41e13631e57e032b8c21ab18149690a762fff5bab10941b26d54d347`) was restored to the app partition. Readback matched the adopted CH3 identity and all four other channel records. The operator confirmed only blind 3 rose and stopped on the standard firmware at counters 5/6. Both boards returned to idle RX. No motor power was switched. The archived original identity has no verified motor association and was retained without another RF attempt.

The DevKit decoded both enrollment frame types and each C3 UP/STOP action. Its recording completed with 713 blocks, zero gaps, zero wire fragments and zero reported drops or rearm errors. Success with a fresh identity at the same placement supports an identity-specific explanation for HW-097. It cannot separate the address, key, initial sequence, prior motor association state or a transient reception difference. The current five-channel credentials and counters were saved privately. Originals and decodes are under `captures/local/c3-blind3-identity-compare-20261214T085729Z/`. The one-off trial utility is preserved locally under the tag `archive/c3-ch3-identity-trial` at `d687b20`.

## HW-099 — Shared one-way command service through USB

2026-12-14, about 09:38–09:42 UTC. The application-only upgrade to C3 ELF `16823c80b5f783115296eb85da5532afc5285a5c887a4bbf66905767e467eb5e` preserved all five IDs, keys and counters. The C3 remained at 868950104 Hz. The DevKit monitored independently at 868994934 Hz. The USB grammar and reply schema were unchanged. Passive C3 capture start and stop left counters unchanged and restored idle RX. All five drives remained powered and the Situo was untouched during the RF checks.

The operator confirmed the five directed UP/STOP checks each moved only their matching blind, in order CH1 through CH5. The DevKit decoded both actions on each channel at counters 17/18, 13/14, 7/8, 7/8 and 55/56 respectively. CH1 then opened blind 1 programming with `0x2E` at counter 19. The DevKit decoded the CH2 programming gesture at counters 15/16. The operator saw the jog on blind 1 and confirmed CH2 UP/STOP at counters 17/18 worked on blinds 1 and 2 alone.

The C3 reported transmitting the second CH1 opener at counter 20 and the removal gesture on CH2 at 19/20. The operator saw both jogs on blind 1. The initial cleanup movement at CH2 counters 21/22 was unobserved by the operator. On the authorized repeat at 23/24, only blind 2 rose and stopped. The C3 rebooted and readback matched the expected identities and final counters 20, 24, 8, 8 and 56. A refreshed five-identity backup was saved privately. No motor power was switched and both boards returned to idle RX.

The first DevKit session ended after a capture-statistics timeout, with 219 blocks and one wire fragment. It confirmed the five individual checks, first opener, CH2 add and the two-blind movement. The second opener and removal fall outside the independent decode and are supported by the C3 replies and physical observations. A fresh DevKit session decoded both cleanup checks and closed normally with 340 blocks and zero wire fragments. Private recordings and command results are under `captures/local/c3-command-service-20261214T093804Z/` and `captures/local/c3-command-service-20261214T094108Z/`.

## HW-100 — Multi-channel Python panel through USB

2026-12-14, about 10:01 UTC. All five drives remained powered. The panel sent commands on the HW-099 firmware over the C3 native USB link, with the C3 tuned to 868950104 Hz and the DevKit monitoring at 868994934 Hz. The test invoked the actual Tk channel selectors and UP and STOP buttons under Xvfb. It sent UP and STOP on CH2 at counters 25 and 26, then on CH4 at counters 9 and 10. The operator confirmed only blind 2 rose and stopped on the first check and only blind 4 rose and stopped on the second. Motor power and enrollment were left alone.

The C3 reported completing four RF copies per action. The DevKit independently decoded CRC-valid copies of all four actions, with three CH2 UP, four CH2 STOP, three CH4 UP and two CH4 STOP frames. Their source IDs, payloads and counters matched the panel commands. Recording closed normally with 57 contiguous capture blocks and no reported drops or rearm errors. The monitor returned to idle RX. Raw capture, decode and timed panel action records are in `captures/local/c3-multi-channel-panel-20261214T095942Z/`.

The passive panel check read all five channel records. The 34 host tests and seven native suites passed. The movement check covered UP and STOP on CH2 and CH4. The panel's tilt and programming actions were exercised in host tests. The desktop panel was opened for the operator's own check before merge.

In the subsequent manual desktop check, the operator reported partial response on CH2 and no response on CH3. CH1, CH4 and CH5 behaved normally. The Situo then controlled blinds 2 and 3 normally, and both channels worked when retried through the panel. The manual check had no independent RF recording, and the panel result during the misses is unknown. The sequence of events does not establish that the handset restored C3 control.

At about 10:08 UTC, the operator repeated the checks directly in the desktop panel with all drives powered and without using the Situo during this pass. CH2 rose, stopped on command, then descended to its lower limit and stopped there. CH3 rose and stopped, then descended and stopped on command. The DevKit decoded CRC-valid copies of every action, at CH2 counters 49–51 and CH3 counters 30–33. The capture completed with 103 blocks and zero reported drops or rearm errors. The monitor returned to idle RX. Raw capture and final decode are under `captures/local/c3-multi-channel-panel-20261214T100745Z/`. The initial intermittent behavior did not recur. If it returns, record the direction and available travel, panel result and counter, DevKit decode and motor response before trying the handset.

## HW-101 — First CH6 group UP and STOP

2026-12-14, about 10:22 UTC. All five drives were powered and in view. The operator left the Situo untouched. The test invoked the CH6 UP and STOP buttons in the desktop panel. CH6 used the five saved C3 identities on the existing HW-099 firmware. The C3 reported four RF copies of each command, and the DevKit decoded all ten actions. All five blinds rose. Blinds 1, 2, 4 and 5 stopped on command. Blind 3 continued to its upper limit. The group STOP check remains open.

The host measured 756 ms from the UP click to the last C3 reply and 757 ms from the STOP click to the last C3 reply. The DevKit measured 531 ms from the first decoded UP on CH1 to the first decoded UP on CH5 and 562 ms across the corresponding STOP frames. These are command timings. For CH3, the first decoded STOP came about 1.035 s after its first decoded UP. Earlier successful individual CH3 checks in HW-100 had about 2.724 s from UP to STOP and 4.213 s from DOWN to STOP. This difference gives a testable timing hypothesis. Physical motion timing was not measured.

The DevKit decoded three copies of CH3 STOP at counter 35. They matched the expected payload and authenticated against the saved CH3 key. All 29 decoded command copies across the group also authenticated against their corresponding keys. The DevKit recorded 151 blocks with zero reported drops or rearm errors. Its capture confirms the frames at the monitor's location. Whether blind 3 received them remains unknown. Final C3 counters were 26, 53, 35, 21 and 75. A private USB backup was refreshed and both boards returned to idle RX. Raw capture, decode and timed panel events are under `captures/local/c3-ch6-group-control-20261214T102120Z/`.

## HW-102 — Individual CH3 DOWN and STOP at five seconds

2026-12-14, about 10:36 UTC. Blind 3 started at its upper limit after HW-101. All five drives remained powered. A Linux USB protocol error during preflight prevented the panel from reading the C3. Resetting the C3 native USB device restored access. Readback confirmed the same firmware, CH3 identity, counter 35 and idle RX before transmitting.

The test invoked DOWN and STOP in the individual CH3 panel with a nominal five-second interval. The operator confirmed only blind 3 descended and that it stopped on the C3 command. The C3 reported four copies of each action. At the DevKit, the first decoded STOP followed the first decoded DOWN by 4.970 s. The DevKit decoded two CRC-valid DOWN copies at counter 36 and four CRC-valid STOP copies at 37. The recording completed with 26 blocks and zero reported drops or rearm errors. Raw capture, decode and timed panel events are under `captures/local/c3-ch6-group-control-20261214T103451Z/`.

This confirms individual CH3 control with the longer interval. The prior group trial differed in direction, elapsed time and transmissions on other channels. It remains open whether the earlier miss was due to timing, reception or another factor. A matched CH3-only trial in the same direction with an interval near one second would help test the timing hypothesis.

## HW-103 — CH6 two-second UP and DOWN checks

2026-12-14, about 10:37 UTC. With all five drives powered, the test invoked CH6 UP and STOP two seconds apart and paused for the physical observation. The operator confirmed all five rose and stopped. The test then invoked CH6 DOWN and STOP two seconds apart. All five descended. Blinds 2–5 stopped on command. Blind 1 continued to its lower limit.

The C3 reported four copies for each of the 20 individual actions. The DevKit decoded every action and all 63 decoded copies authenticated with their saved keys. Across both passes, the first decoded STOP frames spanned 558–562 ms from CH1 to CH5. Per-blind movement-to-STOP intervals measured 1.940–2.029 s. For blind 1, the first decoded STOP followed the first decoded DOWN by 1.999 s. The DevKit recovered three valid copies of that STOP at counter 30 with the same execute payload and copy cadence as the successful UP STOP at counter 28. This confirms transmission at the monitor and leaves reception or acceptance at blind 1 open. The earlier CH3 STOP miss in HW-101 did not recur here. Two seconds did not eliminate group STOP misses.

The capture closed with 302 blocks and zero reported drops or rearm errors. Final C3 counters were 30, 57, 41, 25 and 79. Both boards returned to idle RX and the private identity backup was refreshed. Raw capture, decode and timed panel events are under `captures/local/c3-ch6-group-control-20261214T103714Z/`.

## HW-104 — C3 browser deployment and read-only LAN check

2026-12-14. The C3 SuperMini with CC1101 was connected over native USB and identified by MAC `b8:1f:3f:2d:21:3c`. Built the configured `c3-supermini-usb-wifi-rx-tx` image under ESP-IDF v5.5.6 from `37b9a7b` plus the task-tracking commit. The live partition table matched the previous and new builds byte for byte. Esptool v4.14 wrote the 894,976-byte application at `0x10000` and verified the data. USB `info` reported the expected ELF SHA-256 `5676c2ffb4f76bea5380bdfcb7fe1e94acb5cab3ff8829bd16ef33ba42334b7d`.

The C3 served the exact embedded page at `http://192.168.64.103/`. Chrome opened the page, selected CH6 and refreshed, showing five saved identities. LAN discovery matched the USB source IDs and counters for CH1–CH5. The private readback before the flash and after the browser check matched all five IDs, keys and counters. The C3 finished in idle receive at 868950104 Hz with capture inactive. No movement or pairing command was issued.

The first HTTP connection attempt after the flash timed out. The LAN page and API subsequently responded, while USB `wifi status` reported `connecting` without an address and `http status` reported `ready`. The ARP entry for the serving address matched the C3 MAC. The station status discrepancy remains open. Live command ordering, capture coexistence and recovery from interrupted movement requests are outside this check. Private artifacts are under `captures/local/c3-browser-deployment/` and `build/c3-browser-deployment-verified/`.

## HW-105 — Browser direction labels

2026-12-14. Chrome verified the heavier travel arrows and the two filled tilt triangles at desktop and mobile widths. A local HTTP stub verified that Tilt Up submits `tilt-open` and Tilt Down submits `tilt-close`, including CH6. The configured ESP-IDF v5.5.6 image retained the installation's partition layout. Esptool verified the application-only flash, and the SuperMini reported ELF SHA-256 `c119598b981d292ef5a1bd4e8a08e06ff8612d1a7c96a9a6f089727423adc54d`.

The C3 served the revised page at its existing LAN address. Chrome rediscovered all five identities, and USB readback confirmed their saved IDs, keys and counters matched the pre-flash readback. The radio remained in idle RX. No commands were sent to the blinds during verification.

## HW-106 — Live browser diagnostics

2026-12-14. After the C3 was reconnected, esptool v4.14 wrote the verified 897,856-byte Diagnostics application at `0x10000`. USB confirmed ELF SHA-256 `9a6625d052dda8c68d53339337c0e17c26e0b06f8e8370eb8fee5ee1f58c8a7c` and idle RX with capture inactive. The five stored IDs, keys and counters matched their pre-flash readback.

At `http://192.168.64.103/`, Chrome confirmed that Diagnostics starts collapsed, opens and closes, and shows all five source IDs and last reserved counters. The displayed values matched LAN discovery and USB readback. The verification used read-only requests.

## HW-107 — Browser and USB diagnostics comparison

2026-12-14. The firmware was rebuilt after the power outage and the exact browser page was verified in the configured Wi-Fi image. The first live check found that the ESP-IDF ELF hash helper returned nine hexadecimal characters. Encoding the application description with the same formatter as USB restored the full hash. Esptool verified the application-only flash of the 902,336-byte image. Its reported ELF SHA-256 was `59c32a6e2fd8d7149e288ffffae7e21eccf940aa5dbfae6487e5b1ff6eb5f00c`.

Chrome opened Diagnostics below the control panel, verified the closed default, and showed the expected CH3 and CH6 records. The HTTP radio frequency and state, capture state and drops, and full firmware hash matched USB. RSSI was available in RX. Starting and stopping a passive USB capture was reflected in the HTTP snapshot. The radio finished in idle RX. All five stored IDs, keys and counters matched their pre-flash readback. The live test sent no blind commands. Latest transmission rendering was checked against a local browser stub.

## HW-108 — Live C3 USB and Wi-Fi integration

2026-12-14, approximately 20:51–20:55 UTC. Used the installed C3 browser firmware `59c32a6e2fd8d7149e288ffffae7e21eccf940aa5dbfae6487e5b1ff6eb5f00c` at 868950104 Hz and the independent receive-only DevKit `bd31fb6bbb24add4b6df40cf31113aeee608ede0036ad2a482e9aa7d0cbb223e` at 868994934 Hz. All live requests addressed the enrolled CH5 identity `51039D` and used individual tilt steps. The first USB and HTTP readbacks agreed on counter 119.

| Check | Result |
| --- | --- |
| Capture coexistence | While passive capture ran on the C3, HTTP diagnostics reported active capture and the tilt request returned HTTP 409. Counter 119 stayed unchanged through capture stop. A fresh HTTP tilt reserved 120. The DevKit decoded and authenticated three copies of 120, the only CH5 counter in this window. |
| Overlapping USB and HTTP | The HTTP-first pair was submitted 26.8 ms apart and went out as counters 122 and 123. The USB-first pair was submitted 26.2 ms apart and went out as 124 and 125. Both requests in each pair were pending before the lead response. Both interfaces reported four copies per command, and the DevKit authenticated 3, 4, 3 and 4 copies in counter order. |
| Interrupted HTTP request | The client reset its TCP connection 35 ms after sending the POST, before a response was readable. A fresh status read showed 126. Repeating the request with its original ID returned HTTP 409 with `duplicate_command` and left the counter at 126. A fresh request ID used 127. The DevKit authenticated exactly four copies each of 126 and 127. |
| Reboot continuity | A diagnostic radio reset advanced the configuration ID from 1 to 2. An esptool `read_mac` with hard reset restarted the C3 and returned the configuration ID to 1. USB and HTTP both still showed CH5 `51039D` at counter 127, and the saved key matched. The next HTTP tilt used 128, and the DevKit authenticated all four copies. |

All completed comparison windows had zero DevKit drops and zero rearm errors. Both boards finished in idle RX. This verifies transport behavior and authenticated RF at the monitor. Physical slat response was outside the measured outcomes. The intermittent individual and group STOP symptoms remained unresolved.

One initial ordering attempt submitted only the HTTP lead because TCP connection setup took over three seconds. The C3 reserved 121, and the DevKit decoded four CRC-valid copies. The paired retry established TCP before starting the timed window. A separate read-only preflight also timed out during TCP connection setup before sending its HTTP request. Six subsequent status requests completed in about 11–19 ms. The cause of the intermittent connection delays remains open.

The private harness, original RF captures, HTTP and USB event timestamps and decoded frames are in `captures/local/c3-wifi-verification-20261214T205134Z/`. The bench used application firmware already on the boards.

## HW-109 — USB open causes C3 TCP connection delay

2026-12-14. Reproduced the HW-108 connection delay using read-only CH5 status requests, the existing C3 firmware `59c32a6e2fd8d7149e288ffffae7e21eccf940aa5dbfae6487e5b1ff6eb5f00c`, and the Linux bench laptop. Correlated the C3 uptime reported by USB `radio rssi` with Ethernet, ARP and TCP headers on the laptop's managed Wi-Fi interface. The host showed no reassociation events in the test window. The captured C3 ARP traffic used MAC `b8:1f:3f:2d:21:3c` throughout. AP-side event logs were unavailable.

Three standard pySerial opens each left the C3 with 63–88 ms of uptime. The laptop retransmitted SYNs before the C3 responded, with 3.09–4.06 s from the start of the connection call to establishment. Three subsequent default-versus-atomic comparisons reproduced the delay on each default open. In each atomic trial the same C3 preserved its uptime and TCP connected in 6–18 ms while the USB port remained open.

The Linux CDC-ACM opening sequence asserts both modem control lines. pySerial 3.5 then clears DTR and RTS in separate operations. The C3 resets in the intermediate state with RTS asserted and DTR clear. Clearing the pair together skips that state. The Linux host tool selects this behavior for the Espressif native USB Serial/JTAG device, USB ID `303a:1001`. [ESP32-C3 technical reference manual, §§30.3.1 and 30.4](https://documentation.espressif.com/esp32-c3_technical_reference_manual_en.pdf#page=771) · [pySerial 3.5 POSIX serial source](https://github.com/pyserial/pyserial/blob/v3.5/serial/serialposix.py)

The production fix passed six open and close cycles alternating the stable symlink and `/dev/ttyACM0`. All 15 fresh TCP connections completed in 3.8–18.7 ms with zero SYN retransmissions. C3 uptime increased across every open. The C3 reported its correct IP over USB, and a passive capture start and stop were visible through HTTP while the CH5 status and counter stayed intact. The DevKit continued to use the standard USB bridge path. All 44 host tests passed. These checks cover Linux native USB opens and the observed bench delay.

The private timing scripts, scoped network headers, neighbor changes, and host association state are in `captures/local/c3-wifi-connection-delays-20261214T210141Z/`.

## HW-110 — Minimum Wi-Fi modem sleep test image

2026-12-14. Built the configured C3 Wi-Fi profile with ESP-IDF v5.5.6 and minimum Wi-Fi modem sleep enabled. The option defaults off. The test image seeds a SHA-256 HMAC DRBG for identity creation from hardware entropy before Wi-Fi starts. The existing NVS layout is unchanged. The live partition table matched the build, and esptool wrote and verified only the 902,688-byte application at `0x10000`. USB confirmed ELF SHA-256 `7104b779f796001699ba3ba29d7cff7af144664db587c0b8f9c41c64bb169533`, active `min_modem`, and the same IPv4 address. All five saved IDs, keys and counters matched the private pre-flash readback. The browser, diagnostics endpoint and all five HTTP channel records were reachable.

A three-second passive RF capture recorded 438 blocks with zero drops or rearm errors and returned to inactive capture. Both Wi-Fi configurations built successfully. All eight native suites and 44 Python host tests passed.

The same Linux host made three fresh HTTP requests to `/api/status?channel=1` in each mode, with 30 seconds between requests. All six succeeded. Total times were 296, 12 and 17 ms on the baseline and 157, 59 and 93 ms with minimum modem sleep. The first baseline request followed the pre-flash partition read and reset. The access point beacon and DTIM intervals were outside this check.

2026-12-15. The operator reported about 42 mA average at idle and 50 mA during normal browser use. The Fluke 175 showed 42 mA minimum and 117 mA maximum during rapid refreshes. With no browser or API activity, displayed current typically varied between 41 and 47 mA with occasional readings of 70–90 mA. The separately reported 42 mA minimum and the approximate display range came from the operator's observations. At 5.00 V, the idle reading corresponds to about 210 mW, a 60% reduction from the 105 mA (525 mW) baseline. The operator reported no perceptible change in page or API response during normal use and after 30 seconds idle. The current variations are consistent with the station periodically waking for Wi-Fi traffic, though the meter readings do not identify which events caused the rises. The 117 mA reading is the observed meter maximum.

2026-12-15 follow-up. The C3 was absent from USB and the last known address did not answer before the operator reconnected and powered it. USB then showed 22 s uptime, the trial image, and `min_modem` online at the original address. The channel status request returned HTTP 200 with a 40 ms time to first byte. The bench host on the configured SSID observed channel 11, a 100 TU beacon interval, and DTIM period 1. This verifies recovery after powering the controller. An access-point interruption while the C3 stayed powered was deferred at the operator’s request.

In an operator-driven browser trial, CH5 ran two UP → STOP cycles and CH6 ran one UP → STOP cycle followed by DOWN. The operator reported normal physical operation and no perceptible slowdown. The independent DevKit decoded CRC-valid frames for CH5 and all five members of both the group movement and group STOP. Using the first valid capture callback for each action, the two CH5 UP-to-STOP intervals were approximately 1.64 s and 5.53 s. CH6 intervals were approximately 2.87–2.93 s per blind, with about 0.80 s between the first and last decoded STOP. These timings describe the received RF sequence. Browser click timestamps and individual physical stop times were not measured. The recorder closed normally with 272 blocks and zero drops or rearm errors. Original and decoded files are `devkit-stop-trial.jsonl` and `devkit-stop-trial.frames.jsonl` in the private trial directory.

Private bench readbacks and HTTP timing data are under `captures/local/c3-wifi-min-modem/` in the main checkout. The previous application used for the baseline matches the rollback image under `build/c3-browser-diagnostics-parity-verified/`. The exact modem-sleep application is archived under `build/c3-wifi-min-modem-verified/`. AP reconnect without a C3 reboot remains a follow-up. Bench coverage used the existing enrolled identities.

## HW-111 — Live C3 system diagnostics

2026-12-15. Built both C3 controller profiles with ESP-IDF v5.5.6. ELF checks passed and both partition tables matched. Esptool wrote and verified the 909,200-byte Wi-Fi application only. USB reported ELF SHA-256 `8a6f7963a682fb33a5d4bc00d2906b76829f7a8a1ca8fd39de6f02de5b33eb9d` and `min_modem`. All five saved IDs, keys and counters matched the private pre-flash readback. The live browser and USB snapshots showed increasing uptime and association age, a USB reset reason, Wi-Fi signal and heap usage. The browser ticked uptime locally. During a four-second passive capture, HTTP continued to read the live diagnostics. Capture recorded 566 blocks with zero drops or rearm errors and returned to inactive.

Eight native suites passed with and without UndefinedBehaviorSanitizer, and 44 Python host tests passed. Native fixtures covered brownout and watchdog labels, a station disconnect reason, unset telemetry, and queued and pre-RF command timing. A Chrome stub verified STOP timing and confirmed that uptime ticks without triggering HTTP requests. All on-board checks were passive. Live watchdog and brownout injection, access-point loss, and timing for a live movement command were outside this diagnostics trial. Private records and the browser check are under `captures/local/c3-system-diagnostics/`. The deployed image is under `build/c3-system-diagnostics-verified/` and the preceding image remains under `build/c3-wifi-min-modem-verified/`.

## HW-112 — Flashed firmware Git provenance

2026-12-15. Built and checked all four firmware profiles with ESP-IDF v5.5.6. The first Wi-Fi ELF recorded the tracked working tree as dirty. A clean rebuild recorded commit `70b9ae1c2b614ddce11ca7cbb5d5531aa2d7de7d`. Switching between it and the test-plan-only commit `61fbcc677b2bf0ca2fb7c1342d4974b2d472747c` updated the embedded revision in the same build directory. Rebuilding the same clean revision preserved the exact ELF. Running the metadata generator without Git or a checkout produced JSON `null`. Eight native suites and 45 Python host tests passed. A browser stub verified the dirty label.

After confirming the installed partition table matched the build, esptool wrote and verified the 909,632-byte application only. USB `info` and HTTP diagnostics agreed on commit `61fbcc677b2bf0ca2fb7c1342d4974b2d472747c`, clean state, version `0.1.0`, and ELF SHA-256 `9ff063f4ba8d2ce966ac836c2b3027647e182f4b62e3b877c645fc02f58a920e`. The live browser and Python desktop Diagnostics both displayed `61fbcc677b2b`. The C3 stayed on the minimum modem sleep configuration and returned to idle RX. All five saved IDs, keys and counters matched. Hardware verification used passive reads.

The deployed image and its build configuration are under `build/c3-firmware-git-verified/`. Private live snapshots and the browser check are under `captures/local/firmware-git-provenance/`. The prior application remains under `build/c3-system-diagnostics-verified/`.

## HW-113 — Numbered power-profile current measurements

2026-12-15. The operator began measuring the numbered `c3-supermini-usb-wifi-tx-psNN` profiles, `ps00` through `ps15`, for input current, min (idle/use), avg (idle/use), max (idle/use).

Used instruments:
1. Fluke 175 True RMS multimeter
2. SIGLENT SPD3303C bench power supply (PS shorthand)

Profile settings are from the [build definitions](../firmware/build_profile.py). CC1101 state applies between RF operations. Maximum Wi-Fi modem sleep uses a listen interval of three beacons.

| Profile | Build profile settings | Min (mA) IDLE* / USE** | Avg (mA) IDLE / USE | Max (mA) IDLE / USE | Live variation measurement (mA) | Test conditions / notes |
|---|---|---:|---:|---:|---|---|
| `ps00` | Wi-Fi modem sleep off,     CC1101 IDLE,  CPU fixed 160 MHz,  auto light sleep off | 86  / 87  | 88  / 89 | 89 / 110 | | |
| `ps01` | Wi-Fi modem sleep off,     CC1101 IDLE,  CPU DFS 40–160 MHz, auto light sleep off | 84  / 82  | 85  / 86 | 86 / 107 | | |
| `ps02` | Wi-Fi modem sleep off,     CC1101 SLEEP, CPU fixed 160 MHz,  auto light sleep off | 86  / 86  | 87  / 87 | 89 / 112 | | |
| `ps03` | Wi-Fi modem sleep off,     CC1101 SLEEP, CPU DFS 40–160 MHz, auto light sleep off | 82  / 82  | 84  / 84 | 86 / 106 | | |
| `ps04` | Wi-Fi modem sleep minimum, CC1101 IDLE,  CPU fixed 160 MHz,  auto light sleep off | 25  / 25  | 29  / 31 | 88 / 94  | FLUKE: 24-35, PS: 20-60 | |
| `ps05` | Wi-Fi modem sleep minimum, CC1101 IDLE,  CPU DFS 40–160 MHz, auto light sleep off | 16  / 16  | 20  / 26 | 83 / 104 | FLUKE: 15-21, PS: 10-70 | |
| `ps06` | Wi-Fi modem sleep minimum, CC1101 IDLE,  CPU DFS 40–160 MHz, auto light sleep on  | 5   / 5   | 10  / 17 | 82 / 101 | FLUKE:  5-12, PS: 0-80  | |
| `ps07` | Wi-Fi modem sleep minimum, CC1101 SLEEP, CPU fixed 160 MHz,  auto light sleep off | 23  / 23  | 26  / 40 | 84 / 103 | FLUKE: 23-29, PS: 20-80 | |
| `ps08` | Wi-Fi modem sleep minimum, CC1101 SLEEP, CPU DFS 40–160 MHz, auto light sleep off | 14  / 14  | 17  / 28 | 80 / 96  | FLUKE: 14-20, PS: 10-80 | |
| `ps09` | Wi-Fi modem sleep minimum, CC1101 SLEEP, CPU DFS 40–160 MHz, auto light sleep on  | 5   / 5   | 10  / 30 | 83 / 112 | FLUKE:  5-12,  PS: 0-60  | |
| `ps10` | Wi-Fi modem sleep maximum, CC1101 IDLE,  CPU fixed 160 MHz,  auto light sleep off | 23  / 23  | 25  / 40 | 85 / 136 | | |
| `ps11` | Wi-Fi modem sleep maximum, CC1101 IDLE,  CPU DFS 40–160 MHz, auto light sleep off | 13  / 13  | 15  / 35 | 82 / 98  | FLUKE: 13-20, PS: 10-80 | |
| `ps12` | Wi-Fi modem sleep maximum, CC1101 IDLE,  CPU DFS 40–160 MHz, auto light sleep on  | 2.6 / 2.6 | 5.4 / 20 | 82 / 116 | FLUKE:  2-11, PS: 0-80 | |
| `ps13` | Wi-Fi modem sleep maximum, CC1101 SLEEP, CPU fixed 160 MHz,  auto light sleep off | 21  / 21  | 23  / 32 | 84 / 100 | FLUKE: 21-27 | |
| `ps14` | Wi-Fi modem sleep maximum, CC1101 SLEEP, CPU DFS 40–160 MHz, auto light sleep off | 12  / 12  | 14  / 29 | 80 / 110 | FLUKE: 12-19, PS: 10-60mA | |
| `ps15` | Wi-Fi modem sleep maximum, CC1101 SLEEP, CPU DFS 40–160 MHz, auto light sleep on  | 2.6 / 2.6 | 5.0 / 23 | 74 / 99  | FLUKE: 2.7-12 | |

* IDLE - >=60s no using of web interface or anything. Simply start a measurement and leave the device idling.
** USE - 10-20s heavy usage, spam web page refresh, press a few buttons. This measurement only perhaps make sense for the max measurement, since min should be the same as IDLE, and avg should be just a higher value held up by heavy usage and starts falling to IDLE levels with decreased usage.

Min/Avg/Max values are probably not very precise since FLUKE probably has quite a low sampling rate and might miss many peaks and valleys.

Note: AVG falls over time since at the start of each measurement I spam wifi requests which raises current consumption, e.g. ps12 goes from IDLE=5mA to max spam browser refresh from start=60mA
Note: Most important measurement I believe is the IDLE Avg.

The bench supply delivered 5 V, measured with a dedicated multimeter at the ESP32 board power pins. USB was disconnected for all runs. The firmware source revision was `004aba1b822c`. AP beacon interval and DTIM were unknown.

For a continuously powered controller with infrequent browser use, use `ps12` as the default production profile. It averaged 5.4 mA idle and 20 mA during the browser workload, compared with 88 mA idle for `ps00`. It keeps the CC1101 in IDLE between RF operations. The 0.4 mA idle advantage of `ps15` is small relative to the precision of this comparison. If maximum modem sleep causes HTTP reachability or latency problems at the installation location, try `ps06` with minimum modem sleep and 10 mA measured idle average. On deployed firmware `f140dc647af0`, the operator confirmed AP outage recovery, working commands including STOP, and a quick page load after idle with working controls. The acceptance observations were qualitative.

## HW-116 — CC1101 standby pilot

2026-12-15. Built the Wi-Fi controller with continuous RX, CC1101 IDLE and CC1101 SLEEP, keeping minimum Wi-Fi modem sleep and the installed partition layout. Eight native suites and 46 host tests passed. The native fixtures cover parked diagnostics, wake failure before counter reservation, a queued STOP from SLEEP and capture rejection. The original deployed continuous-RX image returned RX during passive capture and recorded 747 blocks with no reported drops. A subsequent HTTP request timed out around USB close, and a later uptime snapshot showed a restart.

The first application-only flash of the IDLE pilot completed and verified, but the scripted HTTP diagnostics check did not succeed. The cause was not established. The original application was restored and subsequently confirmed by matching the full ELF hash, RX state and all five saved sources. The CH3 counter increased from 193 to 197 between channel readbacks. A follow-up build reduced the HTTP diagnostics stack frame by writing diagnostics into the existing response buffer.

The operator powered the original continuous-RX image from the external 5 V bench supply with USB unplugged. Before the measurement, HTTP diagnostics confirmed the original ELF hash, RX and minimum modem sleep. The operator reported about 48 mA average, corresponding to about 240 mW at 5 V. The observed maximum and exact averaging window were not supplied.

After the operator reconnected USB, the original app was read back as ELF `9ff063f4ba8d2ce966ac836c2b3027647e182f4b62e3b877c645fc02f58a920e`, with all five identities present and radio MARCSTATE 13. The first resumed IDLE check stopped before capture because it compared against a stale CH3 sequence value of 193; the operator had advanced that counter to 204 during intervening use. No identity data was changed, and the original app was restored. With a fresh channel snapshot, application-only flash of the IDLE image (`59c3af7f15ba541ecf9a8109ef3c4545a7126142a7098c58f00094c8d821be6a`) verified. USB info and radio status worked, HTTP diagnostics reported the expected image and IDLE state, and five seconds of passive capture woke the radio into RX and returned it to IDLE. The capture recorded 738 blocks with zero drops and rearm errors. After 30 seconds idle, the channel 1 HTTP status matched the fresh channel record and returned in 90.9 ms. All five channel records remained unchanged. This verifies the live IDLE transition and capture wake path; it does not yet verify current draw.

The operator then measured the installed IDLE image from the same external 5 V supply with USB unplugged. They reported an approximate average of 35 mA, a minimum of 24 mA and a maximum of 102 mA. At 5 V nominal, the approximate average is 175 mW. The averaging interval and voltage measured during this pass were not reported, so compare the result as approximate.

After the operator reconnected USB, the SLEEP image (`33de9da5bc55be7534b965743794da02156e3aecbfb4de6f01564fc35b4af4ff`) was flashed to the application partition and verified. USB info and radio status worked, HTTP diagnostics reported SLEEP, and five seconds of passive capture woke the radio into RX and returned it to SLEEP. The capture recorded 730 blocks with zero drops and rearm errors. After 30 seconds idle, channel 1 HTTP status matched the fresh channel record and returned in 105.3 ms. All five channel records remained unchanged. This verifies the live SLEEP transition and capture wake path; it does not yet verify current draw.

The operator measured SLEEP with no web requests and reported 22.8 mA minimum, 88.5 mA maximum and 27.5 mA average. During heavy use they reported 30 mA average and 102 mA maximum. The averaging intervals and measured voltage were not supplied. Compared with the approximate 35 mA IDLE average, the no-request SLEEP average is about 21% lower. Both values are operator-reported bench readings.

The operator noted that blind control felt somewhat intermittent at the beginning of the SLEEP measurement, then returned to working. They clarified that the deeper power-saving mode may not be related to this behavior. The observation was not isolated to the standby mode, so no causal link is established.

SLEEP current measurement and passive capture verification are complete. Remaining work is to check wake-to-RF behavior and confirm no effect on ordinary blind control under observation. Originals, status snapshots and application logs are under `captures/local/c3-cc1101-standby-20261215T085656Z-i2It5D/` in the main checkout. [Single-source setup](HARDWARE.md#bench-power-measurements)


## HW-115 — Minimum modem sleep recovers after access-point loss

2026-12-15. The operator interrupted and restored the installation access point while the C3 and laptop stayed powered. The AP served channel 11 with a 100 TU beacon interval and DTIM period 1. The C3 used its deployed clean build `61fbcc677b2b` in minimum modem sleep mode. Before the outage, three fresh HTTP status calls after 30 seconds idle returned HTTP 200 in 94.8–95.7 ms. The same laptop used this AP, so its WLAN link and the interactive session also went down. A persistent native USB session sampled `wifi status` and `system diagnostics` about twice a second and stored the evidence locally.

The first C3 disconnect was observed at 08:44:09.701 UTC. The C3 reported `connecting` until it regained the original IPv4 address at 08:46:42.965 UTC, 153.264 s after the observed loss. The laptop reported association again at 08:46:53.325 UTC, and the fresh status request returned HTTP 200 in 178.3 ms. The elapsed intervals include AP unavailability and laptop reassociation as applicable. The AP's first available beacon was outside the measurements. USB uptime rose continuously throughout the trial. The disconnect counter reached 63 at the first successful HTTP response, then reached 64 in a later snapshot. A subsequent read confirmed HTTP status, idle RX, all five channel records and 117 s of current association uptime.

Prepared a `WIFI_PS_NONE` build for comparison. Its SDK configuration differs from the deployed image only in the minimum modem sleep option, and the firmware source files are the same. The ELF profile check passed, and the partition table matched byte for byte. The comparison image was left unflashed and the modem-sleep image remains deployed. The AP recovery comparison between modes, current measurements, and movement latency were outside this run. Measurement logs are under `captures/local/c3-power-baseline-20261215T083850Z-MiqIq9/` in the main checkout.

## HW-117 — Matched Situo and C3 STOP on blind 3

2026-12-15. The operator tested upstairs blind 3 from mid-travel using Situo channel 3 and the C3 browser panel on CH3. The C3 was on clean Git revision `61fbcc677b2b` with minimum Wi-Fi modem sleep enabled and the CC1101 programmed to 868950104 Hz. The independent receive-only DevKit monitored at 868994934 Hz. Motor power and enrollment were left as found. The Situo recording was armed under the initial CH2 plan. The operator switched the trial to CH3 before using the handset, and analysis selected the known CH3 source.

The operator completed ten Situo UP → MY/STOP → DOWN → MY/STOP cycles and reported normal physical response except that the last STOP took three presses. The operator was unsure about button pressure. The DevKit decoded nine UP, nine DOWN, and twelve distinct STOP Execute commands, as well as companion Write Private frames. After the last decoded DOWN, three distinct STOP Execute commands were decoded at 1.467 s, 3.265 s and 4.048 s. The first yielded two CRC-valid copies. This confirms the handset emitted a STOP during the affected interval. Mapping every detected burst to a specific press is limited by the lack of button timestamps and the partial handset decode. The Situo recording closed with zero reported drops or rearm errors.

The C3 browser run reproduced the reported fault in its first cycle. The operator confirmed UP started travel and the first STOP did not stop it. The DevKit decoded all four authenticated copies of UP at counter 79 and all four authenticated copies of STOP at counter 80, 1.637 s later. It also decoded repeated STOP attempts at counters 81–83, with three, four and four authenticated copies, respectively. Their short STOP Execute payload was `01 43 D2 00 00 00`; the Situo used `01 43 D2 00 20 D2 00 00` and also emitted companion traffic. One diagnostics read after the original attempts reported the latest CH3 STOP queue wait as 73 µs and RF send duration as 112.477 ms. The authentication check used the saved CH3 key, with only the match result retained.

The operator later reported that blind 3 ignored C3 UP, DOWN and tilt. The DevKit continued to decode authenticated transmissions for all those actions using the same CH3 identity. The Situo then moved and stopped the blind during the same recording. The operator reported that C3 commands still initially failed after the Situo check. They then reloaded the page, pressed **Refresh channels**, and reported that C3 UP and STOP worked. The final captured sequence contained UP at counter 104 and STOP at counters 105 and 106. The first of those STOP bursts followed UP by 1.304 s. Browser clicks and read requests were not timestamped, so individual presses and the reload cannot all be aligned with particular bursts.

From counter 79 through 106, the monitor decoded at least two CRC-valid copies of each of the 28 consecutive C3 commands, and all 90 decoded copies authenticated. The C3 stayed up, retained the same CH3 source and reported no Wi-Fi disconnects. The browser reload and channel refresh read identities and diagnostics through `GET /api/channels` and `GET /api/diagnostics`. Those handlers do not issue commands, reset the radio or modify the saved counter. The recovery followed two UI actions and an elapsed interval, so this run does not establish a causal effect from refresh. Transmitter placement relative to the motor and which burst the drive received were unmeasured.

Both receive-only recordings closed normally, with 3,462 Situo blocks and 977 browser-run blocks and zero reported drops or rearm errors. Original recordings, checksum manifest, decodes, notes and C3 snapshots are in the main checkout under `captures/local/individual-command-20261215T081342Z-syToSk/`. The DevKit returned to inactive capture and the C3 stayed in idle RX. No firmware or enrollment changes were made. Offline decoding and the 45 host tests passed.

## HW-118 — CH3 failure persists through browser refresh

2026-12-15. After HW-117, the operator reported that blind 3 again ignored C3 commands and that repeated page reloads and **Refresh channels** did not restore it. Blind 1 still responded to the C3 during the failure. The operator confirmed that the Situo worked normally on blind 3. The DevKit decoded Situo CH3 UP and companion traffic after the monitored C3 attempts.

The C3 reported source `689A9D` with last reserved counter 125 before the monitored check. The operator pressed CH3 UP and then DOWN. The browser reported **Sent 4/4** for both, and blind 3 did not respond. The independent DevKit decoded three authenticated UP copies at counter 126 and one authenticated DOWN copy at 127. The DOWN callback followed UP by 3.717 s. Readback after the commands showed no Wi-Fi disconnects and reported a 74 µs queue wait and 112.467 ms RF send duration for DOWN. The receiver heard fewer copies than the transmitter reported completing. Reception at the drive remains unknown.

The operator later reported that C3 control worked, failed again and recovered during the same session. They observed UP, DOWN and an eventual STOP after several presses. The successful presses were not individually timestamped. No change in C3 placement was confirmed. The DevKit decoded all 18 consecutive C3 commands at counters 126–143, and all 54 decoded copies authenticated. The capture closed normally with 558 blocks and zero reported drops or rearm errors. Final readback showed idle RX and no Wi-Fi disconnects. The main checkout holds the original, checksum, analysis and status snapshots under `captures/local/individual-command-20261215T082750Z-wgbafI/`.

After the recorder stopped, the operator confirmed that blind 3 again responded to every C3 command they tried with the C3 at its original position. A read-only LAN snapshot showed uninterrupted C3 uptime, zero Wi-Fi disconnects, the same CH3 identity, and counter 164. The operator subsequently reported that all five blinds responded to every C3 command they tried. The follow-up commands were outside the RF recording. Recovery at the original position leaves the cause unresolved.

## HW-119 — Deploy v0.1.0 to the C3

2026-12-16 local, 2026-12-15 23:15 UTC. Rebuilt `c3-supermini-usb-wifi-tx-ps12` from the clean `v0.1.0` merge commit `8f3e4a5` with ESP-IDF v5.5.6. Reused the Wi-Fi configuration from the deployed `f140dc647af0` build. Esptool confirmed the expected C3 MAC and read back a partition table matching the new image. It wrote and verified the 925,488-byte application at `0x10000`.

USB and LAN diagnostics reported firmware version `0.1.0`, profile `ps12`, the clean release commit, and ELF SHA-256 `5a8faf9df128fd01866e6cca998511b73940b0aa6d0e207ee48d581aca6a739c`. The browser page loaded at the same LAN address, USB reported maximum Wi-Fi modem sleep, and the radio returned to IDLE with capture inactive. The five stored IDs, keys and counters matched their pre-flash values. All verification requests were read-only. Physical blind response was outside this check. The configured image and verification logs are under `build/v0.1.0-c3-deployment.IO5nJe/`.

## HW-120 — Deploy v0.1.0 to the DevKit receiver

2026-12-16 local. Built `devkit-usb-rx` for the ESP32 DevKit V1 from clean release commit `8f3e4a5` with ESP-IDF v5.5.6. Esptool confirmed ESP32-D0WDQ6 rev 1.0 on the CP210x port and wrote and verified the bootloader, partition table and 213,456-byte application using the complete flash manifest. The C3 was outside the flash operation.

USB at 921600 baud reported firmware `0.1.0`, profile `devkit-usb-rx`, the clean release commit and ELF SHA-256 `c9e1a874e5227e8a8f0d63f2c7768f981c56aeaad3ec40e034d7b8315ccda6e2`. The CC1101 reported RX at 868994934 Hz. A four-second passive capture started and stopped with zero blocks, drops or rearm errors and returned to idle RX. No known RF source was used. The image, flash log and capture are under `build/v0.1.0-devkit-deployment.ilOwp2/`.

## EXP-001 — Reference CC1101 receive and activity

**Status:** Planned. **Objective:** Compare a known working remote with the background and validate the on-air profile and original pulse recording.

- Record SuperMini revision, radio PCB/crystal and antenna, firmware ELF hash, GPIO assignment, active frequency, rate, deviation, bandwidth and mode.
- Record distance, antenna placement, selected group, button, duration and the time of each press. Start at 868.95 MHz, 2-FSK, 38.4 ksym/s, 19.2 kHz deviation and 270.833 kHz receiver bandwidth.
- Save equal-duration background and reference sessions. Record five normal DOWN presses and whether the authorized blind moves. Save an independent GDO0/2 or SDR trace if available. Compare the original RMT pulses and any valid frame bytes.
- Save originals under `captures/local/` and note the paths and results here. Interpret queue drops, partial chunks, and near-noise-floor RSSI before drawing conclusions.

## EXP-002 — Local versus working installation

**Status:** Planned after EXP-001. Follow [DIAGNOSTICS.md](DIAGNOSTICS.md) for matched remote and motor trials. The depleted-battery history, previously observed motion after a power interruption, apparent cross-control and failed jog attempts are observations recorded in the [specification](../PROJECT_SPEC.md). Their causes have not been established.
