# Experiments

## SW-001 — Native driver and RX-only bus contract

**Date:** 2026-12-01. **Environment:** Windows, MSVC 19.31 and CMake 4.1.2. **Method:** Build and run the CTest project in `tests/native` with the fake bus and 26/27 MHz configuration inputs. **Result:** 1/1 passed. The fake bus accepted only SRES, SIDLE and SRX, verified access to configuration and status registers, detected readback mismatch and exercised state, part and bus failures. An initial MSYS CMake invocation mixed native and MSYS paths. The working MSVC build found two explicit address-narrowing casts to add before the final pass.

## SW-002 — Host byte fixtures, pulse recovery and file integrity

**Date:** 2026-12-01. **Environment:** Windows, Python 3.10.7 and pySerial 3.5. **Method:** `python -m unittest discover -s host/tests -v` and `iohc summarize captures/examples/synthetic.jsonl`. **Result:** 10/10 tests passed. The exact upstream CSV blobs contain 24 Somfy first-capture frames, 52 Somfy up/down captures and 16 Velux frames. The CSV stores the command column in decimal. The test originally interpreted it as hexadecimal and was corrected to match the published bytes. The synthetic timing example gave one CRC-valid 2W frame. Serial exchange and capture shutdown were tested with fakes.

## SW-003 — ESP32-C3 cross-build and emulated boot

**Date:** 2026-12-01. **Environment:** ESP-IDF v5.5.6, RISC-V GCC 14.2.0, Windows. **Method:** Build and create an ESP32-C3 image with the bootloader, partition table and app. Boot the merged image in Espressif QEMU `9.2.2 esp_develop_9.2.2_20260417`, with GDB stopped at reset. Set a hardware breakpoint at `app_main` and continue. **Result:** GDB stopped in `app_main` from the FreeRTOS main task. The emulator does not model USB and there is no attached CC1101. Hardware acceptance remains pending.

The final firmware rebuild produced a 204,048-byte `iohc_rx.bin`, with 81% of the application partition free. esptool 4.14.0 validated the image checksum and embedded hash. The file SHA-256 for this build was `5dd1444a4dc36e7b2d1d493231a7d83c5c01e55c6ea4aa68cb8860f4878090ba`. This hash identifies the specific built image.

## EXP-001 — Reference CC1101 receive and activity

**Status:** Planned. **Objective:** Compare a known working remote with the background and validate the on-air profile and original pulse recording.

- Record SuperMini revision, radio PCB/crystal and antenna, firmware ELF hash, GPIO assignment, active frequency, rate, deviation, bandwidth and mode.
- Record distance, antenna placement, selected group, button, duration and the time of each press. Start at 868.95 MHz, 2-FSK, 38.4 ksym/s, 19.2 kHz deviation and 270.833 kHz receiver bandwidth.
- Save equal-duration background and reference sessions. Record five normal DOWN presses and whether the authorized blind moves. Save an independent GDO0/2 or SDR trace if available. Compare the original RMT pulses and any valid frame bytes.
- Save originals under `captures/local/` and note the paths and results here. Interpret queue drops, partial chunks, and near-noise-floor RSSI before drawing conclusions.

## EXP-002 — Local versus working installation

**Status:** Planned after EXP-001. Follow [DIAGNOSTICS.md](DIAGNOSTICS.md) for matched remote and motor trials. The depleted-battery history, previously observed motion after a power interruption, apparent cross-control and failed jog attempts are observations recorded in the [specification](../PROJECT_SPEC.md). Their causes have not been established.
