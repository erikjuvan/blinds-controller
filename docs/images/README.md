# Hardware images

The photos show the project boards and packaging supplied on 2026-12-10. The SuperMini is shown with USB-C at the top. The CC1101 is shown with its three antenna pads on the right. When looking at either board from the back, the left and right pad rows are mirrored from the component-side view. The [wiring guide](../HARDWARE.md#wiring) uses the component side of each board.

| Image | What it shows |
| --- | --- |
| [Wiring diagram](supermini-cc1101-wiring.png) | Recommended placement, eight labeled interconnects in CC1101 pad order, and antenna feed. The drawing is schematic and cable lengths depend on board spacing. |
| [DevKit V1 receiver wiring](devkit-v1-cc1101-wiring.svg) | 30-pin ESP-WROOM-32 board with USB down and radio antenna to the right. See the [second receiver pin map](../HARDWARE.md#second-receiver--esp32-devkit-v1). |
| [SuperMini front](esp32-c3-supermini-front.jpg) | USB-C, BOOT and RESET, and the corner pad markings. |
| [SuperMini back](esp32-c3-supermini-back.jpg) | Tenstar Robot branding and both numbered pad rows. |
| [SuperMini packaging](esp32-c3-supermini-package-label.jpg) | Model `K93-ESP32-C3-SuperMini` and the manufacturer listed on the label. |
| [SuperMini pinout with XIAO labels](esp32-c3-supermini-xiao-label-reference.png) | Supplied reference showing the SuperMini pad layout with Seeed XIAO convention labels. Use the green GPIO numbers with the wiring guide. Original publisher unconfirmed. |
| [CC1101 front](cc1101-868mhz-module-front.jpg) | `868MHz Module` marking, 26 MHz crystal and 8+3 pad layout. |
| [CC1101 back](cc1101-868mhz-module-back.jpg) | Reverse side and castellated pads. |
| [Annotated CC1101 pinout](cc1101-868mhz-module-pinout.png) | Supplied reference for this breakout layout. The [hardware guide](../HARDWARE.md#cc1101-868-mhz-breakout-reference) records the source comparison. Original publisher unconfirmed. |

The board photos were rotated for this folder. The supplied packaging photo and reference diagrams retain their original orientation.

## Situo remote

The owner supplied these photos on 2026-12-11. Repository copies retain the original filenames, orientation and image pixels. GPS and other camera metadata were removed. See the [SWIM pad map](../STM8L_REVERSE_ENGINEERING.md#photo-evidence-and-pad-map) before probing.

| Photo | Detail |
|---|---|
| [U1 marking](situo/20261211_142953.jpg) | STM8L151 C8U6 and pin 1 dot |
| [U1 surroundings](situo/20261211_143017.jpg) | Switch, wheel and suspect footprints near R25 and C1 |
| [Test pads](situo/20261211_143041.jpg) | SWIM1 column, adjacent TP41 and TP40, RF and button labels |
| [Antenna end](situo/20261211_143046.jpg) | U2, XT1 marked 26.000, RF network and SW5–SW7 |
| [Battery end](situo/20261211_143051.jpg) | Coin cell installed, pad order and MODULIX IO marking |
| [Board identification](situo/20261211_143101.jpg) | PCB number, revision sticker, SW9 and indicator row |
