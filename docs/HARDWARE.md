# Hardware Targets

Every shipping PlatformIO environment is listed in
[`RELEASE_ENVS`](../RELEASE_ENVS). Each board's pin map is its
`src/hal/hw_<board>.h`, adapted from camillia-mt; the radio wiring MeshCore
uses is the env's `P_LORA_*` / `SX126X_*` / `LR11X0_*` flags in
[`platformio.ini`](../platformio.ini), taken from the wadamesh env named in
each section, and the board arm in
[`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp). The ESP32-P4 boards build
but have not been tested on hardware yet.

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

## LilyGo T-Deck Pro V1.1 (`tdeck-pro`)

| Spec | T-Deck Pro |
| --- | --- |
| **Build env** | `tdeck-pro` (`espressif32@7.0.1`, Arduino 2.0.17) |
| **MCU** | ESP32-S3, 16 MB flash, quad PSRAM (`qio_qspi`) |
| **Flash** | 16 MB; same [`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv) as the T-Deck |
| **Display** | 3.1″ 1-bit e-paper, 240×320 portrait, driven through GxEPD2 ([`src/hal/tdeck_pro_display.h`](../src/hal/tdeck_pro_display.h)); SPI (SCK 36, MISO 47, MOSI 33, CS 34, DC 35, RST 16, BUSY 37), frontlight on 45 |
| **LoRa radio** | SX1262 on the same SPI bus (CS 3, DIO1 5, RST 4, BUSY 6), DIO2 RF switch, 2.4 V TCXO on DIO3, up to 22 dBm; GPIO46 powers the module |
| **GNSS** | UART (RX 44, TX 43, 38 400 baud), enable on 39 |
| **Input** | TCA8418 keyboard (0x34, INT 15, backlight PWM on 42) and CST328 touch (0x1A, INT 12, RST 38) on SDA 13 / SCL 14; BOOT button on 0. No trackball |
| **Battery sensing** | BQ25896 charger (0x6B) over I²C |
| **microSD** | Yes, CS 48 on the shared SPI bus |

The e-paper, SD card and radio share one SPI bus, serviced from the Arduino
loop task. The panel holds its image at zero power, so the Pro has no lock
screen: the screen-off gesture (hold BOOT, or hold Space outside a text field)
puts the panel to sleep showing the clock overlay, which is repainted once a
minute or when unread messages change. Keys and touch do not wake it; BOOT or a
held Space does. Alt+B toggles the keyboard light.

Only the V1.1 pinout is supported (TFT_RST 16, frontlight 45, TOUCH_RST 38).
The pin map and feature flags are in
[`src/hal/hw_tdeck_pro.h`](../src/hal/hw_tdeck_pro.h); the radio wiring is in
[`platformio.ini`](../platformio.ini) and
[`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp).

## Seeed Wio Tracker L2 (`wio-tracker-l2`)

**New and untested on hardware.** It builds, but no Wio Tracker L2 has run this
firmware yet. Every value below is copied from camillia-mt, which runs on this
board, and the radio wiring from wadamesh. None of it was measured here.

| Spec | Wio Tracker L2 |
| --- | --- |
| **Build env** | `wio-tracker-l2` (`espressif32@7.0.1`, Arduino 2.0.17, LovyanGFX 1.2.27) |
| **MCU** | ESP32-S3, 8 MB octal PSRAM |
| **Flash** | 16 MB; [`partitions_16mb_wio.csv`](../partitions_16mb_wio.csv): two 6 MB app slots, nvs, coredump and a 3.8 MB LittleFS partition for `/cmc/` |
| **Display** | NV3031B, 240×320 panel run as 320×240 landscape, QSPI on SPI3 (SCK 42, IO0–3 41/40/39/38, CS 46); LP5814 backlight driver on I²C |
| **LoRa radio** | SX1262 on its own SPI bus (SCK 4, MISO 5, MOSI 6, NSS 21, DIO1 9, RST 7, BUSY 8), DIO2 RF switch, 1.8 V TCXO on DIO3, up to 22 dBm |
| **GNSS** | UART (RX 18, TX 17, 9600 baud); power and reset on the I/O expander |
| **Input** | GT911 capacitive touch (0x5D) on SDA 47 / SCL 48; no keyboard. GPIO0 is the user button |
| **I/O expander** | PCA9555-compatible at 0x21 (INT 45): powers the LCD, touch, SD, GNSS and audio rails |
| **Audio** | ES8311 codec (0x18) over I²S, with a speaker amplifier on the expander |
| **Battery sensing** | ADS1115 ADC on the shared I²C bus |
| **microSD** | SD_MMC |

Bring-up order follows camillia-mt: the expander first, then the LP5814
backlight, then GT911, and `Wire` is restarted after GT911. The radio has its
own `SPIClass(FSPI)` rather than the global `SPI`, and runs on the Arduino loop
task with the UI.

The full pin map and feature flags are in
[`src/hal/hw_wio_tracker_l2.h`](../src/hal/hw_wio_tracker_l2.h); MeshCore's
radio wiring is in [`platformio.ini`](../platformio.ini) (`P_LORA_*`,
`SX126X_*`) and [`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp).

