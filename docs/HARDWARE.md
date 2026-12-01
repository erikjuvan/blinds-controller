# Hardware and bring-up

## Wiring

Power the SuperMini over native USB. With USB power disconnected, wire by the CC1101 PCB's printed labels and verify the pinout of the actual module. Header order and label conventions vary.

```text
PC USB data cable ── ESP32-C3 SuperMini       CC1101 868 MHz
                     3V3 ─────────────────── VCC (3.3 V)
                     GND ─────────────────── GND
                   GPIO4 ──────────────────► SCLK
                   GPIO5 ◄────────────────── SO / MISO
                   GPIO6 ──────────────────► SI / MOSI
                   GPIO7 ──────────────────► CSn / CS
                   GPIO3 ◄────────────────── GDO0 (demodulated data)
                  GPIO10 ◄────────────────── GDO2 (carrier sense)
                                               ANT ── 868 MHz antenna
```

- Use 3.3 V power and logic. The bare chip's TI supply range is 1.8–3.6 V. Verify the module voltage and regulator headroom. Keep ground and SPI wires short. Use local decoupling if the breakout lacks it, such as 100 nF plus several µF across its 3.3 V supply. TI quotes roughly 15–17 mA for common RX settings. An amplified breakout may have different current needs. Use a matching 868 MHz module and antenna. A nominal free-space quarter-wave at 868.95 MHz is about 86 mm, with real antenna length dependent on the feed and ground plane. [TI datasheet](https://www.ti.com/lit/ds/symlink/cc1101.pdf)
- A 10 kΩ pull-up on CSn keeps it inactive while the MCU boots if the module lacks a pull-up. GPIO18/19 are USB D−/D+. The provided pin configuration also avoids boot straps 2/8/9 and the flash/supply pin range. Use `idf.py -C firmware menuconfig`, **io-homecontrol receiver**, to change pins or set the oscillator frequency. Verify the specific SuperMini's silkscreen, LEDs, pin exposures and module crystal before changing the defaults. [ESP32-C3 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-c3_datasheet_en.pdf)
- Native USB Serial/JTAG appears as a COM port or a Linux `/dev/ttyACM*` device. If automatic flashing fails, hold BOOT, tap RESET and release BOOT, then try the newly enumerated port. On Linux, grant serial access using the distribution's port group. Close serial monitors before capturing. [ESP-IDF native USB guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-guides/usb-serial-jtag-console.html)

## Expected register and activity checks

At a nominal 26 MHz crystal the starting profile uses `FREQ2:0 = 21 6b d1` (868,950,104 Hz programmed), `MDMCFG4:2 = 6a 83 00` (270,833 Hz bandwidth, 38,383 symbols/s, 2-FSK), `DEVIATN = 34` (19,043 Hz), `PKTCTRL0 = 30`, `IOCFG0 = 0d` and `IOCFG2 = 0e`. Expected chip PARTNUM is zero, VERSION must be neither zero nor 0xff, and MARCSTATE is 0x0d in RX. The actual register response determines what is present. Frequency is calculated from the declared oscillator and still depends on calibration and tolerance.

Use `info` with the bare board first. It should report firmware information even when the radio is unavailable. Reconnect USB after wiring the module, then query `status`, `registers` and `rssi --watch`. If status fails, verify 3.3 V, CSn and SO from reset to the first SPI command, then use `reset` and recheck. For GDO0/2 verification use a logic analyzer referenced to the receiver ground. GDO2 and default RSSI conversion (74 dB offset) are qualitative until calibrated.

## Capture modes compared

| Mode | Practical tradeoff |
| --- | --- |
| CC1101 asynchronous serial + RMT | Selected. Hardware measures both levels and durations without an ISR for each edge. CC1101 asynchronous demodulation can introduce jitter of about 1/8 symbol and very short spurs. RMT applies a glitch filter and loses information below that threshold. |
| CC1101 FIFO packet mode | Ordinary hardware framing/CRC does not remove 8N1 cells. Flipper's 0x57fd sync aligns a fixed-length FIFO for software unwrapping. Good cross-check after direct capture and useful for robust targeted sniffing. |
| CC1101 synchronous serial | The radio supplies a recovered clock and data. A clocked peripheral or lightweight ISR can pack bits, using both GDO pins. Verify recovered clock/polarity and missed preamble before preferring it. |
| UART/direct | A hardware UART at 38.4 kbaud can be a quick 8N1 check, but obscures early preamble, framing errors, glitches and partial cells. |
| Edge interrupt or timer input capture | A porting option on STM32. A GPIO ISR per transition increases load. An input capture with DMA or sampled GPIO can give an independent timing reference. |

GDO2 is polled in the initial firmware. It is an activity indicator, not a gate for GDO0, so weak or malformed activity is still recorded where RMT can measure it. An in-burst interrupt or a sampling ring can improve RSSI timing once the bench trials establish what is needed.
