# Hardware Targets

Every shipping PlatformIO environment is listed in
[`RELEASE_ENVS`](../RELEASE_ENVS). Each board's pin map is its
`src/hal/hw_<board>.h`, adapted from camillia-mt; the radio wiring MeshCore
uses is the env's `P_LORA_*` / `SX126X_*` / `LR11X0_*` flags in
[`platformio.ini`](../platformio.ini), taken from the wadamesh env named in
each section, and the board arm in
[`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp).

All boards run the same LoRa defaults (869.618 MHz, 62.5 kHz, SF8, 22 dBm), so
they join the same mesh out of the box.

## LilyGo T-Deck Plus (`tdeck`)

| Spec | T-Deck Plus |
| --- | --- |
| **Build env** | `tdeck` (`espressif32@7.0.1`, Arduino 2.0.17) |
| **MCU** | ESP32-S3FN16R8 |
| **PSRAM** | 8 MB octal |
| **Flash** | 16 MB; [`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv): two 6.25 MB app slots and a 3.3 MB LittleFS partition for identity, contacts, channels and history |
| **Display** | 2.8″ ST7789 IPS, 320×240 (landscape), on SPI2 (SCK 40, MISO 38, MOSI 41, CS 12, DC 11), backlight PWM on 42 |
| **LoRa radio** | SX1262 on the same SPI bus (CS 9, DIO1 45, RST 17, BUSY 13), DIO2 RF switch, 1.8 V TCXO on DIO3, up to 22 dBm |
| **GNSS** | u-blox MIA-M10Q on UART1 (RX 44, TX 43, 38 400 baud) |
| **Input** | I²C QWERTY keyboard (0x55, INT 46) + GT911 capacitive touch (0x5D, INT 16) on SDA 18 / SCL 8, optical trackball (up 3, down 2, left 1, right 15, click 0) |
| **Audio** | I²S amplifier (WS 5, BCK 7, DOUT 6) |
| **Battery sensing** | ADC resistor divider (1:2) on GPIO4 |
| **microSD** | Yes, CS 39 on the shared SPI bus |
| **Power** | GPIO10 held high at boot keeps the peripheral rail up |

The TFT, SD card and radio share one SPI bus, and everything that uses it runs
on the Arduino loop task, so they never overlap. The radio uses the global
Arduino `SPI` object, as camillia-mt does.

The full pin map and feature flags are in
[`src/hal/hw_tdeck.h`](../src/hal/hw_tdeck.h); the radio wiring MeshCore uses
is in [`platformio.ini`](../platformio.ini) (`P_LORA_*`, `SX126X_*`) and
[`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp).

## Elecrow ThinkNode M9 (`m9`)

| Spec | ThinkNode M9 |
| --- | --- |
| **Build env** | `m9` (`espressif32@7.0.1`, custom board [`boards/thinknode_m9.json`](../boards/thinknode_m9.json)) |
| **MCU** | ESP32-S3R8, 8 MB octal PSRAM, 16 MB flash ([`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv)) |
| **Display** | 2.4″ ST7789, 240×320, SPI2 (SCK 40, MISO 38, MOSI 47, CS 16, DC 15, RST 14), backlight PWM on 17 (inverted) |
| **LoRa radio** | Semtech LR1110 on the same SPI bus (NSS 39, DIO1 42, RST 45, BUSY 41), 3.3 V TCXO on DIO3, RF switch on DIO5/DIO6, boosted RX gain |
| **GNSS** | UART (RX 2, TX 3, 115 200 baud) |
| **Input** | I²C QWERTY keyboard controller (0x6C on Wire1, SDA 20 / SCL 21, INT 12) with d-pad; BOOT button on GPIO0; no touch |
| **Audio** | Passive buzzer on GPIO9 |
| **Battery sensing** | ADC divider (1:2) on GPIO13 |
| **microSD** | CS 48 on the shared SPI bus |

The LR1110 needs meshcomod's `CustomLR1110Wrapper`; `src/mc/mc_m9_lr1110.h`
adds wadamesh's AGC-reset TCXO re-apply and IRQ-based RX-done poll, and
`tools/patch_radiolib_lr11x0.py` (from camillia-mt) keeps RadioLib's `begin()`
working on pre-production LR1110 firmware. Radio wiring from wadamesh
`[env:ThinkNode_M9_companion_radio_touch]` and `variants/thinknode_m9/`.

## Attaky Mesh Deck 1.0 (`mesh-deck`)

