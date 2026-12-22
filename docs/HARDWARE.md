# Hardware Targets

Camillia for Meshcore ships two boards today. Every shipping PlatformIO
environment is listed in [`RELEASE_ENVS`](../RELEASE_ENVS).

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

## Sources

- LilyGo T-Deck — <https://wiki.lilygo.cc/products/t-deck-series/t-deck/>
- Pin map and bring-up — camillia-mt's `src/hal/hw_tdeck.h` and wadamesh's
  T-Deck variant, both running on this hardware.
- Wio Tracker L2 — camillia-mt's `src/hal/hw_wio_tracker_l2.h` and board
  bring-up, and wadamesh's Wio Tracker L2 radio wiring.