Untested: everything on hardware, including the radio, touch, the display,
audio, battery readings, GPS, the SD card, the wake button and OTA.

## LilyGo T-LoRa Pager (`tlora-pager-tft`)

| Spec | T-LoRa Pager |
| --- | --- |
| **Build env** | `tlora-pager-tft` (`espressif32@7.0.1`) |
| **MCU** | ESP32-S3, 16 MB flash, quad PSRAM |
| **Flash** | [`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv), as the T-Deck |
| **Display** | 4.6″ ST7796, 480×222 landscape, on SPI (SCK 35, MISO 33, MOSI 34, CS 38, DC 37), backlight on 42 |
| **LoRa radio** | SX1262 on the same SPI bus (CS 36, DIO1 14, RST 47, BUSY 48), DIO2 RF switch, 3.0 V TCXO on DIO3. Its power rail is switched by the XL9555 expander and armed before the radio starts. The LR1121 variant of the board is not supported |
| **GNSS** | L76K on UART1 (RX 4, TX 12, 38 400 baud), rail on the XL9555 |
| **Input** | TCA8418 keyboard (0x34, INT 6, backlight 46) on SDA 3 / SCL 2; rotary wheel (A 40, B 41, press 7); BOOT button 0. No touch |
| **Expander** | XL9555 on the same I²C bus (0x20–0x27, scanned): radio, GPS, SD and audio rails |
| **Audio** | ES8311 codec (0x18; BCK 11, WS 18, DOUT 45, DIN 17, MCLK 10) via arduino-audio-driver |
| **Battery sensing** | BQ25896 charger over I²C; no ADC pin |
| **microSD** | CS 21 on the shared SPI bus; power and detect through the XL9555 |

Pins from camillia-mt's [`src/hal/hw_tlora_pager.h`](../src/hal/hw_tlora_pager.h);
radio wiring from wadamesh's `variants/lilygo_tlora_pager` and its
`tlora_pager_sx1262_companion_radio_touch` env.

## Heltec WiFi LoRa 32 V4 + TFT expansion (`heltec-v4`)

| Spec | Heltec V4 |
| --- | --- |
| **Build env** | `heltec-v4` (`espressif32@7.0.1`) |
| **MCU** | ESP32-S3, 16 MB flash, quad PSRAM |
| **Flash** | [`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv); LittleFS is the only storage |
| **Display** | 2.8″ ST7789, 320×240 landscape, write-only SPI (SCK 17, MOSI 33, CS 15, DC 16, RST 18), backlight 21; powered from Vext (36) |
| **Touch** | CHSC6X (0x2E) on Wire1, SDA 47 / SCL 48, RST 44, polled |
| **LoRa radio** | SX1262 on its own SPI (SCK 9, MISO 11, MOSI 10, CS 8, DIO1 14, RST 12, BUSY 13), DIO2 RF switch, 1.8 V TCXO. Front end auto-detected: GC1109 (power 7, enable 2, TX 46) or KCT8103L (V4.3; CSD 2, CTX 5). Defaults to 10 dBm, as wadamesh, since the front end adds gain |
| **GNSS** | UART (RX 39, TX 38, 38 400 baud), enable 34 active low |
| **Input** | Touch; BOOT button 0 is the action button, GPIO35 the screen key |
| **Audio** | Passive buzzer on 6 |
| **Battery sensing** | ADC on 1, divider enable 37 |
| **Sensors** | I²C SDA 4 / SCL 3 |
| **microSD** | None |

