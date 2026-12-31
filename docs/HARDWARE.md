# Hardware Targets

Every shipping PlatformIO environment is listed in
[`RELEASE_ENVS`](../RELEASE_ENVS). Each board's pin map is its
`src/hal/hw_<board>.h`, adapted from camillia-mt; the radio wiring MeshCore
uses is the env's `P_LORA_*` / `SX126X_*` / `LR11X0_*` flags in
[`platformio.ini`](../platformio.ini), taken from the wadamesh env named in
each section, and the board arm in
[`src/mc/mc_target.cpp`](../src/mc/mc_target.cpp). Boards listed have been
tested on hardware unless their section says otherwise. Source for others, not built or released, is
still under `src/hal/` and `linux/`.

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

## Seeed Wio Tracker L2 (`wio-tracker-l2`)

Verified on hardware. The values below come from camillia-mt, and the radio
wiring from wadamesh.

| Spec | Wio Tracker L2 |
| --- | --- |
| **Build env** | `wio-tracker-l2` (`espressif32@7.0.1`, Arduino 2.0.17, LovyanGFX 1.2.27) |
| **MCU** | ESP32-S3, 8 MB octal PSRAM |
| **Flash** | 16 MB; [`partitions_16mb_wio.csv`](../partitions_16mb_wio.csv): two 6 MB app slots, nvs, coredump and a 3.8 MB LittleFS partition for `/cmc/` |
| **Display** | NV3031B, 240×320 panel run as 320×240 landscape by default (portrait and both 180° turns are a setting), QSPI on SPI3 (SCK 42, IO0–3 41/40/39/38, CS 46); LP5814 backlight driver on I²C |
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

**Not yet tested on hardware with this firmware**, with any of its LoRa modules.

| Spec | Mesh Deck 1.0 |
| --- | --- |
| **Build env** | `mesh-deck` (`espressif32@7.0.1`, `esp32-s3-devkitc-1`) |
| **MCU** | ESP32-S3 N16R8, 16 MB flash, 8 MB octal PSRAM |
| **Display** | 2.4″ ST7789, 240×320, SPI3 (SCK 11, MOSI 13, CS 45, DC 12), backlight on 14 |
| **LoRa radio** | SX1262, own SPI (SCK 5, MISO 7, MOSI 6, NSS 8, DIO1 21, RST 9, BUSY 16), DIO2 RF switch, crystal (no TCXO) |
| **GNSS** | UART (host RX 17, TX 18, 9600 baud) |
| **Input** | FT6636 touch, optional keyboard module, front d-pad and shoulder buttons on AW9523 expanders, all on I²C SDA 2 / SCL 1; BOOT button on GPIO38 |
| **Battery sensing** | MAX17048 fuel gauge (0x36) |
| **microSD, sound, vibration** | Only with a LoRa Pager |

The touch controller's reset is expander 0x59 P13, released before the panel
starts. Console is UART0 through a USB-UART bridge; after flashing, power-cycle
the board (`board_upload.after_reset = no_reset`). Radio wiring from wadamesh
`[env:attaky_mesh_series_companion_radio_touch]`.

### LoRa Pager and LoRa Pager 1W

These replace the stock LoRa Junior module and run the same image.

| Spec | LoRa Pager | LoRa Pager 1W |
| --- | --- | --- |
| **LoRa radio** | EByte E22-900M22S (SX1262), 22 dBm | EByte E22-900M30S (SX1262 and amplifier), 30 dBm |
| **Radio wiring** | As above, plus a 1.8 V TCXO on DIO3 and RXEN on IO15 (high to receive); TXEN on DIO2 | Same |
| **microSD** | On the radio's SPI bus, CS IO39 | Same |
| **Buzzer** | Passive, IO40 | Same |
| **Vibration motor** | Expander 0x59 P14, high = on | Same |

At boot the firmware starts the radio with the Pager's TCXO voltage. If the
TCXO runs, a Pager is fitted; if not, it is a Junior, and the Pager's pins are
left alone. The two Pagers look the same to the firmware, so **LoRa module** in
Settings says which it is. The 1W's amplifier is taken as +8 dB
(`MESH_DECK_PAGER_1W_GAIN_DB`), an estimate that has not been measured.

