# Hardware and bring-up

## Wiring

Power the SuperMini over native USB. With USB power disconnected, wire by the ESP32-C3 **GPIO numbers** and the CC1101 PCB's printed signal names. Verify both boards' header layouts. Enter the GPIO numbers in `menuconfig` as well.

The project board was identified from photos on 2026-12-10. Its underside is marked **TENSTAR ROBOT ESP32-C3 Super Mini**. The packaging identifies it as `K93-ESP32-C3-SuperMini` and lists Shenzhen Esida Electronics Co., Ltd. as the manufacturer. The PCB revision remains unconfirmed. The numbered pads in the photo match the Tenstar Robot layout documented by NuttX. [Tenstar Robot photos and header map](https://nuttx.apache.org/docs/latest/platforms/risc-v/esp32c3/boards/esp32c3-supermini/index.html#pin-mapping)

With the components facing up and USB-C at the top, the row on the left reads `5, 6, 7, 8, 9, 10, 20, 21` from the USB end. The row on the right reads `5V, G, 3.3, 4, 3, 2, 1, 0`. The back silkscreen shows all the numbers. `G` is ground and `3.3` is the rail for CC1101 VCC. The WMNologo reference diagram shows the underside. [WMNologo SuperMini pin diagram](https://www.nologo.tech/en/product/esp32/esp32c3SuperMini/esp32C3SuperMini.html#pin-diagram)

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

The WMNologo pin diagram and the Nologo Arduino variant both assign SCK/MISO/MOSI/SS to GPIO4/5/6/7. Some SuperMini diagrams use the Seeed XIAO ESP32C3 labels, including `D8/SCK`, `D9/MISO` and `D10/MOSI` on GPIO8/9/10. Use the GPIO numbers in the wiring diagram above. [Nologo Arduino pin definitions](https://github.com/espressif/arduino-esp32/blob/c31afcfbb41d644d0ef1d0963b0c2f1389595431/variants/nologo_esp32c3_super_mini/pins_arduino.h) · [Seeed XIAO ESP32C3 pin map](https://wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started/#pin-map)

The firmware runs SPI2 at 1 MHz and routes SCLK, MISO and MOSI through the GPIO matrix. SPI2's direct IO_MUX pins are SCLK on GPIO6, MISO on GPIO2, MOSI on GPIO7 and CS0 on GPIO10. The project map avoids the GPIO2, GPIO8 and GPIO9 boot straps and reserves GPIO18/19 for native USB. GPIO4–7 also serve as external JTAG pads and are available in the standard native USB Serial/JTAG setup. [Firmware pin defaults](../firmware/main/Kconfig.projbuild) · [Radio port](../firmware/components/radio_port/radio_port.c) · [ESP-IDF SPI routing](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-reference/peripherals/spi_master.html#gpio-matrix-and-io-mux) · [ESP32-C3 datasheet v2.5, §2.3 and §3.1](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf#page=19)

- Use 3.3 V power and logic. The bare chip's TI supply range is 1.8–3.6 V. Verify the module voltage and regulator headroom. Keep ground and SPI wires short. Use local decoupling if the breakout lacks it, such as 100 nF plus several µF across its 3.3 V supply. TI quotes roughly 15–17 mA for common RX settings. An amplified breakout may have different current needs. Use a matching 868 MHz module and antenna. A nominal free-space quarter-wave at 868.95 MHz is about 86 mm, with real antenna length dependent on the feed and ground plane. [TI datasheet](https://www.ti.com/lit/ds/symlink/cc1101.pdf)
- If the module lacks a CSn pull-up, add 10 kΩ from CSn to 3.3 V to hold it inactive while the MCU pin is high-impedance. The radio driver controls CSn as a GPIO so it can assert CSn and wait for SO to go low before clocking the CC1101. Espressif specifies typical 5 ns low-going output pulses at power-up on GPIO6, GPIO7 (CSn) and GPIO10 (GDO2 input in this project). Check repeatable cold starts as part of SPI bring-up. [TI datasheet, §10](https://www.ti.com/lit/ds/symlink/cc1101.pdf#page=29) · [ESP32-C3 datasheet, table 2-2](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf#page=18)
- Use `idf.py -C firmware menuconfig`, **io-homecontrol receiver**, to change pins or set the oscillator frequency. Verify the specific SuperMini's silkscreen, LEDs, pin exposures and module crystal before changing the defaults.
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