| Spec | Mesh Deck 1.0 |
| --- | --- |
| **Build env** | `mesh-deck` (`espressif32@7.0.1`, `esp32-s3-devkitc-1`) |
| **MCU** | ESP32-S3 N16R8, 16 MB flash, 8 MB octal PSRAM |
| **Display** | 2.4″ ST7789, 240×320, SPI3 (SCK 11, MOSI 13, CS 45, DC 12), backlight on 14 |
| **LoRa radio** | SX1262, own SPI (SCK 5, MISO 7, MOSI 6, NSS 8, DIO1 21, RST 9, BUSY 16), DIO2 RF switch, crystal (no TCXO) |
| **GNSS** | UART (host RX 17, TX 18, 9600 baud) |
| **Input** | FT6636 touch, optional keyboard module, front d-pad and shoulder buttons on AW9523 expanders, all on I²C SDA 2 / SCL 1; BOOT button on GPIO38 |
| **Battery sensing** | MAX17048 fuel gauge (0x36) |
| **microSD** | None |

The touch controller's reset is expander 0x59 P13, released before the panel
starts. Console is UART0 through a USB-UART bridge; after flashing, power-cycle
the board (`board_upload.after_reset = no_reset`). Radio wiring from wadamesh
`[env:attaky_mesh_series_companion_radio_touch]` (the v1 variant; v1.9 adds a
TCXO, RXEN and microSD this board lacks).

## Elecrow CrowPanel Advance 3.5″ (`crowpanel-35`)

| Spec | CrowPanel Advance 3.5″ |
| --- | --- |
| **Build env** | `crowpanel-35` (`espressif32@7.0.1`, `esp32-s3-devkitc-1`) |
| **MCU** | ESP32-S3, 16 MB flash, 8 MB octal PSRAM |
| **Display** | 3.5″ ILI9488, 480×320 landscape, SPI3 (SCK 42, MOSI 39, CS 40, DC 41), backlight on 38 |
| **LoRa radio** | SX1262 module in the wireless slot, SPI (SCK 10, MISO 9, MOSI 3, NSS 0, DIO1 1, RST 2, BUSY 46), DIO2 RF switch, 3.3 V TCXO; GPIO45 low routes the slot to LoRa |
| **GNSS** | UART (RX 18, TX 17, 9600 baud) |
| **Input** | GT911 touch (0x5D, SDA 15 / SCL 16, INT 47); no keyboard |
| **Battery sensing** | None |
| **microSD** | Software SPI (SCK 5, MISO 4, MOSI 6, CS 7) |

Radio wiring from wadamesh `[env:crowpanel_35_companion_radio_touch]` and
`variants/crowpanel_35/CrowPanel35Board.h`.

## Elecrow CrowPanel Advance 5.0″ (`crowpanel-50`)

| Spec | CrowPanel Advance 5.0″ |
| --- | --- |
| **Build env** | `crowpanel-50` (extends `crowpanel-35`) |
| **MCU** | ESP32-S3, 16 MB flash, 8 MB octal PSRAM |
| **Display** | 5″ 800×480 RGB panel (`src/hal/crowpanel_50_display.h`); backlight through the board's I²C controller / IO expander |
| **LoRa radio** | SX1262 module in the wireless slot, SPI (SCK 5, MISO 4, MOSI 6, NSS 8, DIO1 20, RST 19, BUSY 2), DIO2 RF switch, 3.3 V TCXO |
| **GNSS** | None |
| **Input** | GT911 touch (0x5D, SDA 15 / SCL 16); no keyboard |
| **Battery sensing** | None |
| **microSD** | None |

Built for current boards (V1.1+). V1.0 boards wire the radio's NSS to GPIO0
instead of 8 (wadamesh `[env:crowpanel_50_companion_radio_touch]`,
camillia-mt `CROWPANEL_50_HW_V10`); they need `-D P_LORA_NSS=0
-DCROWPANEL_50_HW_V10=1`.

## Sources

- LilyGo T-Deck — <https://wiki.lilygo.cc/products/t-deck-series/t-deck/>
- Pin map and bring-up — camillia-mt's `src/hal/hw_tdeck.h` and wadamesh's
  T-Deck variant, both running on this hardware.
- ThinkNode M9, Mesh Deck, CrowPanel 3.5″ and 5″ — camillia-mt's
  `src/hal/hw_m9.h`, `hw_mesh_deck.h`, `hw_crowpanel_35.h` and
  `hw_crowpanel_50.h`, and wadamesh's `thinknode_m9`, `attaky_mesh_series`,
  `crowpanel_35` and `crowpanel_50` variants.
