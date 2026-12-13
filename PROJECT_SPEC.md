# Project: ESP32-C3 io-homecontrol RF Diagnostic Toolkit and Blind Controller

## Project objective

Develop an open-source diagnostic toolkit and eventually a functional io-homecontrol controller using:

- ESP32-C3 SuperMini
- CC1101 868 MHz RF transceiver module
- USB connection to a PC
- Python-based PC diagnostic application

The project has two primary objectives, in order of priority:

1. Build a passive RF diagnostic system for investigating malfunctioning Somfy external Venetian blinds.
2. Develop an independent, legitimately paired io-homecontrol controller capable of operating the blinds.

Do not attempt to reverse-engineer everything from scratch. Investigate existing open-source implementations thoroughly and reuse proven code where technically and legally appropriate.

## Background and equipment

The installation consists of five external Venetian blinds.

Motor:
- Somfy J406 io Protect
- Product reference: 1210686B
- 6 Nm
- 24 rpm
- 230 V AC
- Integrated io-homecontrol radio transceiver

Remote:
- Somfy 5 Variation A/M io pure II
- Markings on the sticker on the back of the enclosure: 5137342B  MD3820
- PCB marking: 401RXT-140-03E
- Firmware sticker: L9411E FWA006 REV.E 091420
- Five selectable channels
- UP, DOWN, MY/STOP buttons and slat adjustment wheel
- Rear A, E and PROG buttons

Before the permanent failure, the local remote had increasingly frequent intermittent episodes. A normal button press, for example DOWN with group 1 selected, was followed by all visible indicators blinking and each of the five local blinds making an up/down movement in sequence. Repeated presses of the group selector sometimes restored normal control for a few seconds. There is no RF recording of an episode.

The remote's battery ran out and was then removed for approximately two weeks. After battery replacement the LEDs worked, but the remote could no longer operate the blinds.

An identical working installation and remote are available downstairs for authorized comparative testing.

At one point, after a power interruption, all five motors moved briefly. Later, four of the five apparently responded to operation of the downstairs installation. At the start of the investigation all five were reported raised and unresponsive. The cause of this behaviour is unknown.

