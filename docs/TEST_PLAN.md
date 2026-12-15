# Test plan

## Hardware-independent

1. Build with the pinned compiler and inspect the ESP32-C3 app and bootloader outputs. See [BUILD.md](BUILD.md).
2. Native C tests run the same CC1101 driver against a fake SPI bus. They check frequency/bitrate/bandwidth/deviation quantization, RSSI sign conversion, status-address access, readback mismatch, fault rejection, state timeout and the allowed RX strobes.

   ```text
   cmake -S tests/native -B build/native
   cmake --build build/native --config Debug
   ctest --test-dir build/native -C Debug --output-on-failure
   ```

3. Run `python -m unittest discover -s host/tests -v` inside the host virtual environment. The suite uses unchanged public Flipper bytes, synthetic timings, CRC corruption, unknown commands, chunk seams/gaps, alternate MAC placement, truncated file checks and a simulated serial connection.
4. Optionally replay the public SDR recording and compare with rtl_433. See [SW-004](EXPERIMENTS.md#sw-004--real-off-air-pulse-replay) for the input hash, tool version and command.
5. Exercise the installed CLI with the synthetic recording. Expect one valid 2W frame with source `445566`, destination `112233` and unknown opcode `aa`. Confirm that reusing the source path for output fails and source bytes remain unchanged.

## Bench acceptance

| Check | Procedure and pass condition |
| --- | --- |
| M1 USB and boot | Flash the bare C3. Reconnect USB. Enumerate the port, call `info` twice, and confirm stable firmware identity and clean responses. Check that running without a radio fails gracefully. |
| M2 SPI and configuration | Wire from the hardware page. Read `status` and `registers`. Confirm register addresses/values, repeat `reset`, retune each centre and power cycle. Scope the CS/SO/SCLK timing if identification fails. |
| M3 activity and RSSI | Record several background snapshots. Press an authorized reference remote at measured distance and compare RMT observations and GDO2 with a logic analyzer. Verify RSSI across several distances with equivalent orientation. |
| M4 capture integrity | Compare RMT timing with GDO0 logic traces. Capture 60 seconds with repeated reference presses and inspect counts, gaps, rearm errors and behavior at stop. Induce host-side backlog and verify reported drop counts and valid USB framing on recovery. |
| M5 attached host | Configure, observe registers and RSSI, capture with annotation, stop both with duration and Ctrl+C, and compare the preserved JSONL against derived output. Unplug during a disposable trial and verify recovery and partial-record reporting. |
| M6 air decode | Independently record the working reference. Compare UART cells, sync, frame bytes and CRC with a logic trace or SDR decoder, including short and long presses, wheel, different groups and channels. Verify that apparent 2W replies can be distinguished from 1W repeats. |
| RX-only | Before motor trials, compare a nearby spectrum trace with the receiver powered down/up and during USB commands. Check expected LO leakage/background separately. The source and native test verify the allowed command strobes. |

Preserve original traces and label externally generated data. Treat locally observed results, upstream reports and software tests as distinct evidence.

## Board profiles and second receiver

Build the [three stock profiles](BUILD.md#firmware-profiles) and run `python tests/check_firmware.py` in ESP-IDF. Check that selecting `IDF_TARGET=esp32` with `IOHC_BUILD_CONTROLLER=ON` fails configuration. The host test `test_devkit_burst_split_across_serial_records` checks a simulated four-record burst with shared timestamps and a frame spanning a boundary.

For hardware acceptance identify the DevKit port and check `info` for `devkit-usb-rx`, valid pins, radio and capture readiness. Confirm CC1101 RX state, then record quiet air followed by a known remote at a safe location. Verify a CRC-valid frame, sequence continuity, queue drops, full buffers, stop and restart. Compare against the C3 receiving the same traffic. Inspect GDO2 and GDO0 if the DevKit misses bursts. Check for late arming and return to idle after carrier loss. Any radiated discovery test requires separate authorization.

## Firmware Git provenance

Build with tracked changes, then commit those changes and rebuild in the same build directory. Check the full commit and dirty flag in the ELF or in the running image. Switch between clean commits with identical firmware sources and verify that an incremental build reports each checked-out commit. A source tree without Git metadata should report `git: null`. Compare USB `info` with `GET /api/diagnostics` on a flashed C3 and verify that both the browser and Python desktop panel show the short revision and preserve the firmware version and ELF hash. [Flashed firmware revision](BUILD.md#flashed-firmware-revision)

## Offline controller validation

The native `controller` CTest runs in memory. It checks wire framing against the published J406 discovery and key-init headers with CRCs calculated independently via the host decoder. Synthetic inputs test key wrapping and movement authentication against fixed AES-128-ECB results generated with .NET AES. The tests exercise single-target enrollment, optional discovery confirmation, movement, STOP, refusal, cancellation, other-motor traffic, bad CRCs, packed symbol recovery and cumulative RMT edge timing. The pairing and command replies in these tests are simulated. [J406 reference](https://github.com/laberning/home_io_control/issues/19)

The native `controller_radio_exchange` CTest runs the CC1101 adapter against a fake SPI bus and generated RMT captures. It covers discovery without pairing, directed enrollment, position with challenge/response, retune before reply, long terminal marks, wrong-motor and corrupt replies, timeout, CCA denial and recovery after a failed send. It checks that initialization and an expired deadline do not invoke the waveform path.

The native `controller_bench_command` CTest checks the USB request grammar and requires the explicit PA byte. The Python CLI test verifies one serial request and rejects invalid input before opening a port. Use the opt-in build for the [USB bench command](BUILD.md#opt-in-discovery-bench).

Before using it near an installation, verify GDO0 is released before reset, GDO2 captures the expected data, and RMT emits the expected symbol timing. Measure when the CC1101 first reaches TX, when the waveform starts and ends, when it returns to RX and when capture is armed. Test CCA and fault shutdown with isolated bench equipment. Confirm that a discovery request is rejected during diagnostic capture and that `radio status`, `capture start` and `capture stop` work after a probe with a reply and after a timeout. The legacy bench-discover command listens on one configured centre. Continuous noise and fast replies still require hardware evidence. Identify the target address and the supported way to open that motor's pairing window before the [first active trial](DEVELOPMENT_PLAN.md#first-active-trial-upstairs).

### Recorded discovery scan

Run native and host tests first. The native harness checks command bounds, channel ordering, carrier extension, denied TX and one generated waveform. The host mocks exercise independent monitor cleanup, multi-channel separation, integrity checks, reply filtering and retry limits. Check all three firmware profiles with `tests/check_firmware.py`.

After separate authorization for hardware work, first verify the C3 reports scan support and both boards can record passively. Check alternate-channel monitor tuning with a known source. For an authorized single-probe test, compare the C3 and independent receiver recordings and record first RX latency, visit counts, raw gaps, dropped blocks, actual frequencies and restored RX state. Include a known off-channel response before claiming the scan works on hardware. An empty scan cannot distinguish absent traffic from missed timing or a closed discovery window.

### Single-motor pairing checks

The bench parser tests reject incomplete commands, broadcast targets and appended input. The fake-radio exchange exercises starting from discovery, ignoring corrupt and unexpected-motor replies, refusing to complete after discovery alone, and requiring the selected motor's key confirmation. It checks decoding across callbacks, interruption by a receive gap, and a denied follow-up after the selected motor replies. Build-profile checks verify that the two receive-only images exclude the pairing entry point and credential preparation. NVS persistence, same-channel discovery in the pairing adapter, and live key exchange require C3 bench verification. Keep the DevKit monitoring and distinguish a discovery response, a confirmed exchange, and a saved credential in the result. Test movement separately after enrollment.

### One-way controller regression checks

- The native controller test checks the STOP authentication input against a published IV vector and checks complete STOP and add-controller bytes against independent OpenSSL results. It passes the add frame through the RF symbol packer and passive decoder and checks that the two-way receiver ignores it.
- The native fake-radio test sends four copies with a 512-bit preamble and verifies RX after each copy. An expired deadline and a busy channel do not emit a waveform. The three-profile ELF check requires one-way transmit, frame generation and identity storage symbols in the opt-in bench firmware only.
- The native command execution checks cover submission by value, FIFO order, a full queue, single completion, movement rejection while capture drains, and a shared counter for direct and queued commands. Queued status reads the resulting counter. The native HTTP fixture checks route methods, channel discovery, allowed actions, key-free replies, rejected requests, and recovery of the reply mailbox after a delayed completion. The native one-way fixture verifies that a queued command past its start deadline consumes no sequence.
- The native HTTP fixture verifies the root HTML handler and that a duplicate request ID yields a single dispatcher submission. In a desktop and narrow browser view, serve the HTML with a local HTTP stub for discovery and commands. Check that opening the page only reads channels. Select an individual channel and then CH6 and exercise all five buttons. Hold the first CH6 movement reply while pressing STOP. Release the reply and verify that the other moves are skipped and every configured channel receives STOP. Return a 409 capture conflict, drop a command connection and omit one identity in discovery. Check the per-channel results and verify that the connection retry retains the same request ID.
- Open Diagnostics below the control panel with an individual channel selected, then switch to CH6. Verify that only the selected channel appears in the individual view and all five appear in CH6. Compare the shared radio state, programmed frequency, capture state and firmware hash against USB. Read the endpoint during passive capture and verify that capture is still active until explicitly stopped. A mocked send should populate only the corresponding channel's last transmission.
- Compare the shared `system` snapshot in `GET /api/diagnostics` and USB `iohc system-diagnostics PORT`. Verify that uptime advances, Wi-Fi RSSI is distinct from CC1101 RSSI, and the minimum free heap is at most the current free heap. Check null Wi-Fi fields when disconnected and an unavailable RF duration when a command never reaches the radio. In a browser stub, verify that uptime ticks without adding network requests and that a completed STOP displays browser round-trip, queue wait and RF send duration.
- On the configured Wi-Fi build, verify that channel discovery matches USB for CH1–CH5 and consumes no counters. With passive capture active, verify that HTTP movement returns 409 and preserves the counter. Preconnect TCP before the timed overlap, then test both USB-first and HTTP-first submission. Reset a client connection before its command reply and repeat the POST with the original request ID. Compare accepted counters to the monitor decode, then check counter continuity after reboot. These cases passed on CH5 in [HW-108](EXPERIMENTS.md#hw-108--live-c3-usb-and-wi-fi-integration).
- The hardware baseline is one motor, with C3 UP and STOP and ordinary Situo operation verified in [HW-086](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller). The DevKit captured the same C3 address and advancing sequence after the controller reboot. Physical movement confirms acceptance. Replay of a saved capture verifies what was on air and cannot establish new motor behavior.
- Before expanding the installation, check that an application upgrade preserves the enrolled blind 5 identity and continues its sequence. Check DOWN and STOP on blind 5, then enroll future identities one blind at a time. With explicit RF approval, check selectivity when all blinds are powered and verify normal handset control. Include a separate motor power-cycle check if persistence across motor power loss is a requirement.
