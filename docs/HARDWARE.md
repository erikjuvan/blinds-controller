# Hardware and bring-up

## Wiring

Power the SuperMini over native USB. Disconnect USB before wiring and match both boards to the layouts below. Use the ESP32-C3 GPIO numbers in `menuconfig` when changing the pin assignments.

Place both boards component-side up. Put the SuperMini on the left with USB-C at the top and the CC1101 on the right with its antenna pads facing out. Route MOSI and MISO around the SuperMini's USB end and CSN and GDO2 around its antenna end. The other four wires leave its right edge. Leave enough room to plug in USB. The diagram shows one routing option with each wire crossing drawn separately.

![Wiring diagram with the USB-C connector at the top of the SuperMini and the CC1101 antenna pads at the far right. The eight labeled wires connect the CC1101 pads to the matching SuperMini markings in the text map below.](images/supermini-cc1101-wiring.png)

The oriented board photos, package label and pinout references are indexed in the [hardware image folder](images/README.md).

The project board was identified from photos on 2026-12-10. Its underside is marked **TENSTAR ROBOT ESP32-C3 Super Mini**. The packaging identifies it as `K93-ESP32-C3-SuperMini` and lists Shenzhen Esida Electronics Co., Ltd. as the manufacturer. The PCB revision remains unconfirmed. The numbered pads in the photo match the Tenstar Robot layout documented by NuttX. [Tenstar Robot photos and header map](https://nuttx.apache.org/docs/latest/platforms/risc-v/esp32c3/boards/esp32c3-supermini/index.html#pin-mapping)

With the components facing up and USB-C at the top, the row on the left reads `5, 6, 7, 8, 9, 10, 20, 21` from the USB end. The row on the right reads `5V, G, 3.3, 4, 3, 2, 1, 0`. The back silkscreen shows all the numbers. `G` is ground and `3.3` is the rail for CC1101 VCC. The WMNologo reference diagram shows the underside. [WMNologo SuperMini pin diagram](https://www.nologo.tech/en/product/esp32/esp32c3SuperMini/esp32C3SuperMini.html#pin-diagram)

With the CC1101 antenna pads on the right, count the eight signal pads down the left edge, starting at VCC. With the antenna pads at the top, the same order runs left to right along the bottom edge.

```text
CC1101 signal pads        SuperMini markings
1  VCC          ◄──────── 3.3
2  GND          ───────── G
3  MOSI / SI    ◄──────── 6  (GPIO6)
4  SCLK         ◄──────── 4  (GPIO4)
5  MISO / SO    ────────► 5  (GPIO5)
6  GDO2         ────────► 10 (GPIO10, carrier sense)
7  GDO0         ────────► 3  (GPIO3, demodulated data)
8  CSN          ◄──────── 7  (GPIO7)
```

Connect the 868 MHz antenna to the center of the three antenna pads on the CC1101.

The WMNologo pin diagram and the Nologo Arduino variant both assign SCK/MISO/MOSI/SS to GPIO4/5/6/7. Some SuperMini diagrams use the Seeed XIAO ESP32C3 labels, including `D8/SCK`, `D9/MISO` and `D10/MOSI` on GPIO8/9/10. Use the GPIO numbers in the wiring diagram above. [Nologo Arduino pin definitions](https://github.com/espressif/arduino-esp32/blob/c31afcfbb41d644d0ef1d0963b0c2f1389595431/variants/nologo_esp32c3_super_mini/pins_arduino.h) · [Seeed XIAO ESP32C3 pin map](https://wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started/#pin-map)

The firmware runs SPI2 at 1 MHz and routes SCLK, MISO and MOSI through the GPIO matrix. SPI2's direct IO_MUX pins are SCLK on GPIO6, MISO on GPIO2, MOSI on GPIO7 and CS0 on GPIO10. The project map avoids the GPIO2, GPIO8 and GPIO9 boot straps and reserves GPIO18/19 for native USB. GPIO4–7 also serve as external JTAG pads and are available in the standard native USB Serial/JTAG setup. [Firmware pin defaults](../firmware/main/Kconfig.projbuild) · [Radio port](../firmware/components/radio_port/radio_port.c) · [ESP-IDF SPI routing](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-reference/peripherals/spi_master.html#gpio-matrix-and-io-mux) · [ESP32-C3 datasheet v2.5, §2.3 and §3.1](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf#page=19)

- Use 3.3 V power and logic. The bare chip's TI supply range is 1.8–3.6 V. Verify the module voltage and regulator headroom. Keep ground and SPI wires short. Use local decoupling if the breakout lacks it, such as 100 nF plus several µF across its 3.3 V supply. TI quotes roughly 15–17 mA for common RX settings. An amplified breakout may have different current needs. Use a matching 868 MHz module and antenna. A nominal free-space quarter-wave at 868.95 MHz is about 86 mm, with real antenna length dependent on the feed and ground plane. [TI datasheet](https://www.ti.com/lit/ds/symlink/cc1101.pdf)
- If the module lacks a CSn pull-up, add 10 kΩ from CSn to 3.3 V to hold it inactive while the MCU pin is high-impedance. The radio driver controls CSn as a GPIO so it can assert CSn and wait for SO to go low before clocking the CC1101. Espressif specifies typical 5 ns low-going output pulses at power-up on GPIO6, GPIO7 (CSn) and GPIO10 (GDO2 input in this project). Check repeatable cold starts as part of SPI bring-up. [TI datasheet, §10](https://www.ti.com/lit/ds/symlink/cc1101.pdf#page=29) · [ESP32-C3 datasheet, table 2-2](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf#page=18)
- Use `idf.py -C firmware menuconfig`, **io-homecontrol receiver**, to change pins or set the oscillator frequency. Verify the specific SuperMini's silkscreen, LEDs, pin exposures and module crystal before changing the defaults.
- Native USB Serial/JTAG appears as a COM port or a Linux `/dev/ttyACM*` device. If automatic flashing fails, hold BOOT, tap RESET and release BOOT, then try the newly enumerated port. On Linux, grant serial access using the distribution's port group. Close serial monitors before capturing. [ESP-IDF native USB guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-guides/usb-serial-jtag-console.html)

### Bench power measurements

Use one supply for the SuperMini. For a metered 5.0 V bench supply, unplug USB and power the board at `5V` and `G` with the ammeter in series. Switch the bench output off and disconnect it before reconnecting USB for a flash. Read the Wi-Fi diagnostics during measurements. The PCB revision and the isolation between USB VBUS and the bench board's `5V` pin remain unverified. Published SuperMini layouts show both a direct connection and a diode. The board guide specifies one power source at a time. [SuperMini external power guide](https://www.th3dstudio.com/wp-content/uploads/2024/05/ESP32-C3-SuperMini-datasheet.pdf#page=3) · [SuperMini layout comparison](https://michel.sigmdel.ca/ha/esp8266/super_mini_esp32c3_en.html#powering-the-board)

### CC1101 868 MHz breakout reference

The project module was compared with this annotated reference using photos from 2026-12-10. Its `CC1101 868MHz Module` marking, 8+3 pad layout, visible traces and component placement match the reference. The pad order agrees with a supplier photo of this layout and the VT-CC1101-868/915M module manual. TI's chip datasheet identifies `MOSI` as `SI`, `MISO` as `SO`, and `CSN` as active low. [Electro-Pro pinout photo](https://electro-proto.fr/1090-large_default/module-sans-fil-cc1101-868-mhz-transmission-longue-distance-avec-antenne.jpg) · [DigiRF module manual, p. 4](https://www.digirf.com/media/datasheet/VT-CC1101-868-915M.pdf#page=4) · [TI CC1101 datasheet, §5 and §10](https://www.ti.com/lit/ds/symlink/cc1101.pdf#page=20)

![Green CC1101 868 MHz breakout viewed from the component side. Left edge from top to bottom is VCC, GND, MOSI, SCLK, MISO, GDO2, GDO0, CSN. Right edge is GND, ANT, GND.](images/cc1101-868mhz-module-pinout.png)

With the components facing up and the three antenna pads at the top, the eight pads along the bottom are `VCC, GND, MOSI, SCLK, MISO, GDO2, GDO0, CSN` from left to right. The top pads are `GND, ANT, GND`. Connect the antenna to the center `ANT` pad. The adjacent pads are antenna ground for a coax shield. Power VCC from the SuperMini's `3.3` pad and use the GND pad beside VCC for the shared ground. The project module's crystal is marked `26.000 MHz`, which matches the firmware default.

The annotated image was supplied for reference. Its original publisher and the project module's manufacturer and PCB revision are unconfirmed. The comparison establishes the visible layout. Electrical verification is part of SPI bring-up.

## Second receiver — ESP32 DevKit V1

Proposed 2026-12-11 from owner photos 20261211_095607.jpg and 20261211_095552.jpg. Disconnect USB and place both boards component-side up. Point the DevKit USB connector down and the green CC1101 antenna pads to the right. Count the radio pads from top to bottom on the left edge. All eight DevKit connections use the right row. Verify existing leads by continuity with power removed.

![ESP32 DevKit V1 receiver with eight color-coded connections to the CC1101 and the antenna on the center pad](images/devkit-v1-cc1101-wiring.svg)

The colors identify connections in the drawing. Match the labels on the board regardless of wire color. Crossings are separate wires. Connect the 868 MHz antenna to the center ANT pad. Use only 3V3 for VCC.

| CC1101 pad | DevKit label | Right row from top |
|---|---|---|
| 1 VCC | 3V3 | 15 |
| 2 GND | GND | 14 |
| 3 SI / MOSI | D23 | 1 |
| 4 SCLK | D18 | 7 |
| 5 SO / MISO | D19 | 6 |
| 6 GDO2 carrier | D22 | 2 |
| 7 GDO0 data | D21 | 5 |
| 8 CSn | D5 | 8 |

[Espressif SPI pin example](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/spi.html) matches the apparent existing SPI leads. D21 and D22 are project choices. [GPIO5 defaults high at reset](https://documentation.espressif.com/esp32_datasheet_en.pdf#page=22). Keep CSn high during reset with a 10 kΩ pull-up to 3V3 if absent. Use the [devkit-usb-rx profile](BUILD.md#firmware-profiles). Leave TX0 and RX0 free for the USB bridge. GDO2 is required because the [DevKit capture path](ARCHITECTURE.md#devkit-v1-receiver) waits for carrier detection. The C3 image is incompatible. [HW-011](EXPERIMENTS.md#hw-011--devkit-v1-flash-and-passive-bring-up) verified SPI and passive capture. [HW-016](EXPERIMENTS.md#hw-016--fixed-45-khz-with-both-remotes) verified both reference remotes with the +45 kHz receive correction now applied at startup.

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

The experimental controller adapter uses the same wiring with different pin roles. GPIO3 drives CC1101 GDO0 during waveform generation, and GPIO10 receives demodulated data from GDO2. The diagnostic receiver uses the roles in the wiring table. The first controller bench test should verify pin directions, continuous waveform output, PA setting and TX-to-RX timing with the installation isolated. [TI CC1101 datasheet, §27.1](https://www.ti.com/lit/ds/symlink/cc1101.pdf)