Several early double power interruption attempts produced no observed jog. Later recovery trials restored normal Situo operation on all five matching groups. The independent C3 subsequently enrolled on blind 5 and passed UP and STOP after reboot. See the [verified baseline](docs/STATUS.md#verified-baseline) for the current state.

The diagnostic system must help investigate these observations without altering existing motor configuration.

## Task 1: Comprehensive research

Search GitHub, GitLab, technical documentation, relevant forums, issue trackers and other public sources for:

- io-homecontrol protocol documentation
- Reverse-engineered implementations
- ESP32 implementations
- CC1101 implementations
- One-way and two-way communication
- Passive packet capture
- Packet decoding
- Radio configuration
- Frame formats
- Command identifiers
- CRC algorithms
- Authentication architecture
- Legitimate device enrollment
- Venetian blind positioning and slat tilt
- Captured RF traffic and test vectors
- Somfy Situo and J4 io Protect documentation

Start with these resources:

### Protocol implementations

https://github.com/Velocet/iown-homecontrol

https://github.com/laberning/home_io_control

https://laberning.github.io/home_io_control/

https://github.com/OpenKNX/OFM-IOHomeControl

https://github.com/samr037/iohc-flipper

https://github.com/CyrilOpenSource/iown-homecontrol-esp32sx1276

https://github.com/psolyca/iown-homecontrol

https://github.com/rspaargaren/iohomecontrol

https://github.com/nicolas5000/io-rts-esp32-

https://github.com/merbanan/rtl_433

https://github.com/merbanan/rtl_433_tests

### Hardware and SDK resources

https://www.ti.com/product/CC1101

https://www.ti.com/tool/SMARTRFTM-STUDIO

https://github.com/jgromes/RadioLib

https://jgromes.github.io/RadioLib/

https://esphome.io/components/cc1101/

https://github.com/espressif/esp-idf

https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/

https://platformio.org/

https://github.com/pyserial/pyserial

### Manufacturer documentation

https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html

Verify that these URLs are valid and inspect their actual contents. Find missing repositories and follow references to related projects and forks.

Do not treat previous AI-generated protocol descriptions as authoritative.

Inspect actual source code, not just README files.

For each relevant repository, document:

- URL
- Purpose
- License
- Relevant commit hash
- Supported hardware
- Supported protocol features
- Relevant source files and functions
- Maturity and known limitations
- Whether it can be reused directly
- Whether a hardware adaptation is required
- Whether it contains useful tests or captures

Pay particular attention to iohc-flipper because the Flipper Zero uses CC1101 hardware.

Pay particular attention to Home IO Control and OFM-IOHomeControl because they appear to contain relatively complete controller implementations.

Investigate whether an existing implementation can be ported to CC1101 rather than developing an independent protocol stack.

Distinguish io-homecontrol from Somfy RTS. Do not accidentally use RTS radio configurations or protocol implementations.

Create docs/RESOURCES.md containing the resulting research bibliography and source-code references.

## Task 2: Document the radio and protocol

Create docs/PROTOCOL.md.

Investigate and verify:

- Radio frequencies
- Channel selection and hopping
- Modulation
- Symbol rate
- Frequency deviation
- Receiver bandwidth
- Preamble
- Synchronization sequence
- Bit order
- Physical byte framing
- Packet length encoding
- Source and destination addresses
- One-way versus two-way packet formats
- Command identifiers
- CRC coverage and calculation
- Authentication architecture
- Response timing
- Repeat transmission behaviour

Initial hypotheses from public reverse engineering include:

- 868.25, 868.95 and 869.85 MHz
- 2-FSK modulation
- 38.4 kbit/s
- Approximately 19.2 kHz deviation
- UART-like 8N1 framing
- 24-bit device addresses
- CRC-16/KERMIT

These are hypotheses to validate against the source repositories and eventually against RF captures from the actual equipment.

Record conflicting findings instead of silently choosing one.

For every important protocol detail, include links to the relevant documentation or source-code location.

## Task 3: Choose the development environment

Prefer ESP-IDF with C or C++ and CMake for the embedded firmware.

The developer is an experienced embedded C engineer familiar with STM32, VS Code, CMake, Git and hardware abstraction layers.

PlatformIO or Arduino may be used if technical analysis shows that they significantly improve reuse of an existing implementation.

Explain the framework decision before implementing it.

Provide a reproducible installation and build process suitable for Windows and Linux.

Pin all important dependency versions.

## Task 4: Hardware design

Target an ESP32-C3 SuperMini with an external 868 MHz CC1101 module.

Use SPI for register configuration, FIFO access and transceiver control.

Connect both GDO0 and GDO2 for maximum diagnostic flexibility.

Investigate:

- Packet mode
- Asynchronous serial mode
- Synchronous serial mode
- Hardware synchronization
- Raw demodulated bitstream capture
- UART-based reception
- Timer-based or RMT-based reception
- RSSI measurement
- Interrupt handling

Determine which capture mode is best suited to io-homecontrol.

Do not assume the standard CC1101 packet handler can transparently handle the io-homecontrol physical framing.

Create docs/HARDWARE.md with:

- Wiring diagram
- GPIO assignments
- Power requirements
- Antenna requirements
- Module-specific considerations
- Boot strapping pin considerations
- USB Serial/JTAG configuration

Use native ESP32-C3 USB Serial/JTAG where practical. Preserve its GPIO18 and GPIO19 connections.

Make pin assignments configurable.

## Task 5: Repository architecture

Create a clean, modular repository.

Suggested structure:

```text
iohc-toolkit/
├── README.md
├── LICENSE
├── firmware/
│   ├── CMakeLists.txt
│   ├── sdkconfig.defaults
│   ├── main/
│   └── components/
│       ├── cc1101/
│       ├── radio_port/
│       ├── rf_capture/
│       ├── host_transport/
│       └── iohc/
├── host/
│   ├── pyproject.toml
│   ├── iohc_toolkit/
│   │   ├── transport.py
│   │   ├── capture.py
│   │   ├── decoder.py
│   │   ├── analyzer.py
│   │   └── cli.py
│   └── tests/
├── captures/
│   ├── README.md
│   └── examples/
├── tests/
│   └── vectors/
├── third_party/
├── scripts/
└── docs/
    ├── RESOURCES.md
    ├── PROTOCOL.md
    ├── HARDWARE.md
    ├── ARCHITECTURE.md
    ├── DEVELOPMENT_PLAN.md
    ├── TEST_PLAN.md
    └── DIAGNOSTICS.md
```

Adapt this structure where justified.

Architecture requirements:

- Separate hardware-independent logic from ESP32-specific implementation.
- Separate protocol parsing from RF capture.
- Separate radio configuration from application logic.
- Minimize ISR execution time.
- Use bounded buffers and explicit overflow reporting.
- Avoid dynamic allocation in time-critical capture paths.
- Make components independently testable.
- Use consistent code formatting.
- Document public interfaces.
- Keep external dependencies minimal.
- Track licenses and upstream code attribution.

Preserve compatibility with a possible future STM32 port.

Do not unnecessarily duplicate mature external driver or protocol code.

## Task 6: Implement the initial firmware

The first working firmware must be strictly receive-only.

Implement:

1. USB serial communication.
2. CC1101 SPI initialization.
3. Chip identification and register readback.
4. CC1101 reset and initialization.
5. Configurable carrier frequency.
6. Configurable modulation, data rate, deviation and bandwidth.
7. RSSI measurement.
8. Raw register dump.
9. Continuous receive mode.
10. Initial RF activity detection.
11. Demodulated data capture.
12. Transfer of captured data to the PC.

The firmware must boot into a safe, non-transmitting state.

Provide a simple host command interface supporting operations conceptually similar to:

```text
info
radio status
radio registers
radio frequency <hz>
radio bandwidth <hz>
radio bitrate <bps>
radio deviation <hz>
radio rssi
capture start
capture stop
capture statistics
```

These are suggested commands, not a mandatory transport format.

Consider a text-based configuration interface and framed binary capture transport to prevent high-volume logging from corrupting captured data.

Every captured event should contain as much of the following metadata as the hardware allows:

- Monotonic timestamp
- Receiver frequency
- RSSI
- Capture mode
- Raw bits or bytes
- Data length
- Capture status
- Overflow indicators
- Radio configuration identifier

Preserve raw demodulated data, including frames that cannot be decoded.

Do not describe demodulated data as raw IQ samples. The CC1101 does not expose an SDR-style IQ stream.

## Task 7: Implement the initial Python host application

Start with a command-line application rather than a GUI.

Provide:

- Serial device enumeration
- Connection and disconnection
- Radio configuration
- Register readback
- Live RSSI display
- Capture start/stop
- Session annotations
- Raw capture storage
- Human-readable hexadecimal output
- Export to JSONL and CSV
- Offline capture loading
- Basic statistics
- Protocol decoder integration

Allow capture sessions to be annotated with labels such as:

- local_remote_channel_1_down
- local_remote_channel_1_up
- local_remote_channel_2_stop
- reference_remote_channel_1_down
- working_motor_power_on
- faulty_motor_power_on
- background_rf_activity

Keep the original capture data immutable.

Decoded and analyzed data should be separate derived outputs.

Design the file format so that an AI coding agent can directly inspect recordings, run analysis scripts and compare experiments.

Add automated tests using publicly available captures and synthetic test vectors.

A future GUI may provide:

- Live packet table
- RSSI versus time
- Frequency activity
- Packet filtering
- Address grouping
- Frame comparison
- Automatically highlighted changing bytes

## Task 8: Implement the passive protocol decoder

Reuse or adapt a proven io-homecontrol decoder where licensing permits.

Decode, when possible:

- Frame boundaries
- Length fields
- Source address
- Destination address
- Communication mode
- Command identifiers
- Payload
- Sequence counter
- Authentication field
- Received CRC
- Calculated CRC
- CRC validity

Preserve unknown fields instead of guessing their meaning.

Use the rtl_433 decoder and other public implementations as independent references.

Create regression tests that compare byte-exact results against validated captures.

Do not require authentication keys for passive analysis.

## Task 9: Create the diagnostic experiment plan

Create docs/DIAGNOSTICS.md.

The initial diagnostic experiments should include:

### Background RF activity

Measure activity on each relevant frequency with neither remote operating.

Investigate possible interference and persistent channel occupation.

### Local remote

Capture UP, DOWN and STOP on every channel.

Capture both short and long presses.

Capture the slat adjustment wheel.

Compare repeated commands.

Determine whether the remote generates structurally valid frames with correct CRCs.

### Working reference remote

With permission, perform the same measurements on the identical working remote downstairs.

Compare:

- Frequency
- Modulation
- Signal strength at comparable distances
- Packet length
- Packet timing
- Address structure
- Command identifiers
- CRC validity
- Sequence counter behaviour
- Repetition behaviour

### Working motors

Passively observe a working motor during normal operation and an authorized ordinary power cycle.

Determine whether motor-originated transmissions can be observed.

Establish whether the motor responds over RF to a one-way controller.

### Non-working motors

Repeat equivalent passive measurements on the non-working installation.

Compare observations against the working installation.

Do not treat the absence of RF responses as proof of hardware failure unless a working reference demonstrates that such responses should be present.

Document all hypotheses, experiments, results and unresolved questions.

## Task 10: Plan eventual controller functionality

Do not implement active transmission or pairing in the initial milestone.

After passive diagnostics are validated, investigate adapting a proven io-homecontrol controller implementation.

The eventual controller should use its own independent identity and participate in the supported enrollment procedure for authorized motors.

Do not impersonate an existing remote or interfere with the downstairs installation.

The intended final functionality includes:

- Explicit device enrollment
- Persistent controller configuration
- Up
- Down
- Stop
- Slat tilt
- Target position
- Position feedback, where supported
- Individual motor control
- Group control
- Communication status
- Diagnostic packet logs

Prefer two-way communication if it is supported by the actual J406 io Protect motors.

Preserve existing safety functions and motor limits.

Active RF functionality must be disabled by default and require explicit activation.

Account for applicable European frequency, transmission power and duty-cycle regulations.

Never automatically transmit during startup, scanning or passive diagnostic sessions.

## Task 11: Development plan

Create docs/DEVELOPMENT_PLAN.md with concrete milestones:

M0: Research completed and architecture selected.

M1: Reproducible ESP32 firmware builds and boots.

M2: CC1101 identification and register readback.

M3: RSSI monitoring and RF activity detection.

M4: Reliable raw radio capture.

M5: PC logging application.

M6: Validated io-homecontrol decoding.

M7: Comparative diagnostic measurements.

M8: Independent controller implementation and authorized enrollment.

M9: Complete Venetian blind control.

For each milestone, include:

- Dependencies
- Implementation tasks
- Expected deliverables
- Acceptance tests
- Known technical risks
- Estimated effort
- Open questions

## Initial execution instructions

Perform the research first.

Then:

1. Create the Git repository.
2. Write the research and architecture documentation.
3. Select and justify the embedded framework.
4. Create the initial ESP32-C3 firmware.
5. Implement the initial CC1101 driver integration.
6. Create the Python host CLI.
7. Implement automated tests where hardware is not required.
8. Compile the firmware.
9. Run the host-side tests.
10. Document the wiring, flashing and initial testing procedure.

Do not stop at producing a proposal. Deliver an actual initial firmware project and host application that can be built and tested.

However, do not claim that RF reception, hardware functionality or motor compatibility has been verified without physical measurements.

At the end of the initial work, provide:

- A summary of the research findings.
- The selected architecture and rationale.
- The most useful upstream projects.
- The current implementation status.
- Build and test results.
- Required hardware connections.
- Exact next steps for me to perform.
- Remaining technical uncertainties.
