# Hardware Targets

Every shipping PlatformIO environment is listed in [`RELEASE_ENVS`](../RELEASE_ENVS).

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

## Sources

- LilyGo T-Deck — <https://wiki.lilygo.cc/products/t-deck-series/t-deck/>
- Pin map and bring-up — camillia-mt's `src/hal/hw_tdeck.h` and wadamesh's
  T-Deck variant, both running on this hardware.
- LilyGo T-Deck Pro — <https://github.com/Xinyuan-LilyGO/T-Deck-Pro>
- T-Deck Pro pin map, e-paper and input drivers — camillia-mt's
  `src/hal/hw_tdeck_pro.h`, `tdeck_pro_display.h` and `[env:tdeck-pro]`; radio
  wiring and power sequencing — wadamesh's `variants/lilygo_tdeck_pro/`
  (`TDeckProBoard.cpp`, `target.cpp`, `platformio.ini`).
