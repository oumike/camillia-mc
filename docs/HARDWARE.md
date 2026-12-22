# Hardware Targets

Every shipping PlatformIO environment is listed in
[`RELEASE_ENVS`](../RELEASE_ENVS). The ESP32-P4 boards build but have not been
tested on hardware yet.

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
- LilyGO T-Display P4 — camillia-mt's `src/hal/hw_tdisplay_p4.h` (from
  Xinyuan-LilyGO/lilygo_device_driver `t_display_p4_config.h`) and wadamesh's
  `variants/tdisplay_p4` (radio).
- Tanmatsu — camillia-mt's `src/hal/hw_tanmatsu.h` and `tanmatsu_*`, and
  wadamesh's `variants/tanmatsu`.
