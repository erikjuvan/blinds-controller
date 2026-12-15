# io-homecontrol Toolkit

An RF diagnostic toolkit and bench controller for Somfy io-homecontrol blinds. The ESP32-C3 SuperMini and ESP32 DevKit V1 share a CC1101 driver and Python CLI. The target installation uses Somfy J406 io Protect motors and a Situo 5 Variation A/M io Pure II remote.

The two receiver profiles listen, sample RSSI and record demodulated pulse timing. The CLI saves annotated JSONL sessions and can decode, summarize or export them offline. The project includes public byte-level fixtures and a synthetic pulse recording.

The [C3 USB RX + TX profile](docs/BUILD.md#one-way-controller-bench) supports five independent one-way identities. CH1–CH5 each control their matching blind with all five drives powered, alongside the original Situo. CH5 survived the application upgrade and reboot, and CH1 passed unpairing and re-enrollment. CH1 can also open a programming window without the Situo. [Working baseline](docs/STATUS.md#verified-baseline) · [Hardware trial](docs/EXPERIMENTS.md#hw-094--two-c3-channels-with-all-blinds-powered)

The opt-in C3 Wi-Fi profile serves a browser panel with movement and tilt controls for CH1–CH5 and CH6 All blinds. It uses the same stored identities as USB and offers opt-in minimum Wi-Fi modem sleep. Browser and USB diagnostics report uptime, reset and Wi-Fi state, heap usage, and command timing. [Browser controls](docs/BUILD.md#browser-controls) · [HTTP API](docs/BUILD.md#http-channel-status) · [Wi-Fi setup](docs/BUILD.md#c3-wi-fi-station) · [Flashed firmware revision](docs/BUILD.md#flashed-firmware-revision)

The default production build for an always-on Wi-Fi controller is [`c3-supermini-usb-wifi-tx-ps12`](docs/BUILD.md#default-production-build).

`v0.1.0` is the first prerelease. A blind can intermittently ignore STOP or later commands during individual or CH6 group control. See the [known issue and test observations](docs/STATUS.md#intermittent-blind-response).

## Getting started

1. Install ESP-IDF **v5.5.6**, build the receiver and install the Python CLI using the [Windows and Linux instructions](docs/BUILD.md).
2. Select a [firmware profile](docs/BUILD.md#firmware-profiles), including the [numbered power profiles](docs/BUILD.md#c3-wi-fi-station) for the C3 Wi-Fi controller. Flash the bare board and confirm `iohc ports` and `iohc info PORT`. Disconnect USB before wiring the [SuperMini](docs/HARDWARE.md#wiring) or [DevKit V1](docs/HARDWARE.md#second-receiver--esp32-devkit-v1).
3. Reconnect USB, check `iohc status PORT`, `iohc registers PORT` and `iohc rssi PORT --watch`, then follow the [passive diagnostic procedure](docs/DIAGNOSTICS.md).

For the DevKit V1, put `--baud 921600` before each serial subcommand, as in `iohc --baud 921600 info PORT`. The DevKit starts at 868.995 MHz using the [receive correction measured for our module](docs/BUILD.md#firmware-profiles). All C3 profiles start at 868.950 MHz.

For the wired SuperMini and CC1101 setup, [enclosure v1](enclosure/README.md) includes FreeCAD source, printable base and lid STLs, and assembly instructions.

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
| [firmware/](firmware/) | ESP-IDF USB receiver and C3 USB and Wi-Fi controller profiles |
| [host/](host/) | Python CLI, original capture handling, decoder and Python tests |
| [Python desktop panel](docs/BUILD.md#python-desktop-panel) | USB control for CH1–CH5 and CH6 All blinds, with per-channel diagnostics, controller uptime and the last reset reason |
| [captures/](captures/README.md) | Recording guidance, synthetic example and unchanged upstream fixtures |
| [tests/native/](tests/native/) | Native C tests with a simulated SPI bus and motor replies |
| [enclosure/](enclosure/README.md) | SuperMini and CC1101 enclosure v1 with coil clearance and USB-C access |
| [Linux bench handoff](docs/HANDOFF.md) | Current hardware, passive preflight and how to preserve the working enrollment |
| [Situo control reference](docs/PROTOCOL.md#situo-control-reference-for-blind-5) | Observed blind motion and RF payloads for the handset controls |
| [One-way io-homecontrol Q&A](docs/ONE_WAY_QA.md) | Packet examples, C3 identity and persistence, and which details we measured |
| [STM8L handoff](docs/STM8L_REVERSE_ENGINEERING.md) | Situo PCB photos, candidate SWIM connections and read-only Flash procedure |
| [docs/](docs/) | [Status](docs/STATUS.md), [plan](docs/DEVELOPMENT_PLAN.md), [protocol](docs/PROTOCOL.md), [sources](docs/RESOURCES.md), [architecture](docs/ARCHITECTURE.md), [decisions](docs/DECISIONS.md), [test plan](docs/TEST_PLAN.md) and [experiment log](docs/EXPERIMENTS.md) |

See the [project specification](PROJECT_SPEC.md) for scope and [status](docs/STATUS.md) for verification and remaining bench work. Project code is under the [MIT license](LICENSE). Public fixtures retain their [upstream MIT notice](captures/examples/upstream/LICENSE).
