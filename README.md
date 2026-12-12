# io-homecontrol Toolkit

An RF diagnostic toolkit for Somfy io-homecontrol blinds. The ESP32-C3 SuperMini and ESP32 DevKit V1 share a CC1101 driver and Python CLI. Both receiver builds are listen-only. The initial target is the Somfy J406 io Protect motor and Situo 5 Variation A/M io Pure II remote.

The firmware reads the radio's identity and registers, configures RX, samples RSSI and records demodulated pulse timing. The CLI saves annotated JSONL sessions and can decode, summarize or export those recordings offline. The project includes public byte-level fixtures and a synthetic pulse recording. A separate opt-in firmware build exposes discovery-only commands for isolated bench work. [Bench build and command](docs/BUILD.md#opt-in-discovery-bench)

The opt-in C3 bench profile also supports [recorded discovery scans](docs/BUILD.md#recorded-discovery-scan) with selectable reply channels and an optional independent DevKit recording. The USB command `capture scan` exercises channel switching without transmitting. The C3 recorded both alternate channels and restored reception during a [live discovery test](docs/EXPERIMENTS.md#hw-023--corrected-rotating-discovery). No motor reply was captured. It also includes an offline-tested single-motor pairing command. Live enrollment has yet to be verified.

## Getting started

1. Install ESP-IDF **v5.5.6**, build the receiver and install the Python CLI using the [Windows and Linux instructions](docs/BUILD.md).
2. Select a [firmware profile](docs/BUILD.md#firmware-profiles), flash the bare board and confirm `iohc ports` and `iohc info PORT`. Disconnect USB before wiring the [SuperMini](docs/HARDWARE.md#wiring) or [DevKit V1](docs/HARDWARE.md#second-receiver--esp32-devkit-v1).
3. Reconnect USB, check `iohc status PORT`, `iohc registers PORT` and `iohc rssi PORT --watch`, then follow the [passive diagnostic procedure](docs/DIAGNOSTICS.md).

For the DevKit V1, put `--baud 921600` before each serial subcommand, as in `iohc --baud 921600 info PORT`. The DevKit starts at 868.995 MHz using the [receive correction measured for our module](docs/BUILD.md#firmware-profiles). Both C3 profiles start at 868.950 MHz.

With the host environment active, try the offline example without the board.

```text
iohc summarize captures/examples/synthetic.jsonl
iohc decode captures/examples/synthetic.jsonl synthetic.frames.jsonl
```

With the board connected, create `captures/local/`, replace `COM7` with its detected port and use a unique filename for every recording.

```text
iohc capture COM7 captures/local/background.jsonl --label background_rf_activity --seconds 60
iohc export captures/local/background.jsonl background.csv --format csv
```

## Repository guide

| Path | Contents |
| --- | --- |
| [firmware/](firmware/) | ESP-IDF receiver, two-way controller and optional CC1101 adapter |
| [host/](host/) | Python CLI, original capture handling, decoder and Python tests |
| [captures/](captures/README.md) | Recording guidance, synthetic example and unchanged upstream fixtures |
| [tests/native/](tests/native/) | Native C tests with a simulated SPI bus and motor replies |
| [Linux bench handoff](docs/HANDOFF.md) | Current hardware state, passive preflight and the next isolated blind 5 test |
| [STM8L handoff](docs/STM8L_REVERSE_ENGINEERING.md) | Situo PCB photos, candidate SWIM connections and read-only Flash procedure |
| [docs/](docs/) | [Status](docs/STATUS.md), [plan](docs/DEVELOPMENT_PLAN.md), [protocol](docs/PROTOCOL.md), [sources](docs/RESOURCES.md), [architecture](docs/ARCHITECTURE.md), [decisions](docs/DECISIONS.md), [test plan](docs/TEST_PLAN.md) and [experiment log](docs/EXPERIMENTS.md) |

See the [project specification](PROJECT_SPEC.md) for scope and [status](docs/STATUS.md) for verification and remaining bench work. Project code is under the [MIT license](LICENSE). Public fixtures retain their [upstream MIT notice](captures/examples/upstream/LICENSE).