The card shares MISO with the radio. A card that does not release it stops the
radio from answering, and a message at boot says to remove it.

Pager wiring from camillia-mt's `src/hal/hw_mesh_deck.h`; the TCXO, RXEN, card,
buzzer and motor agree with wadamesh
`[env:attaky_mesh_series_v19_companion_radio_touch]`.

## Elecrow CrowPanel Advance 3.5″ (`crowpanel-35`)

| Spec | CrowPanel Advance 3.5″ |
| --- | --- |
| **Build env** | `crowpanel-35` (`espressif32@7.0.1`, `esp32-s3-devkitc-1`) |
| **MCU** | ESP32-S3, 16 MB flash, 8 MB octal PSRAM |
| **Display** | 3.5″ ILI9488, 480×320 landscape by default (portrait and both 180° turns are a setting), SPI3 (SCK 42, MOSI 39, CS 40, DC 41), backlight on 38 |
| **LoRa radio** | SX1262 module in the expansion slot, SPI (SCK 10, MISO 9, MOSI 3, NSS 0, DIO1 1, RST 2, BUSY 46), DIO2 RF switch, 3.3 V TCXO; GPIO45 low routes the slot to LoRa |
| **GNSS** | Optional module on the UART1 connector (RX 18, TX 17, 9600 baud) |
| **Input** | GT911 touch (0x5D, SDA 15 / SCL 16, INT 47, RST 48); no keyboard |
| **Audio** | Not used |
| **Battery sensing** | None |
| **microSD** | Software SPI (SCK 5, MISO 4, MOSI 6, CS 7); internal LittleFS without a card. The choice is made at boot |

Not tested on hardware with this firmware yet. Pins:
[`src/hal/hw_crowpanel_35.h`](../src/hal/hw_crowpanel_35.h).

## LilyGo T-Deck Pro V1.1 (`tdeck-pro`)

