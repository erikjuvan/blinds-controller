# Situo STM8L151 reverse engineering handoff

## Objective and current state

Investigate the owner's malfunctioning upstairs Somfy Situo 5 Variation A/M io Pure II. Determine whether the original firmware or configuration explains unreliable input, group selection and loss of control. Preserve the only known upstairs remote. On 2026-12-11 STVP identified the silicon and reported readout protection. No memory was read. This is separate from ESP32-C3 two-way discovery. Keep the two working downstairs remotes intact.

Start with [the installation history](../PROJECT_SPEC.md), [HW-001 through HW-006](EXPERIMENTS.md#hw-001--board-bring-up-and-local-situo-receive) and [the passive procedure](DIAGNOSTICS.md). The enclosure reads `5137342B MD3820`, PCB `401RXT-140-03E`, sticker `L9411E FWA006 REV.E 091420`. The [U1 close-up](images/situo/20261211_142953.jpg) shows `STM8L151` over `C8U6`. This matches **STM8L151C8U6**, UFQFPN48, in [ST DS6948, figures 7 and 59 and section 5](https://www.st.com/resource/en/datasheet/stm8l151c8.pdf).

The local remote produced valid one-way frames. After a mode change its DOWN payload matched the working remotes, but the blinds remained still. Two small components appeared damaged and touching the area reportedly triggered LEDs. The group LED order caused earlier mode confusion. Record the printed number and a photo with each observation. Neither a lost association nor corrupted memory has been established.

## Photo evidence and pad map

The [six photos](images/README.md#situo-remote) make a standard SWIM read plausible. The owner reported that the wiring checks appeared correct. STVP subsequently confirmed readout protection. In the [battery-side view](images/situo/20261211_143041.jpg), hold the cell at the bottom. Use the **inner** column along the left edge of the white area, clear of TP41 and TP40. The table follows the board from top to bottom.

| Board label | MB1440 CN4 | Expected connection to verify |
|---|---|---|
| VCC | 1 · T_VCC | Target supply reference input on probe, U1 VDD1 pin 10 |
| NRST | 4 · T_NRST | U1 pin 2, PA1/NRST |
| SWIM1 | 2 · SWIM_DATA | U1 pin 1, PA0/SWIM |
| RX | Leave open | Unused for SWIM |
| TX | Leave open | Unused for SWIM |
| GND | 3 · GND | Battery negative and U1 VSS1 pin 9 |

## First read-only session

1. Remove the cell and disconnect USB. Inspect the [damaged R8 and C1 footprints](images/situo/20261211_143017.jpg) under magnification. Check for bridges, lifted pads and a sustained supply short. Verify the table with a meter and record resistance. With U1 text upright, pin 1 is at the lower-left dot and pin 2 follows to the right along the bottom edge. Use accessible traces or vias if the package is hard to probe. Never measure continuity on a powered board.
2. On the STLINK-V3SET set **MB1440 JP3, JP4 and JP6 ON** and **MB1441 JP2 ON**. JP4 and JP6 default to OFF. Use the adapter's SWIM CN4, identified by its pin 1 mark. See [ST UM2448 §§7.4.3 and 8.2.4, table 9](https://www.st.com/resource/en/user_manual/dm00526767-stlink-v3set-debugger-programmer-for-stm8-and-stm32-stmicroelectronics.pdf). Secure short leads or pogo pins while unpowered. Check for adjacent shorts. Use only the remote's cell for target power, never a probe supply or 5 V.
3. Agree on a read-only session before live work. Isolate the remote from the installation and avoid button presses. The probe may reset or halt U1. Refit the cell and measure VCC relative to GND (expect about +3 V). Stop for unstable or unexpected voltage. Connect USB. In ST Visual Programmer (STVP), start without a programming project, disable automatic programming and select ST-LINK, USB, SWIM and the STM8L151C8 device or matching STM8L151x8 group. Confirm the memory range below. Record the version, voltage, jumper positions and messages. Select **PROGRAM MEMORY → Read → Current tab** ([ST's STVP menu example](https://www.st.com/resource/en/user_manual/cd00283975.pdf#page=24)). Use the Situo device selection above.
4. **Stop if protected or if prompted to unlock, unprotect, erase, program or change option bytes.** [ST PM0054 §4.1](https://www.st.com/resource/en/programming_manual/cd00226555-how-to-program-stm8l-and-stm8al-flash-program-memory-and-data-eeprom-stmicroelectronics.pdf#page=14) documents destructive removal of readout protection affecting Flash, data EEPROM and options. A communication failure alone does not prove protection. Check the wiring and device selection first.
5. After a successful read save the buffer as Intel HEX. Repeat **Read → Current tab** and save a second file under a different name. Check full Flash coverage from `0x008000` through `0x017FFF` inclusive (65,536 bytes including vectors). A dump ending at `0xFFFF` misses half. Compare decoded address/data pairs if HEX formatting differs. Read and save DATA MEMORY (`0x1000–0x17FF`, 2,048 bytes) and OPTION BYTE separately if accessible. Do not edit any fields. Record address ranges, lengths, file formats and SHA-256 hashes. Compare the bytes before disassembly. Investigate differing reads rather than overwriting evidence. Keep originals, credentials and identifying data private and out of Git, for example under ignored `captures/local/stm8l/`.

## First SWIM connection result

On 2026-12-11 STVP initially failed to communicate while Windows detected the ST-Link Debug interface. The reset-held retry also failed. After the owner removed the MB1599B isolation board, STVP identified cut version and revision `1.1` and returned `Error : The device is protected` on a PROGRAM MEMORY read. The operation aborted. No dump was obtained. The cause of the earlier communication failure with the isolation board remains unverified.

The owner also reported a **7.365 MHz** signal on **TP40 and TP41**. Waveforms, amplitudes, timing relative to button activity and electrical connections remain unknown. Keep these pads as unidentified signals. For a follow-up, capture both at once and record voltage swing, relative phase and whether activity persists in idle.

## R8 and C1 repair investigation

The owner identified the damage as **R8 and C1** in later close-ups. The earlier reference to R25 described the area. Component values, net connections, and the relationship to the button failures remain unverified. No matching schematic or parts list was found in the initial board-number search.

With the battery removed and the debugger disconnected, inspect the four lands and use resistance measurements to map them to accessible ground, supply, vias, and switch contacts. An intact board of the same revision can provide a visual comparison and an in-circuit resistance estimate for R8. Parallel paths can affect resistance and capacitance readings. Leave the working remote intact. Identify both parts and confirm the pad connections before installing replacements. After repair, check ordinary button response with the remote isolated from the installation.

## If readout protection is confirmed

ST [RM0031](https://www.st.com/resource/en/reference_manual/CD00218714.pdf#page=47) describes the SWIM restriction. [TN0189](https://www.st.com/resource/en/technical_note/cd00261822-stm8-bootloader-frequently-asked-questions-stmicroelectronics.pdf#page=10) explains why the factory bootloader does not start normally under ROP. The RX and TX labels alone give no evidence of a firmware export function.

[Van den Herrewegen, chapter 5, section 5.5](https://embercrypt.com/assets/pubs/Automotive_Firmware_Extraction_Analysis.pdf) reports a laboratory voltage fault injection bypass on **STM8L152C6**. The 2026-12-11 review found no verified equivalent for this **STM8L151C8U6**. Neither probe provides this as a normal read function. Preserve the only upstairs remote and use passive RF signal observations or board inspection if SWIM reads are blocked.

## Offline analysis and deliverables

Use the exact device memory map and an STM8 disassembler. Start at the reset and interrupt vectors, then trace button scanning, supply checks, group state, EEPROM handling and radio initialization. Compare predicted frame lengths and timing with the existing recordings. Separate observed values from hypotheses and cite addresses and firmware hashes. A one-way transmitter cannot establish the motor's two-way discovery policy.

Return a photo-based pad map, a readout feasibility verdict and a sanitized findings report. If protected, prioritize board repair and passive observations. Do not write to the original, copy another remote's identity, enroll devices or operate blinds as part of this investigation. Update this document and [status](STATUS.md) as evidence changes.
