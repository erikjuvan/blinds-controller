# Linux bench handoff

Bench state as of 2026-12-12. Continue on `feature/single-motor-pairing`. The current milestone is M8, enrollment of an independent controller on one isolated motor. The immediate task is to establish a close-range discovery baseline for upstairs blind 5 (`A38F05`), then determine what the C3 does when it receives a discovery reply during an authorized pairing attempt. Start with [AGENTS.md](../AGENTS.md), [PROJECT_SPEC.md](../PROJECT_SPEC.md), [STATUS.md](STATUS.md) and [DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md).

## What to connect

Run Codex from the controller checkout on the Linux laptop. Connect **both RF boards** to that laptop by USB. Leave the dedicated Wi-Fi relay in place with LAN access from the laptop. The relay is a third ESP32 and serves only blind 5. The operator must confirm which motors are powered for the new session.

| Device | Expected setup | Linux identification |
| --- | --- | --- |
| ESP32-C3 SuperMini with CC1101 | `supermini-bench`, native USB, 115200 baud, 868950104 Hz programmed. Firmware from `55a1097`; installed ELF SHA-256 `40442a6c80624734689e3c7a04cc1fdfa50d432619288f51ec3332e3f634186b`. | Usually `/dev/ttyACM*`. Match `iohc info` to the profile and running hash. |
| ESP32 DevKit V1 with CC1101 | `devkit-rx`, CP210x USB bridge, 921600 baud. Independent receive-only monitor at 868994934 Hz programmed, the verified +45 kHz tuning correction for this module. | Usually `/dev/ttyUSB*`. Match the profile and tuning with `iohc`. |
| ESP32 Wi-Fi relay | The relay is already installed. Use the Python 3 standard-library client from the sibling checkout `../esp32_blind_relay/relay.py`. | Use the current LAN address or hostname. [Relay repository](https://github.com/erikjuvan/esp32-blind-relay) |

Use the firmware already on the boards. The Python CLI is sufficient for the move. Build and flash instructions are in [BUILD.md](BUILD.md#firmware), including app-only C3 flashing to preserve NVS if a firmware change is later required.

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

Confirm both radios are ready and idle in RX with `marcstate=13`. Check capture is inactive with the `statistics` subcommand at each board's baud rate. Run the relay client's read-only `status` action from the sibling checkout. The operator can supply the current relay address locally and set `BLIND_RELAY_KEY` in the environment when a power change is authorized. Keep the key out of chat, Git, process arguments and recordings. The host tests and mocked relay sequence passed under Ubuntu WSL. Physical USB capture on Linux remains untested. [Relay procedure](BUILD.md#blind-5-wi-fi-bench-relay)

## Evidence to carry forward

| Run | Result |
| --- | --- |
| [HW-049](EXPERIMENTS.md#hw-049--addressed-pairing-timed-out-after-blind-5-replied) | During pairing, the DevKit decoded the C3's `0x28` and the motor's `0x29` about 494 ms apart. It decoded no directed follow-up. The C3 build lacked stage diagnostics, so its decision is unknown. |
| [HW-050 and HW-051](EXPERIMENTS.md#hw-050--pairing-diagnostics-bring-up-and-isolated-blind-5-trial) | The instrumented pairing build sent `0x28`. Neither receiver decoded `0x29`; the C3 recorded zero valid candidates and reached no follow-up stage. |
| [HW-052](EXPERIMENTS.md#hw-052--passive-blind-5-wi-fi-relay-trial) | The relay acknowledged all power changes and finished ON. A passive recording detected no decodable motor traffic, and the jog was unobserved. Relay acknowledgment and physical jog are separate observations. |
| [HW-053](EXPERIMENTS.md#hw-053--relay-timed-discovery-reply-from-blind-5) | Discovery only, issued 5.016 s after final ON acknowledgment. Both boards decoded the same CRC-valid `0x29` from blind 5. The DevKit measured 726.456 ms between request and reply callbacks. The command ended after discovery as designed. |
| [HW-054](EXPERIMENTS.md#hw-054--relay-timed-pairing-stopped-at-discovery) | Pairing at a 5.000 s host delay sent a byte-identical `0x28`. Neither board decoded a reply. The C3 never attempted `0x31`, and enrollment was neither confirmed nor saved. |
| [SW-013](EXPERIMENTS.md#sw-013--offline-check-of-the-first-directed-pairing-frame) | Offline replay of the actual HW-049 `0x29` made the current controller generate the directed `0x31` with the upstream frame layout and an independently checked CRC. The first directed frame has yet to be verified on air. |

## First Linux experiment

1. Do the passive preflight and record the positions, approximate distances and antenna orientation. With both boards moved closer, treat this as a new close-range baseline. Keep power, channel, firmware and the relay timing the same as HW-053. If an SDR is available, a passive recording of all three candidate channels is useful. The DevKit alone can reproduce the original same-channel comparison. [SDR and alternate-controller notes](RESOURCES.md#radio-alternatives-after-hw-054)
2. Obtain fresh, explicit authorization for the relay power sequence and **one discovery-only RF transmission**. Confirm blind 5 is the only powered motor. Ask whether the operator can observe the jog. If the operator authorizes a timed run without a jog cue, use final ON acknowledgment as the time reference and record the jog as unobserved.
3. Arm DevKit capture and open the C3 command session before the cut. For the reproducible timed run, log each relay acknowledgment and issue `bench trace 0x50` once at the target of 5 s after final ON. Capture and preserve every C3 trace record, response and DevKit block. The C3 uses its own trace receiver during the command, so its ordinary capture must be inactive. Compare the CRC-valid `0x28` and `0x29` from the monitor with the C3 result. Verify both boards return to idle RX and the relay reports ON. [Traced discovery command](BUILD.md#traced-discovery-on-the-pairing-receiver)
4. If a separate pairing attempt is authorized later, arm both boards again and run one `bench pair 0x50 A38F05` under the agreed conditions. Check whether the DevKit heard `0x29`, whether the C3 reported it as a valid candidate and accepted it, and whether both the stage log and monitor show the directed `0x31`. Keep movement, retries and any reset separate. [Pairing diagnostics](BUILD.md#single-motor-pairing)

The Windows timed helpers and raw originals are local under ignored `captures/local/` and were intentionally excluded from Git. The new session can reproduce the timed workflow using `SerialLink`, `Recorder` and the relay client's `run_power_sequence()`. Pass the current serial paths explicitly, capture the DevKit concurrently, use a monotonic timer from the final ON acknowledgment and save host UTC timestamps with the original records. [Serial transport](../host/iohc_toolkit/transport.py) · [Capture storage](../host/iohc_toolkit/capture.py)

Keep raw pairing captures and credentials private. Update [EXPERIMENTS.md](EXPERIMENTS.md) and [STATUS.md](STATUS.md) with the observed result and remaining questions.