## Heltec V4-R8 + Expansion Kit V2 (`heltec-r8`)

The V4 build plus `DEVICE_HELTEC_R8`, which selects
[`src/hal/hw_heltec_r8.h`](../src/hal/hw_heltec_r8.h). Differences from the V4:

| Spec | Heltec V4-R8 |
| --- | --- |
| **PSRAM** | Octal, so GPIO35–37 are taken and there is no screen key |
| **Display** | ST7789 on SCK 16, MOSI 15, MISO 45, CS 47, DC 48, RST 21 (shared with touch reset), backlight 44; Vext on 40 |
| **Touch** | CHSC6X on Wire, SDA 17 / SCL 18 (the sensor bus), INT 43 |
| **GNSS** | UART (RX 39, TX 38, 9600 baud), enable 42 |
| **Audio** | Passive buzzer on 4 |
| **microSD** | CS 3, on the display's SPI bus |
| **Flash** | Keeps the LittleFS table (camillia-mt uses `partitions_16mb.csv`): MeshCore's identity and contacts live on LittleFS |

The radio and front-end pins are the V4's, as wadamesh's
`heltec_v4_r8_tft_companion_radio_usb_tcp_touch` env inherits them. Which
pin the R8's front end really uses for TX enable is unconfirmed on hardware
(wadamesh `variants/heltec_v4/R8_AUDIT.md`).

Heltec pins from camillia-mt's [`src/hal/hw_heltec_v4.h`](../src/hal/hw_heltec_v4.h)
and `hw_heltec_r8.h`; radio and front-end wiring from wadamesh's
`variants/heltec_v4` (`target.cpp`, `LoRaFEMControl.cpp`) and its
`heltec_v4_tft_companion_radio_usb_tcp_touch` env.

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

## LilyGo T-Display P4 AMOLED (`p4-amoled-sx1262`, `p4-amoled-lr2021`)

| Spec | T-Display P4 V1.0 (ECO2), 4.1″ AMOLED |
| --- | --- |
| **Build env** | `p4-amoled-sx1262` and `p4-amoled-lr2021` (pioarduino 55.03.312-1, Arduino 3.3.x, own core dir: see [BUILD.md](BUILD.md)) |
| **MCU** | ESP32-P4, with an ESP32-C6 providing Wi-Fi over ESP-Hosted |
| **Flash** | 16 MB; [`partitions_16mb_p4.csv`](../partitions_16mb_p4.csv): two 6 MB app slots, LittleFS |
| **Display** | RM69A10 MIPI-DSI AMOLED, 568×1232 panel |
| **Touch** | I²C at 0x5D on SDA 7 / SCL 8, polled |
| **Expander** | XL9535 at 0x20 (INT 5): 3.3 V rail, antenna select, screen/touch/radio reset, radio DIO1, audio and SD power, GPS wake |
| **LoRa radio** | SX1262 (1.6 V TCXO) or LR2021 (3.3 V TCXO, IRQ on its DIO11) on SPI (SCLK 2, MISO 4, MOSI 3, NSS 24, BUSY 6); RESET and DIO1 on the expander, so the IRQ status is polled over SPI |
| **GNSS** | UART (RX 22, TX 23, 9600 baud), wake on the expander |
| **Audio** | Codec at 0x18 (I²S MCLK 13, BCK 12, WS 9, DOUT 10, DIN 11), power on the expander; AW86224 vibration motor |
| **Battery** | BQ27220 fuel gauge at 0x55 |
| **microSD** | SD_MMC |
| **Button** | GPIO35, active low: the wake button |