| Spec | T-Deck Pro |
| --- | --- |
| **Build env** | `tdeck-pro` (`espressif32@7.0.1`, Arduino 2.0.17) |
| **MCU** | ESP32-S3, 16 MB flash, quad PSRAM (`qio_qspi`) |
| **Flash** | 16 MB; same [`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv) as the T-Deck |
| **Display** | 3.1″ 1-bit e-paper, 240×320 portrait, driven through GxEPD2 ([`src/hal/tdeck_pro_display.h`](../src/hal/tdeck_pro_display.h)); SPI (SCK 36, MISO 47, MOSI 33, CS 34, DC 35, RST 16, BUSY 37), frontlight on 45 |
| **LoRa radio** | SX1262 on the same SPI bus (CS 3, DIO1 5, RST 4, BUSY 6), DIO2 RF switch, 2.4 V TCXO on DIO3, up to 22 dBm; GPIO46 powers the module |
| **GNSS** | UART (RX 44, TX 43, 38 400 baud), enable on 39 |
| **Input** | TCA8418 keyboard (0x34, INT 15, backlight PWM on 42) and CST328 or CST3530 touch (0x1A, INT 12, RST 38) on SDA 13 / SCL 14; BOOT button on 0. No trackball |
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

Not tested on hardware with this firmware yet.

## LilyGo T-LoRa Pager (`tlora-pager-tft`)

| Spec | T-LoRa Pager |
| --- | --- |
| **Build env** | `tlora-pager-tft` (`espressif32@7.0.1`, `esp32-s3-devkitc-1`) |
| **MCU** | ESP32-S3, 16 MB flash, 8 MB quad PSRAM |
| **Flash** | [`partitions_16mb_fs.csv`](../partitions_16mb_fs.csv), as the T-Deck |
| **Display** | ST7796, 480×222 landscape, SPI (SCK 35, MISO 33, MOSI 34, CS 38, DC 37), backlight on 42; its reset is on the XL9555 |
| **LoRa radio** | SX1262 on the same SPI bus (CS 36, DIO1 14, RST 47, BUSY 48), DIO2 RF switch, 3.0 V TCXO. The LR1121 model is not supported |
| **GNSS** | UART1 (RX 4, TX 12, 38 400 baud) |
| **Input** | TCA8418 keyboard (0x34, INT 6, backlight 46) on SDA 3 / SCL 2; rotary wheel (A 40, B 41, press 7); BOOT button 0. No touch |
| **Expander** | XL9555 on the same I²C bus (0x20–0x27, scanned): power for the radio, GPS, keyboard, SD card and amplifier. Switched on before the display starts |
| **Audio** | ES8311 codec (0x18; BCK 11, WS 18, DOUT 45, DIN 17, MCLK 10) and speaker |
| **Battery sensing** | Over I²C (charger and fuel gauge); no ADC pin |
| **microSD** | CS 21 on the shared SPI bus |

The NFC reader, motion sensor, clock chip and vibration motor are not used. Pins:
[`src/hal/hw_tlora_pager.h`](../src/hal/hw_tlora_pager.h).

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
The antenna switch (a SKY13453 on the expander) is set to the saved choice, the
internal antenna by default, before the radio starts; **Settings → Radio &
Identity → Antenna** moves it. The choice is never exported.

The clip-on keyboard is found within a couple of seconds of being attached or
removed. Its NFC reader and its 2.4 GHz and sub-GHz radios are not used. The
panel is drawn at half resolution, doubled, and nothing is drawn in its rounded
bottom corners.

Not tested on hardware with this firmware yet.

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

## M5Stack CardputerZero + Cap LoRa-1262 (Linux)

A Linux handheld that runs Camillia as an app; see
[BUILD.md](BUILD.md#m5stack-cardputerzero-linux). Not yet run on the device.

| Spec | CardputerZero |
| --- | --- |
| **Build** | `linux/build.sh`; not a PlatformIO env |
| **Host** | Raspberry Pi CM0 (4× Cortex-A53, 512 MB), Debian 13 arm64 |
| **LoRa radio** | SX1262 on the Cap: `/dev/spidev0.1`, DIO1 GPIO23, RST GPIO26, BUSY GPIO22 |
| **GNSS** | The Cap's L76K on `/dev/serial0` at 115200 |
| **Display** | ST7789 320×170, through the Linux framebuffer |
| **Input** | TCA8418 keyboard as a Linux input device |
| **Wi-Fi, volume, brightness, clock** | The system's; Camillia has no settings for them |
| **Web config** | Port 18765 |

Pins: [`src/hal/hw_cardputer_zero.h`](../src/hal/hw_cardputer_zero.h).

## Sources

- LilyGo T-Deck — <https://wiki.lilygo.cc/products/t-deck-series/t-deck/>
- Pin map and bring-up — camillia-mt's `src/hal/hw_tdeck.h` and wadamesh's
  T-Deck variant, both running on this hardware.
- Wio Tracker L2 — camillia-mt's `src/hal/hw_wio_tracker_l2.h` and board
  bring-up, and wadamesh's Wio Tracker L2 radio wiring.
- ThinkNode M9 — camillia-mt's `src/hal/hw_m9.h` and wadamesh's `thinknode_m9`
  variant.
- Mesh Deck and LoRa Pagers — camillia-mt's `src/hal/hw_mesh_deck.h` and
  wadamesh's `attaky_mesh_series` variants.
- CrowPanel 3.5″ — camillia-mt's `src/hal/hw_crowpanel_35.h` and wadamesh's
  `crowpanel_35` variant.
- LilyGo T-Deck Pro — <https://github.com/Xinyuan-LilyGO/T-Deck-Pro>; pin map,
  e-paper and input drivers — camillia-mt's `src/hal/hw_tdeck_pro.h`,
  `tdeck_pro_display.h` and `[env:tdeck-pro]`; radio wiring and power sequencing
  — wadamesh's `variants/lilygo_tdeck_pro/`.
- T-LoRa Pager — camillia-mt's `src/hal/hw_tlora_pager.h` and wadamesh's
  `lilygo_tlora_pager` variant.
- CardputerZero — camillia-mt's `linux/` and `src/hal/hw_cardputer_zero.h`.
- LilyGO T-Display P4 — camillia-mt's `src/hal/hw_tdisplay_p4.h` (from
  Xinyuan-LilyGO/lilygo_device_driver `t_display_p4_config.h`) and wadamesh's
  `variants/tdisplay_p4` (radio).
- Tanmatsu — camillia-mt's `src/hal/hw_tanmatsu.h` and `tanmatsu_*`, and
  wadamesh's `variants/tanmatsu`.
