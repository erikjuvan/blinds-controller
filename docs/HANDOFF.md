# Linux bench handoff

**2026-12-13 independent controller update.** Blind 5 accepts the C3 as an additional one-way controller. UP and STOP worked before and after a C3 reboot, and the original Situo still worked. The verified one-way waveform is the 512-bit preamble from [HW-086](EXPERIMENTS.md#hw-086--blind-5-accepted-the-independent-one-way-c3-controller). The current bench build keeps that identity in CH5. CH1 and CH5 each controlled only their corresponding blinds with all drives powered. CH1 was removed and re-enrolled with its stored identity and worked again after a reboot. [Channel verification](EXPERIMENTS.md#hw-094--two-c3-channels-with-all-blinds-powered) · [CH1 lifecycle](EXPERIMENTS.md#hw-095--ch1-unpair-and-re-enroll-with-the-same-c3-identity) Two-way pairing and position feedback remain open.

CH1 can now open blind 1 programming without the Situo. CH2 was temporarily enrolled on blind 1 and then removed. Its saved identity now controls blind 2. CH4 controls blind 4, and CH3 now controls blind 3 using source `689A9D`. The standard app is installed and all five individual channels have verified operation. [CH2 and CH4](EXPERIMENTS.md#hw-097--enroll-the-remaining-c3-blind-channels) · [CH3 identity trial](EXPERIMENTS.md#hw-098--fresh-ch3-identity-restores-c3-control-of-blind-3) [Opener and cleanup](EXPERIMENTS.md#hw-096--ch1-opens-j406-programming-for-ch2-add-and-removal)

Ordinary Situo control was restored on all five matching groups before independent C3 enrollment. [Installation baseline and mappings](STATUS.md#verified-baseline)

Start new firmware features from `develop` on a dedicated branch and validate them before merging. The [desktop panel](BUILD.md#python-desktop-panel) on `develop` includes CH1–CH5 and CH6 All blinds. Group STOP has a known intermittent miss, with capture references in the panel guide. Start with [AGENTS.md](../AGENTS.md), [PROJECT_SPEC.md](../PROJECT_SPEC.md), [STATUS.md](STATUS.md) and [DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md). Preserve the five current identities and counters when upgrading. The original CH3 record is archived separately. Use the private current USB backup when checking the active records. Leave all drives powered by default. Open programming via the individual Situo channel and confirm only the intended blind jogs before sending a C3 PROG gesture.

## Two-way bench history

The Linux close-range comparison is complete. [HW-061](EXPERIMENTS.md#hw-061--ten-repeats-of-split-channel-discovery) repeated the [HW-058](EXPERIMENTS.md#hw-058--blind-5-discovery-reply-on-the-alternate-channel) setup ten times and verified three replies on nominal 869.85 MHz and two on 868.95 MHz. Five trials yielded no decoded reply. Use both channels when planning post-TX receive coverage. An SDR remains useful for simultaneous coverage and a common timebase across all three channels.

[HW-062](EXPERIMENTS.md#hw-062--pairing-sent-the-directed-key-initiation-and-timed-out) verified that the C3 accepted `0x29` during two-way pairing and that its directed `0x31` reached the air on 868.95 MHz. The exchange stopped while waiting for the key challenge `0x3C`. Two-way enrollment remains unconfirmed. Compare the follow-up channel and response timing to the reference J406 exchange before another authorized two-way attempt.

[HW-063](EXPERIMENTS.md#hw-063--pairing-discovery-reply-captured-on-the-alternate-channel) verified a `0x29` on 869.85 MHz during an actual pairing attempt while the C3 listened on 868.95 MHz. This series did not reach key initiation. The next receiver comparison should give pairing firmware a way to receive the alternate-channel discovery reply and preserve the ability to monitor the ensuing challenge.

[HW-065](EXPERIMENTS.md#hw-065--first-split-channel-pairing-attempt) verified that the updated C3 transmits discovery on 868.95 MHz, then arms RX on 869.85 MHz. Both receivers listened on the alternate channel and neither decoded a reply in this attempt. [The USB pairing command](BUILD.md#single-motor-pairing) can select the alternate reply channel explicitly.

[HW-066](EXPERIMENTS.md#hw-066--split-channel-pairing-reached-key-initiation-on-86985-mhz) verified the C3 accepted the alternate-channel reply and that its directed `0x31` went out on 869.85 MHz. The DevKit heard both frames. The remaining stall is the key challenge, after verified key initiation on either reply channel.

[HW-067](EXPERIMENTS.md#hw-067--key-challenge-monitored-on-both-observed-reply-channels) reached `0x31` three times with coverage on 869.85 MHz and 868.95 MHz and decoded no challenge. The next protocol comparison is the optional directed `0x2C` discovery confirmation before `0x31`.

[HW-070](EXPERIMENTS.md#hw-070--directed-discovery-confirmation-verified-on-air) verified the opt-in `0x2C` on 869.85 MHz followed by `0x31` after the confirmation timeout. Neither board decoded a `0x2D` acknowledgment or a `0x3C` challenge on that channel.

## What to connect

Run Codex from the controller checkout on the Linux laptop. Connect **both RF boards** to that laptop by USB. Leave the dedicated Wi-Fi relay in place with LAN access from the laptop. The relay is a third ESP32. It served blind 5 in the pairing trials and blind 4 in [HW-071](EXPERIMENTS.md#hw-071--blind-4-discovery-after-an-ordinary-power-restoration). Confirm which motor is connected to its output and which motors are powered before each power sequence.

| Device | Expected setup | Linux identification |
| --- | --- | --- |
| ESP32-C3 SuperMini with CC1101 | `c3-supermini-usb-wifi-rx-tx`, native USB, 115200 baud, 868950104 Hz programmed. Running clean Git revision `61fbcc677b2b`, ELF SHA-256 `9ff063f4ba8d2ce966ac836c2b3027647e182f4b62e3b877c645fc02f58a920e`. [HW-112](EXPERIMENTS.md#hw-112--flashed-firmware-git-provenance) USB `wifi-status` reports `min_modem`, and `iohc system-diagnostics PORT` reads system health. [HW-111](EXPERIMENTS.md#hw-111--live-c3-system-diagnostics) Verified LAN address `http://192.168.64.103/`. | Observed on `/dev/ttyACM0`. Match `iohc info` to the profile and running hash. Use `iohc http-status PORT` to check the server. Use the current Python host tools to avoid a native USB open resetting the C3 and interrupting LAN access. [HW-109](EXPERIMENTS.md#hw-109--usb-open-causes-c3-tcp-connection-delay) |
| ESP32 DevKit V1 with CC1101 | `devkit-usb-rx`, CP210x USB bridge, 921600 baud. Independent receive-only monitor at 868994934 Hz programmed with the existing +45 kHz trim. Running ELF SHA-256 `bd31fb6bbb24add4b6df40cf31113aeee608ede0036ad2a482e9aa7d0cbb223e`. | Observed on `/dev/ttyUSB0`. Match the profile and tuning with `iohc`. |
| ESP32 Wi-Fi relay | Used in the recovery and discovery bench work. The Linux sibling checkout contains `../esp32-blind-relay/relay.py`. HW-086 left motor power on throughout. | Use the current LAN address or hostname. [Relay repository](https://github.com/erikjuvan/esp32-blind-relay) |

Use the firmware already on the boards. Both boards received application-only flashes during the profile-name migration. The C3 retained every enrolled ID, key and counter. Build and flash instructions include app-only C3 flashing to preserve NVS. [Firmware profiles](BUILD.md#firmware-profiles)

## Passive preflight

From the controller checkout on Linux, use Python 3.10 or later. Resolve the actual port names with `iohc ports`. Prefer stable `/dev/serial/by-id/` paths when available. The port names below are examples. [Linux USB notes](BUILD.md#moving-the-bench-to-linux)

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -e ./host
iohc ports
iohc info /dev/ttyACM0
iohc status /dev/ttyACM0
iohc --baud 921600 info /dev/ttyUSB0
iohc --baud 921600 status /dev/ttyUSB0
```

Confirm both radios are ready and idle in RX with `marcstate=13`. Check capture is inactive with the `statistics` subcommand at each board's baud rate. Both USB links and the DevKit's independent Linux capture were exercised in HW-086. If the relay is part of the task, run the client's read-only `status` action and confirm its target with the operator. Supply the current relay address and any credentials locally. [Relay procedure](BUILD.md#blind-5-wi-fi-bench-relay)

## Evidence to carry forward

| Run | Result |
| --- | --- |
| [HW-049](EXPERIMENTS.md#hw-049--addressed-pairing-timed-out-after-blind-5-replied) | During pairing, the DevKit decoded the C3's `0x28` and the motor's `0x29` about 494 ms apart. It decoded no directed follow-up. The C3 build lacked stage diagnostics, so its decision is unknown. |
| [HW-050 and HW-051](EXPERIMENTS.md#hw-050--pairing-diagnostics-bring-up-and-isolated-blind-5-trial) | The instrumented pairing build sent `0x28`. Neither receiver decoded `0x29`; the C3 recorded zero valid candidates and reached no follow-up stage. |
| [HW-052](EXPERIMENTS.md#hw-052--passive-blind-5-wi-fi-relay-trial) | The relay acknowledged all power changes and finished ON. A passive recording detected no decodable motor traffic, and the jog was unobserved. Relay acknowledgment and physical jog are separate observations. |
| [HW-053](EXPERIMENTS.md#hw-053--relay-timed-discovery-reply-from-blind-5) | Discovery only, issued 5.016 s after final ON acknowledgment. Both boards decoded the same CRC-valid `0x29` from blind 5. The DevKit measured 726.456 ms between request and reply callbacks. The command ended after discovery as designed. |
| [HW-054](EXPERIMENTS.md#hw-054--relay-timed-pairing-stopped-at-discovery) | Pairing at a 5.000 s host delay sent a byte-identical `0x28`. Neither board decoded a reply. The C3 never attempted `0x31`, and enrollment was neither confirmed nor saved. |
| [SW-013](EXPERIMENTS.md#sw-013--offline-check-of-the-first-directed-pairing-frame) | Offline replay of HW-049's `0x29` verified the directed `0x31` framing. Later runs HW-062 and HW-066 independently decoded it on air. |

## Historical relay-timed two-way experiment

1. Do the passive preflight and record the positions, approximate distances and antenna orientation. With both boards moved closer, treat this as a new close-range baseline. Keep power, channel, firmware and the relay timing the same as HW-053. If an SDR is available, a passive recording of all three candidate channels is useful. The DevKit alone can reproduce the original same-channel comparison. [SDR and alternate-controller notes](RESOURCES.md#radio-alternatives-after-hw-054)
2. Obtain fresh, explicit authorization for the relay power sequence and **one discovery-only RF transmission**. Confirm blind 5 is the only powered motor. Ask whether the operator can observe the jog. If the operator authorizes a timed run without a jog cue, use final ON acknowledgment as the time reference and record the jog as unobserved.
3. Arm DevKit capture and open the C3 command session before the cut. For the reproducible timed run, log each relay acknowledgment and issue `bench trace 0x50` once at the target of 5 s after final ON. Capture and preserve every C3 trace record, response and DevKit block. The C3 uses its own trace receiver during the command, so its ordinary capture must be inactive. Compare the CRC-valid `0x28` and `0x29` from the monitor with the C3 result. Verify both boards return to idle RX and the relay reports ON. [Traced discovery command](BUILD.md#traced-discovery-on-the-pairing-receiver)
4. If a separate pairing attempt is authorized later, arm both boards again and run one `bench pair 0x50 A38F05` under the agreed conditions. Check whether the DevKit heard `0x29`, whether the C3 reported it as a valid candidate and accepted it, and whether both the stage log and monitor show the directed `0x31`. Keep movement, retries and any reset separate. [Pairing diagnostics](BUILD.md#single-motor-pairing)

The Windows timed helpers and raw originals are local under ignored `captures/local/` and were intentionally excluded from Git. The new session can reproduce the timed workflow using `SerialLink`, `Recorder` and the relay client's `run_power_sequence()`. Pass the current serial paths explicitly, capture the DevKit concurrently, use a monotonic timer from the final ON acknowledgment and save host UTC timestamps with the original records. [Serial transport](../host/iohc_toolkit/transport.py) · [Capture storage](../host/iohc_toolkit/capture.py)

Keep raw pairing captures and credentials private. Update [EXPERIMENTS.md](EXPERIMENTS.md) and [STATUS.md](STATUS.md) with the observed result and remaining questions.