No Bluetooth: the BLE companion is off (`MC_BLE_COMPANION=0`). The C6 must run
ESP-Hosted v2.12.13 for Wi-Fi (web config, OTA); see [BUILD.md](BUILD.md).
The antenna switch is set to the internal antenna at boot.

Pins: [`src/hal/hw_tdisplay_p4.h`](../src/hal/hw_tdisplay_p4.h) (from
camillia-mt) and, for the radio, [`platformio.ini`](../platformio.ini) and
[`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp) (from wadamesh's
`variants/tdisplay_p4`).

## Nicolai Electronics Tanmatsu (`tanmatsu`)

| Spec | Tanmatsu |
| --- | --- |
| **Build env** | `tanmatsu` (pioarduino 55.03.312-1, own core dir) |
| **MCU** | ESP32-P4, with an ESP32-C6 running the vendor's radio firmware |
| **Flash** | 16 MB; [`partitions_16mb_p4.csv`](../partitions_16mb_p4.csv) |
| **Display** | ST7701 MIPI-DSI, 480×800 panel |
| **Input** | Keyboard on the coprocessor (I²C 0x5F, INT 1) on SDA 9 / SCL 10; no touch |
| **LoRa radio** | SX1262 owned by the C6, driven by RPC over the ESP-Hosted link (TX power capped at 20 dBm) |
| **Audio** | Codec at 0x08 (I²S MCLK 30, BCK 29, WS 31, DOUT 28) |
| **Battery** | Cell voltage read through the coprocessor |
| **GNSS** | None |

No Bluetooth companion (`MC_BLE_COMPANION=0`). Transmit blocks the loop until
the C6 acknowledges. The C6's firmware is the vendor's; never flash ESP-Hosted
onto it.

Pins: [`src/hal/hw_tanmatsu.h`](../src/hal/hw_tanmatsu.h) and
[`src/hal/tanmatsu_lora.cpp`](../src/hal/tanmatsu_lora.cpp) (from camillia-mt);
the MeshCore radio follows wadamesh's `variants/tanmatsu/TanmatsuLoraRadio.*`.

## Sources

- LilyGo T-Deck — <https://wiki.lilygo.cc/products/t-deck-series/t-deck/>
- Pin map and bring-up — camillia-mt's `src/hal/hw_tdeck.h` and wadamesh's
  T-Deck variant, both running on this hardware.
- LilyGo T-Deck Pro — <https://github.com/Xinyuan-LilyGO/T-Deck-Pro>
- T-Deck Pro pin map, e-paper and input drivers — camillia-mt's
  `src/hal/hw_tdeck_pro.h`, `tdeck_pro_display.h` and `[env:tdeck-pro]`; radio
  wiring and power sequencing — wadamesh's `variants/lilygo_tdeck_pro/`
  (`TDeckProBoard.cpp`, `target.cpp`, `platformio.ini`).
- Wio Tracker L2 — camillia-mt's `src/hal/hw_wio_tracker_l2.h` and board
  bring-up, and wadamesh's Wio Tracker L2 radio wiring.
- Pager and Heltec pin maps and bring-up — camillia-mt's `src/hal/hw_*.h`
  and wadamesh's `lilygo_tlora_pager` and `heltec_v4` variants.
- ThinkNode M9, Mesh Deck, CrowPanel 3.5″ and 5″ — camillia-mt's
  `src/hal/hw_m9.h`, `hw_mesh_deck.h`, `hw_crowpanel_35.h` and
  `hw_crowpanel_50.h`, and wadamesh's `thinknode_m9`, `attaky_mesh_series`,
  `crowpanel_35` and `crowpanel_50` variants.
- LilyGO T-Display P4 — camillia-mt's `src/hal/hw_tdisplay_p4.h` (from
  Xinyuan-LilyGO/lilygo_device_driver `t_display_p4_config.h`) and wadamesh's
  `variants/tdisplay_p4` (radio).
- Tanmatsu — camillia-mt's `src/hal/hw_tanmatsu.h` and `tanmatsu_*`, and
  wadamesh's `variants/tanmatsu`.
