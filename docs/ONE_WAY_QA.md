# One-way io-homecontrol Q&A

This explains the working ESP32-C3 + CC1101 controller and the evidence behind it. The installation baseline is blind 5 accepting UP and STOP from both the original Situo and the C3, with C3 control verified again after a reboot. Blind numbers are installation labels. Situo groups select sender identities. An RF channel is a frequency. [Current baseline](STATUS.md#verified-baseline) · [Successful trial](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller)

## Q1. Where did the packet structure come from?

We started with published protocol work. Velocet describes the radio and link-layer framing. rtl_433 shows how to decode a real signal, extract the bytes and check the CRC. The Flipper parser and Home IO Control frame code provided other implementations to compare. For transmission, the main reference was the pinned Home IO Control one-way command builder. Somfy's manuals supplied the product information and the physical programming procedure. [Velocet radio framing](https://github.com/Velocet/iown-homecontrol/blob/b7a526d07506f5192548aadfecf68d0f6e5497fa/docs/radio.md) · [Velocet link layer](https://github.com/Velocet/iown-homecontrol/blob/main/docs/linklayer.md) · [rtl_433 decoder](https://github.com/merbanan/rtl_433/blob/6ef3587874323da3ff3c487f137f43cd6d4a7a61/src/devices/somfy_iohc.c) · [Flipper parser](https://github.com/samr037/iohc-flipper/blob/1da1d1689e09af011ab5f4707d340510f5dd5516/iohc_flipper/src/iohc/frame_parse.c) · [Home IO Control command builder](https://github.com/laberning/home_io_control/blob/ca3a646e7640f7bb36a4616d2369591559911e54/components/home_io_control/proto_commands.cpp) · [Somfy Situo instructions](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1)

We checked this interpretation against public fixtures and our own recordings. In the common one-way layout, two control bytes are followed by a three-byte destination, three-byte source, one command byte, command parameters, two sequence bytes, a six-byte authentication tag for ordinary commands, and a two-byte CRC. The sync and preamble sit ahead of the frame. The CRC checks whether the received bytes fit the wire format. Motor acceptance was a separate physical observation. [Frame offsets and CRC](PROTOCOL.md#frames-after-uart-removal) · [Project decoder](../host/iohc_toolkit/decoder.py)

## Q2. Where did the UP, DOWN and STOP values come from?

All three C3 actions use command byte `00`, called Execute. The next six bytes in the C3 frame are the parameters. The movement value is the third parameter byte.

| Action | C3 parameter bytes | Evidence |
| --- | --- | --- |
| UP | `01 43 00 00 00 00` | Upstream full-open position encoding and an exact match to the Situo UP payload observed in HW-077. The C3 moved blind 5 up in HW-086. |
| DOWN | `01 43 C8 00 00 00` | Upstream full-close position encoding and an exact match to the Situo DOWN payload observed in HW-077. C3 DOWN remains untested on the motor. |
| STOP | `01 43 D2 00 00 00` | Upstream named STOP value `D2` and a published one-way STOP example used in our offline tests. The C3 stopped blind 5 in HW-086. The Situo MY/STOP button also produced different frame forms, as shown in Q7. |

[Home IO Control movement constants](https://github.com/laberning/home_io_control/blob/ca3a646e7640f7bb36a4616d2369591559911e54/components/home_io_control/proto_constants.h) · [Published STOP vector](https://github.com/laberning/home_io_control/blob/ca3a646e7640f7bb36a4616d2369591559911e54/tests/corpus/captures/oneway/reference_1w_oneway_execute_iv_vector.yaml) · [Local command builder](../firmware/components/iohc_controller/exchange.c) · [Handset movement comparison](EXPERIMENTS.md#hw-077--ordinary-group-5-commands-verified-with-blind-4-moving)

## Q3. How did we choose the C3 ID?

The first one-way PROG command created a new identity. The firmware used the C3's random-number generator for three address bytes and constrained the first byte to `40`–`7F` to keep it outside our known Situo group range. This instance generated `51 03 9D`. The ID is public and appears as the source in each C3 frame. The original Situo group 5 sends as `C4 39 C2`. Blind 5 itself answered earlier two-way discovery as `A3 8F 05`. [Identity generation](../firmware/components/iohc_controller/store_esp.c) · [Installation identities](STATUS.md#verified-baseline)

## Q4. How did we choose the key?

The same initial PROG operation generated **16 random bytes**, using ESP-IDF's random source with the bootloader entropy source enabled for that operation. The C3 saved its own key and provisioned the credential in the wrapped form carried by the one-way `30` enrollment frame. Ordinary commands carry a six-byte AES-derived authentication tag computed from the key, command parameters and sequence. The motor can use its enrolled credential to verify the tag. The original Situo and the Wi-Fi relay have separate credentials. The C3 key value and the enrollment payload are omitted here. [Local storage and random generation](../firmware/components/iohc_controller/store_esp.c) · [Local one-way frame builder](../firmware/components/iohc_controller/exchange.c) · [Upstream one-way enrollment and authentication](https://laberning.github.io/home_io_control/cfg_oneway.html)

## Q5. What survives a power failure, flash or replacement?

The **C3 ID, key and last reserved counter** are in one versioned binary record in the ESP32's nonvolatile flash storage. The NVS namespace is `iohc_ctrl`, the CH5 entry is `oneway`, and the record contains a version byte, three address bytes, 16 key bytes and a two-byte counter in big-endian order. The motor holds its own association separately. The C3 commits the next sequence before it transmits. The radio sends four copies with that one value. A failed or interrupted transmission can leave a gap in the sequence. [Storage code](../firmware/components/iohc_controller/store_esp.c) · [Espressif NVS documentation](https://github.com/espressif/esp-idf/blob/v5.5.6/docs/en/api-reference/storage/nvs_flash.rst)

The firmware writes the NVS record once per ordinary one-way action that reaches counter reservation. All four RF copies reuse the reserved counter. PROG reserves two consecutive values in one write for its two frame types. Read-only status queries and passive recording do not reserve counters. If storage fails, the action stops before RF transmission. If power or transmission fails after reservation, the next action can skip the reserved value. The firmware refuses to wrap the 16-bit counter. NVS distributes flash wear, and the bench has verified a normal reboot. [Counter reservation](../firmware/components/iohc_controller/store_esp.c#L134) · [ESP-IDF storage characteristics](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32c3/api-guides/file-system-considerations.html)

| Event | Expected behavior and local evidence |
| --- | --- |
| C3 loses power or reboots | A committed NVS record survives. We verified a normal C3 reboot and saw the same ID with UP/STOP counters 9/10 before reboot and 11/12 afterward. Sudden power loss during a write was outside the test. |
| Application-only flash with the same partition layout | The app partition is rewritten and the NVS record is preserved. We used this during HW-086, and the next transmitted counter continued from the old build. |
| Full flash erase, NVS erase or a replacement C3 | The local identity record is absent. A newly generated identity will need enrollment. The motor's existing association is stored on the motor. |
| Restore an old NVS snapshot | The C3 may resume behind the motor's last accepted sequence. The receiver can then ignore commands as stale. Preserve the current record on upgrades. |
| Motor loses power | Motor-side persistence is distinct from C3 persistence. We have no post-enrollment motor power-cycle result for this setup. |

This bench profile leaves NVS unencrypted. The USB bench build exposes the key and counter for a private backup. Identity import is unimplemented. An application image by itself contains no backup of the live record. [Application-only flash procedure](BUILD.md#single-motor-pairing) · [Verified reboot](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller)

## Q6a. How did we choose the preamble bits and length?

The **pattern** came from published PHY descriptions and decoders. The transmitter sends alternating zero and one bits, which the C3 represents as repeated `0x55` bytes before UART-like framing begins. Each bit selects one of the two FSK tones. The preamble carries no command, and its transitions give the receiver time to recover timing before the distinctive sync pattern. Our 512-bit preamble is 64 repetitions of `0x55` and takes about 13.3 ms at the programmed rate of 38,383 symbols/s. The firmware then sends the UART-wrapped sync bytes `FF 33` and the UART-wrapped frame. [Published PHY](https://github.com/Velocet/iown-homecontrol/blob/b7a526d07506f5192548aadfecf68d0f6e5497fa/docs/radio.md) · [C3 symbol packing](../firmware/components/iohc_controller/frame.c)

The **length** was a local engineering choice. In HW-085 the DevKit reconstructed about 506 consecutive alternating bits ahead of the Situo's add frame, but only 30–54 ahead of the C3's add frames with the 64-bit configuration. We set the C3 to 512 bits to approximate the handset's observed length. HW-086 saw 469–503 ahead of the C3 programming frames. The capture can miss the start of a burst, so those values are observed lengths. The longer preamble and the successful fresh enrollment happened in the same trial, leaving the exact cause of the earlier failure open. [Comparison of both trials](EXPERIMENTS.md#what-changed-between-the-two-one-way-attempts)

Both boards can capture the demodulated bits in receive mode. The reported counts above came from the DevKit recording. The C3 was transmitting during its own bursts, and the DevKit was the independent receiver.

## Q6b. What if we address blind 5 directly instead of broadcasting?

The working one-way frame sends to `00 00 3F`. Blind 5 selects commands by the **enrolled sender**, `51 03 9D`, so a separate enrolled C3 sender identity is how we plan to select each blind. In the published one-way implementation, destinations are all-device or device-class broadcasts. Substituting blind 5's two-way address `A3 8F 05` would leave a one-way frame with a destination outside that documented form. We would expect the motor to ignore it. We have never sent that variant to this J406. [Upstream one-way addressing](https://laberning.github.io/home_io_control/cfg_oneway.html) · [Local broadcast frame builder](../firmware/components/iohc_controller/frame.c)

A true addressed two-way command uses a separate frame and authentication exchange. Earlier bench work discovered `A38F05` and reached directed key initiation. A two-way challenge and successful two-way enrollment remain unconfirmed. [Two-way bench result](EXPERIMENTS.md#hw-070--directed-discovery-confirmation-verified-on-air)

## Q7. What do the same commands from the Situo look like?

These are actual CRC-valid **decoded** bytes from the DevKit. The Situo used group 5, which then controlled blind 4 in HW-077. Preamble, sync and the start/stop bits around each byte are outside the hex below. The STOP-associated row is the first of two captured frames correlated with the operator's MY/STOP presses and observed stops.

```text
                  header  destination  source    cmd  parameters              sequence  authentication tag  CRC
Situo DOWN        F6 00   00 00 3F     C4 39 C2  00   01 43 C8 00 00 00        A6 7B     3C BE 17 44 04 BC    2A 7B
Situo UP          F6 00   00 00 3F     C4 39 C2  00   01 43 00 00 00 00        A6 81     6C 4F 43 C0 E6 31    50 6F
Situo MY/STOP     F8 00   00 00 3F     C4 39 C2  20   02 FF 01 43 02 05 FF 00  A6 80     C7 6F D1 63 EC 41    BF 7E
C3 STOP           F6 00   00 00 3F     51 03 9D  00   01 43 D2 00 00 00        00 0C     09 04 C1 5D B2 59    DD 70
```

For UP and DOWN the Situo's Execute parameters match what the C3 builds. The addresses, sequences, tags and CRCs belong to each sender and action. The button capture also contained `20` frames around UP. In HW-085 we decoded a different Situo Execute frame with parameters `01 43 D2 00 20 D2 00 00`, and HW-027 recorded a different `D2` Execute form during a wheel action. So the Situo can send companion frames and longer variants. The observed MY/STOP correlation and the short Execute STOP that the C3 used successfully are separate pieces of evidence. [Button-labeled comparison](EXPERIMENTS.md#hw-077--ordinary-group-5-commands-verified-with-blind-4-moving) · [Wheel reference](EXPERIMENTS.md#hw-027--repaired-situo-front-control-reference) · [C3 STOP trial](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller)

## Q8. Did we directly observe and decode the bit stream?

**Yes, at the demodulated output.** Each CC1101 receives the RF signal and converts it to high and low levels. The ESP32's RMT peripheral records how long each level lasts. The JSONL capture keeps those original pulse durations. Python reconstructs the bit stream using the recorded rate, finds sync, removes the start and stop bits, and checks the frame CRC. The decoder records the source capture blocks and sync offset for each frame. This gives us direct evidence of the demodulated waveform and decoded bytes. The recording contains digital pulse timings, while a calibrated spectrum or IQ recording would be required to measure the analog RF waveform independently. [Capture architecture](ARCHITECTURE.md#capture-and-wire-format) · [Pulse decoder](../host/iohc_toolkit/decoder.py)

For example, the reconstructed bit stream around one captured C3 STOP looked like this. The 24-bit marker includes the final four alternating preamble bits and the two UART-wrapped sync bytes. The first two decoded frame bytes after it are `F6 00`.

```text
Earlier preamble  010101010101
Sync marker       010101111111110110011001
First UART cell   0011011111  → F6
Second UART cell  0000000001  → 00
```

We previously captured the Situo on both boards and obtained matching frame bytes. For the C3 transmit test the DevKit captured the actual RF bursts independently. The offline replay recovered 37 CRC-valid frames from HW-086, including the C3 sequence progression through 12. [Two-receiver handset comparison](EXPERIMENTS.md#hw-077--ordinary-group-5-commands-verified-with-blind-4-moving) · [Offline replay verification](STATUS.md#verification)

## Q9. Which details came from local measurements and which came from references?

| Topic | What we observed locally | Where the interpretation or design came from |
| --- | --- | --- |
| RF frequency and settings | Working frames decoded with the C3 tuned to 868950104 Hz and the DevKit to 868994934 Hz. Earlier blind 5 discovery replies decoded on nominal 868.95 and 869.85 MHz. The displayed frequencies are programmed receiver settings. | Somfy supplies the bands. Velocet, Flipper, rtl_433 and TI provide the nominal channel centers, modulation, rate, register equations and practical receiver settings. The bench uses 2-FSK, 38383 symbols/s, 19043 Hz programmed deviation and 270833 Hz RX bandwidth. The Situo's exact RF center, occupied bandwidth, deviation and radiated power remain unmeasured. |
| Preamble, sync, physical encoding and repeats | Saved digital pulses show alternating transitions, sync, recognizable UART cells, repeated copies and the local lead-in lengths in Q6a. | Published PHY notes and decoder code gave us the candidate rules. We chose the C3's 512-bit lead-in and nominal 30 ms copy spacing based on local comparisons. |
| Frame fields and CRC | We decoded source and destination bytes, flags, command, parameters, counters and tags. Valid CRCs and matching bytes on independent receivers supported the frame interpretation. | Upstream parsers gave the semantics, field boundaries and CRC rules. A CRC by itself supplies no proof of authentication or movement. |
| Buttons, motion and programming | Labeled Situo presses and physical movement tied UP and DOWN to their local payloads, and MY/STOP to observed stop traffic. Blind 5 jogged for the successful C3 enrollment, moved and stopped on C3 commands, and responded again after a C3 reboot. | Somfy explains how to open the programming window. Home IO Control supplied the one-way command and enrollment layouts and authentication construction. |
| Keys, counters and internal state | The C3 generated and saved its own state. The DevKit observed sequence progression, and movement established that blind 5 accepted the C3. | The receiver's association and sequence checks are a protocol model supported by upstream tests and our observed behavior. We did not inspect the motor's stored key, exact counter acceptance window, or full controller list. |

[Protocol evidence and pinned implementation sources](PROTOCOL.md) · [Experiment history](EXPERIMENTS.md) · [Research bibliography](RESOURCES.md)

## Q10. Is the C3 paired to blind 5 or registered as a controller?

Both descriptions are reasonable. **The C3 is enrolled as an additional one-way controller on blind 5** is the most precise wording. The motor learned the C3's own identity and credential and subsequently accepted authenticated UP and STOP commands. The Situo remains enrolled under its own identity. The two-way pairing procedure is a separate exchange and remains unresolved on this bench. [Successful one-way enrollment](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller) · [Two-way bench history](HANDOFF.md#two-way-bench-history)

## Q11. Can the C3 open a programming window if the Situo breaks?

**That capability is unimplemented and unverified in our current firmware.** The Situo add-controller procedure has two steps. The already enrolled handset holds PROG to open the motor's programming window, and the controller being added sends its own enrollment gesture inside that window. Our C3 `bench oneway prog` implements the second step. It sends its own `39` and `30` bursts and has no separate command for the first step. In a fresh window on blind 1, repeating the C3 gesture with its enrolled identity removed the association. A further fresh window allowed re-enrollment. [Somfy Situo add/remove guide](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1) · [Bench implementation](../firmware/main/main.c) · [Home IO Control enrollment behavior](https://laberning.github.io/home_io_control/cfg_oneway.html)

The C3 can still send the ordinary commands we verified if the Situo breaks, provided the motor retains its C3 association. Teaching a replacement handset would require a verified way to reopen programming. There is evidence to investigate. Our earlier Situo PROG holds produced longer sequences with short `20` frames and, in one recording, partial `2E` frames. Upstream also reports a different Situo model opening a one-way learning window. These observations leave the required opener sequence and its timing on our motor unresolved. We previously recovered blind 5 with an isolated double power cut followed by programming a compatible working handset, a separate recovery path. [Local PROG captures](EXPERIMENTS.md#hw-031--close-range-situo-prog-repeat) · [Upstream handset report](https://laberning.github.io/home_io_control/supported_devices.html) · [Blind 5 recovery](EXPERIMENTS.md#hw-084--blind-5-recovered-on-situo-group-4-and-transferred-to-group-5)

## Q12. Is it basically a regular remote with the same standing as the Situo?

For **ordinary one-way control**, yes. Blind 5 accepted commands under both independently enrolled identities. The C3's key belongs to its own identity, and the motor's observed behavior does not suggest that the C3 needs permission from the Situo each time it sends. We verified this for UP and STOP. It remains unknown whether the motor gives both identities identical rights for opening programming, changing settings, or other management commands. The C3 currently has a narrower set of implemented and verified controls than the Situo. [Observed coexistence](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller) · [One-way controller identity model](https://laberning.github.io/home_io_control/cfg_oneway.html)

## Q13. Could we move the ID, key and counter to a fresh C3?

**In principle, yes, as a migration of one logical remote.** A replacement that runs compatible firmware with the same ID and key and continues the sequence should be recognized as the same controller. Blind 5 would see both boards as the same sender. There would be one rolling counter to keep advancing. The bench firmware has no identity import command, and we have not verified a hardware migration. This refers to our generated C3 credential and does not require the Situo's identity or key. [Local identity storage](../firmware/components/iohc_controller/store_esp.c) · [Upstream sequence behavior](https://laberning.github.io/home_io_control/cfg_oneway.html)

For a handover, stop the old board from transmitting and carry over its **latest reserved** counter along with the ID and key. Our firmware stores the last reserved value and increments it before the next action. For example, if the stored value is 12, the next action uses 13. After the new board starts sending, the first board's copy of that state is stale. Going back requires carrying the newer state back too. Two boards transmitting independently under that identity can collide or be rejected as stale. If both boards should work independently, each needs its own enrolled identity. [Counter reservation code](../firmware/components/iohc_controller/store_esp.c) · [Verified sequence progression after reboot](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller)

## Q14. Do we know the Situo frames for all five front controls?

We recorded **all five actions**, including both wheel directions. We have useful frame examples for each. HW-091 mapped both wheel directions to observed slat motion on blind 5, and HW-092 recorded the distinct travel commands and their initial slat changes. The per-group operating mode and angular size of a step were not measured.

| Action | Local evidence |
| --- | --- |
| UP | HW-077 correlated movement with Execute `00`, parameters `01 43 00 00 00 00`. The capture also contained companion `20` frames. |
| DOWN | HW-077 correlated movement with Execute `00`, parameters `01 43 C8 00 00 00`. |
| MY/STOP | The two observed stops in HW-077 correlated with `20` payload `02 FF 01 43 02 05 FF 00`. HW-003 also logged Execute forms containing `D2` during MY/STOP windows. |
| Wheel toward UP | HW-027 logged `20` payload `02 FF 01 43 0E 0C 00 00`. HW-004 also logged Execute `00` with `01 43 D2 00 20 CC 48 00` in a different group or mode comparison. |
| Wheel toward DOWN | HW-027 logged Execute `00` with `01 43 D2 00 20 CD 2E 00` and `20` with `02 FF 01 43 0D 0C 00 00`. No physical slat movement was reported in that capture. |

[MY/STOP and wheel comparison](EXPERIMENTS.md#hw-003--group-1-mystop-and-wheel-comparison) · [Mode-change retest](EXPERIMENTS.md#hw-004--same-remote-group-1-retest-after-a-mode-change) · [Both directions on the repaired handset](EXPERIMENTS.md#hw-027--repaired-situo-front-control-reference) · [Working UP, DOWN and STOP comparison](EXPERIMENTS.md#hw-077--ordinary-group-5-commands-verified-with-blind-4-moving)

There is a public **Situo 5 Variation io capture on exterior Venetian blinds**. It interprets the longer Execute form as two instructions in one frame. `D2 00` holds the current travel position, and the third functional parameter gives a relative slat step. One detent toward open was labeled `CC A2`, and one toward closed `CD 2E`. That is a seven-percentage-point step on the decoded orientation scale, with no measured relationship to mechanical degrees on our motor. The public `CD 2E` matches our local wheel-toward-DOWN Execute example. The local experiments labeled wheel inputs **toward UP** and **toward DOWN**, and did not record an explicit clockwise viewpoint or calibrated slat angle. Somfy also documents group operating modes and wheel configuration, which can affect how the wheel behaves. HW-091 verified the direction and payload mapping on our installation. [Local wheel test](EXPERIMENTS.md#hw-091--situo-wheel-direction-and-blind-5-slat-motion) · [Public Venetian-blind wheel capture](https://github.com/laberning/home_io_control/blob/ca3a646e7640f7bb36a4616d2369591559911e54/tests/corpus/captures/oneway/somfy_situo_5_variation_oneway_venetian_blind_wheel_sx1262.yaml) · [Upstream interpretation and limits](https://github.com/laberning/home_io_control/blob/ca3a646e7640f7bb36a4616d2369591559911e54/docs/configuration/remotes.md#tilt-steps) · [Somfy Situo operating modes](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1)

The early local comparisons above are documented in the experiment log. Their original wheel captures were unavailable in this Linux checkout during this review, so this update relied on the logged bytes and cross-checked the matching form against the public capture.

## Q15. What counter did we last see from the Situo on channel 5?

The last decoded channel 5 frame in the HW-086 recording came from `C4 39 C2` and carried `A7 AF`, decimal **42,927**. It was a CRC-valid `20` frame observed at about 10:01:53.268 UTC on 2026-12-13. This is the last value we heard in that capture. Later handset use may have advanced the counter, and we did not read the remote's stored state or the motor's last accepted value. The C3 has a separate identity and counter. The C3 used sequence 12 for the final STOP in that run. [HW-086 capture](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller)

In the later HW-090 test, both receivers fully decoded counter **43,081**, and both recovered **43,084** through the low CRC byte at the end of the short recall. The latter is the last observed value in that recording. [HW-090 capture](EXPERIMENTS.md#hw-090--situo-favorite-save-and-recall-on-blind-5)

In HW-091, both receivers recovered counter **43,092** through the low CRC byte on the companion following the last closing wheel command. The DevKit fully validated the preceding Execute counter **43,091**. [HW-091 capture](EXPERIMENTS.md#hw-091--situo-wheel-direction-and-blind-5-slat-motion)

In HW-092, both boards fully validated the companion at **43,103** and recovered **43,104** through the low CRC byte. This is the latest observed counter in these recordings. [HW-092 capture](EXPERIMENTS.md#hw-092--situo-up-and-down-change-tilt-before-travel)

## Q16. Does a short Situo MY tap send different bytes for STOP and favorite recall?

On blind 5, the two taps both used Execute `00` with `01 43 D2 00 20 D2 00 00`. The counters and authentication bytes advanced. The tap during motion stopped the blind. The tap from rest started motion. Both had the same decoded `20` companion payload `02 FF 01 43 02 0C 00 00`, and the stationary tap also yielded another companion. The reported reversal after the stationary tap does not establish the old favorite position. [HW-089 capture](EXPERIMENTS.md#hw-089--situo-mystop-while-moving-and-stationary)

## Q17. How does the Situo save a new favorite position?

From the desired stationary position, the long MY hold made blind 5 jog. After moving away, a short MY tap successfully recalled the new position. The hold started with the same Execute `00` as a short MY tap. It added `20` payloads `02 FF 01 43 02 05 xx 00` every quarter second, with `xx` advancing from `02` to `16` hex in this recording. It finished with the same `FF` companion form as the short tap. Those advancing values occur while the button is held. The frame sequence contains no identified absolute height or slat-angle field. The motor stores the favorite through the handset procedure, and this experiment does not identify the precise trigger for the write. [HW-090 capture](EXPERIMENTS.md#hw-090--situo-favorite-save-and-recall-on-blind-5) · [Somfy J4 io Protect guide](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=42)

## Q18. How does Python talk to the C3 and DevKit?

The laptop opens a separate USB serial connection to each board with `pyserial` and the toolkit's `SerialLink`. On this laptop the C3 is on `/dev/ttyACM0`, opened at 115200 over native USB Serial/JTAG. The DevKit is on `/dev/ttyUSB0`, through a CP210x bridge with the application UART at 921600. If the DevKit is settling after boot, the bench capture opens at 115200, waits about three seconds, switches the same connection to 921600 and clears the input buffer before sending the first request. The laptop coordinates both links. The boards share the air as separate radios. [Serial transport](../host/iohc_toolkit/transport.py) · [Wire format](ARCHITECTURE.md#capture-and-wire-format)

Python sends a newline-terminated ASCII command such as `radio status`. `SerialLink.request()` adds an eight-digit request ID and waits for the JSON response that echoes it. Examples include `info`, `radio rssi`, and `capture statistics`. The ID lets Python match the reply while capture records also arrive on the serial stream. Each port supports one outstanding request at a time.

For movement, Python sends a high-level C3 bench command such as `bench oneway up 0xNN`, where `0xNN` represents the bench radio power configuration byte. The C3 reads its stored identity and key, reserves the rolling counter in NVS, builds the authenticated frame and drives the CC1101. Its response reports the result, source and number of copies sent. `sent` confirms transmitter completion. The DevKit can independently verify RF reception, and the operator's observation confirms motion. The desktop panel on `feature/c3-desktop-controls` uses the same serial link, with serialized background operations and a port opened only for each operation. [One-way bench interface](BUILD.md#one-way-controller-bench) · [Firmware send result](../firmware/main/main.c#L606)

For passive captures, Python calls `capture start` on each board and records their streamed JSON lines concurrently. The ESP32s use their RMT peripherals to measure the pulse durations from their CC1101s. Each capture block includes timing, pulse data and the receiver's own sequence and burst counters. Python saves a separate raw JSONL per board, checks capture statistics, and sends `capture stop` to finish each recording. The offline decoder converts those pulses to candidate bits and bytes and checks the frame CRC. The motor's behavior is recorded separately from these logs. [Capture loop](../host/iohc_toolkit/cli.py#L43) · [Offline decoder](../host/iohc_toolkit/decoder.py#L180)

## Q19. Can the C3 accept commands from USB and a future HTTP interface?

The RF building blocks are already separate from USB. `iohc_oneway_frame()` takes a typed action and builds the authenticated frame, `iohc_reserve_oneway()` persists the next rolling counter, and `iohc_cc1101_send_oneway()` sends the frame. The RMT receiver also exposes `rf_capture_start()` and `rf_capture_stop()`. These functions can be reused by an application that accepts requests over Wi-Fi. [Frame builder](../firmware/components/iohc_controller/exchange.c#L130) · [Counter storage](../firmware/components/iohc_controller/store_esp.c#L134) · [RF send](../firmware/components/iohc_controller/radio.c#L154) · [Capture API](../firmware/components/rf_capture/include/rf_capture.h#L34)

The complete operations still live in the serial command handlers in `main.c`. For example, `bench_oneway()` parses USB text, checks shared radio and capture state, reserves the counter, sends the RF copies, restores RX and writes a serial JSON reply. `capture start` and `capture stop` have their own serial orchestration, including draining pending records before acknowledging capture stop. Blind STOP is an RF movement command, and capture stop ends local recording. The desktop branch adds status and tilt through this same command path. [One-way handler](../firmware/main/main.c#L531) · [Command dispatcher and capture](../firmware/main/main.c#L768) · [Main loop](../firmware/main/main.c#L924)

Before adding HTTP, extract a typed operation that returns a structured result and keeps the existing radio and counter behavior. Keep the existing serial grammar in its adapter. Let USB and HTTP submit operations to the same task so commands cannot compete for the CC1101, RMT or stored sequence. HTTP can map the shared result to its own response. The normal movement commands can share this path, while PROG should remain an explicit enrollment operation. Wi-Fi setup, API access and any network capture streaming are separate work. The bench firmware can select separate identities for channels 1–5.

## Q20. What does each Situo wheel direction send on blind 5?

Hold the Situo upright and face it toward you. Rolling the exposed wheel surface toward the top sent Execute `00` with `01 43 D2 00 20 CC A2 00` and moved the slats toward open. Rolling it toward the bottom sent `01 43 D2 00 20 CD 2E 00` and tilted them the opposite way. The turn toward the bottom produced three separate commands with the same step value and advancing counters. The operator reported no change in blind height. These are the same Execute payloads as the C3's tilt-open and tilt-close actions on the desktop-controls branch. [HW-091 capture](EXPERIMENTS.md#hw-091--situo-wheel-direction-and-blind-5-slat-motion)

## Q21. Why do the slats tilt when I press UP or DOWN?

On blind 5, a brief UP straightened the slats to horizontal before the blind rose. DOWN tilted the slats toward vertical before the blind descended. The receivers recorded ordinary Execute `00` payloads `01 43 00 00 00 00` for UP and `01 43 C8 00 00 00` for DOWN. No separate tilt Execute decoded in either burst. The observation shows that blind 5 changes the slat angle as part of ordinary travel. The wheel sends a distinct payload and changed the slat angle without observed height change. [HW-092 travel test](EXPERIMENTS.md#hw-092--situo-up-and-down-change-tilt-before-travel) · [HW-091 wheel test](EXPERIMENTS.md#hw-091--situo-wheel-direction-and-blind-5-slat-motion)

## Q22. What happens to a motor enrollment if we erase the C3?

A full erase that includes NVS loses the C3's ID, key and counter. The motor holds a separate association, so treat the old identity as still occupying a control-point slot. We have no measured slot count, automatic expiry or eviction behavior on the J406. An application-only flash with the same partition layout preserves the record. [Persistence details](#q5-what-survives-a-power-failure-flash-or-replacement) · [J406 specifications](https://device.report/m/4d41c8c9b6a8a4d67d110869c2b4c610e5207e25cad78eabd552669ae9b2a316.pdf#page=19)

Somfy specifies the same brief PROG press on the Situo channel being added or removed after an enrolled controller opens programming. We used that procedure to remove temporary Situo channels. At the RF level, the C3's one `bench oneway prog` action sends `0x39` followed by `0x30` from the same identity. Home IO Control captured this sequence from a Somfy Smoove and observed on an Izymo receiver that an unknown identity was added, while an enrolled identity was removed and the programming window closed. This supports a motor-side toggle for the handset gesture. On blind 1, HW-095 verified that the same C3 PROG gesture removed the enrolled identity in a fresh window and restored it in a second window. The captured gesture includes both frame types, so the exact motor-side trigger remains unresolved. [Local removal and recovery](EXPERIMENTS.md#hw-095--ch1-unpair-and-re-enroll-with-the-same-c3-identity) An old controller's ID, key and current counter provide a basis for restoring that identity. The Situo cannot select the absent C3 identity through its normal channel controls. [Situo guide §4.1](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1) · [Temporary channel removal](EXPERIMENTS.md#hw-081--blind-3-moved-from-situo-group-5-to-group-3) · [C3 bench handler](../firmware/main/main.c#L531) · [Smoove capture and Izymo behavior](https://laberning.github.io/home_io_control/cfg_oneway.html)

Somfy documents a separate lost-controller procedure for some io equipment that clears control points and preserves sensors and the favorite position. Compatibility with our J406 and Situo combination is unresolved. The documented J4 io Protect factory reset clears all enrolled controllers and sensors as well as end-limit settings, and resets direction and the favorite. Depending on the drive's configuration, it can also store the current position as the new lower limit. Our past double-cut recovery confirmed operation through new channel associations. It did not enumerate existing controllers or prove which associations were cleared. [Smoove Origin io guide §8.3](https://service.somfy.com/downloads/master_v4_b2c/5067070c001leaflet_smoove_origin_io-enesptel.pdf#page=2) · [J4 io Protect guide §7.1](https://service.somfy.com/downloads/fr_v5/j4io_protect-fr.pdf#page=41) · [Blind 5 recovery](EXPERIMENTS.md#hw-084--blind-5-recovered-on-situo-group-4-and-transferred-to-group-5)
