# io-homecontrol Toolkit

A receive-only RF diagnostic toolkit for Somfy io-homecontrol blinds. It uses an ESP32-C3 SuperMini, a CC1101 868 MHz module and a Python CLI over native USB. The initial target is the Somfy J406 io Protect motor and Situo 5 Variation A/M io Pure II remote.

The firmware reads the radio's identity and registers, configures RX, samples RSSI and records demodulated pulse timing. The CLI saves annotated JSONL sessions and can decode, summarize or export those recordings offline. The project includes public byte-level fixtures and a synthetic pulse recording. Independent controller work is a later milestone.

## Getting started

1. Install ESP-IDF **v5.5.6**, build the receiver and install the Python CLI using the [Windows and Linux instructions](docs/BUILD.md).
2. Flash the bare ESP32-C3 and confirm `iohc ports` and `iohc info PORT`. Disconnect it from USB before connecting the module using the [wiring diagram](docs/HARDWARE.md#wiring).
3. Reconnect USB, check `iohc status PORT`, `iohc registers PORT` and `iohc rssi PORT --watch`, then follow the [passive diagnostic procedure](docs/DIAGNOSTICS.md).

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
| [firmware/](firmware/) | ESP-IDF project and the RX driver, SPI, RMT and USB components |
| [host/](host/) | Python CLI, original capture handling, decoder and Python tests |
| [captures/](captures/README.md) | Recording guidance, synthetic example and unchanged upstream fixtures |
| [tests/native/](tests/native/) | Native C radio tests with a simulated SPI bus |
| [docs/](docs/) | [Status](docs/STATUS.md), [plan](docs/DEVELOPMENT_PLAN.md), [protocol](docs/PROTOCOL.md), [sources](docs/RESOURCES.md), [architecture](docs/ARCHITECTURE.md), [decisions](docs/DECISIONS.md), [test plan](docs/TEST_PLAN.md) and [experiment log](docs/EXPERIMENTS.md) |

See the [project specification](PROJECT_SPEC.md) for scope and [status](docs/STATUS.md) for verification and remaining bench work. Project code is under the [MIT license](LICENSE). Public fixtures retain their [upstream MIT notice](captures/examples/upstream/LICENSE).
