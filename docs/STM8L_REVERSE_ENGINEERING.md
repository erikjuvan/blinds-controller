# Situo STM8L151 reverse engineering handoff

## Objective and current state

Investigate the owner's malfunctioning upstairs Somfy Situo 5 Variation A/M io Pure II. Determine whether the original firmware or configuration explains unreliable input, group selection and loss of control. Preserve the only known upstairs remote. As of 2026-12-11 no programmer has been connected, no memory has been read and protection status is unknown. This is separate from ESP32-C3 two-way discovery. Keep the two working downstairs remotes intact.

Start with [the installation history](../PROJECT_SPEC.md), [HW-001 through HW-006](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive) and [the passive procedure](DIAGNOSTICS.md). The enclosure reads `5137342B MD3820`, PCB `401RXT-140-03E`, sticker `L9411E FWA006 REV.E 091420`. The user identified an STM8L151. Confirm the full suffix and package before choosing a datasheet, memory ranges or pins.

The local remote produced valid one-way frames. After a mode change its DOWN payload matched the working remotes, but the blinds remained still. Two small components appeared damaged and touching the area reportedly triggered LEDs. The group LED order caused earlier mode confusion. Record the printed number and a photo with each observation. Neither a lost association nor corrupted memory has been established.

## First session

1. Obtain focused photos of both PCB faces, chip markings, pin 1, test pads, radio and damaged area with the battery removed. Check for broken traces and shorts before power. Keep a diagram of confirmed connections and unresolved candidates.
2. Verify pad continuity unpowered against the exact STM8 datasheet. The owner's STLINK-V3SET uses SWIM via the MB1440 adapter. [ST UM2448 §8.2.4, Table 9](https://www.st.com/resource/en/user_manual/um2448-stlinkv3set-debuggerprogrammer-for-stm8-and-stm32-stmicroelectronics.pdf#page=26) gives the **probe** CN4 pinout below. These numbers do not identify pads on the remote.

| CN4 | Signal | Check |
|---|---|---|
| 1 | T_VCC | Sense the target supply. Avoid backfeeding or dual supplies. |
| 2 | SWIM_DATA | Confirm continuity to the MCU SWIM pin. |
| 3 | GND | Confirm common ground. |
| 4 | T_NRST | Confirm the target reset net. |

3. Before any live connection agree on a read-only session with the owner. A debugger can reset or halt the target. Avoid accidental button presses and isolate the remote from the installation during powered work. Use ST Visual Programmer with the confirmed part and SWIM. Disable automatic writes. Record the tool version, supply voltage and connection messages.
4. **Stop if protected or if prompted to unlock, unprotect, erase, program or change option bytes.** [ST PM0054 §4.1](https://www.st.com/resource/en/programming_manual/cd00226555-how-to-program-stm8l-and-stm8al-flash-program-memory-and-data-eeprom-stmicroelectronics.pdf#page=14) documents destructive removal of readout protection affecting Flash, data EEPROM and options. A communication failure alone does not prove protection. Check the wiring and device selection first.
5. If readable, save two independent reads of program Flash and separate snapshots of accessible data EEPROM and option bytes. Record address ranges, lengths, file formats and SHA-256 hashes. Compare the bytes before disassembly. Investigate differing reads rather than overwriting evidence. Keep originals, credentials and identifying data private and out of Git, for example under ignored `captures/local/stm8l/`.

## Offline analysis and deliverables

Use the exact device memory map and an STM8 disassembler. Start at the reset and interrupt vectors, then trace button scanning, supply checks, group state, EEPROM handling and radio initialization. Compare predicted frame lengths and timing with the existing recordings. Separate observed values from hypotheses and cite addresses and firmware hashes. A one-way transmitter cannot establish the motor's two-way discovery policy.

Return a photo-based pad map, a readout feasibility verdict and a sanitized findings report. If protected, prioritize board repair and passive observations. Do not write to the original, copy another remote's identity, enroll devices or operate blinds as part of this investigation. Update this document and [status](STATUS.md) as evidence changes.
