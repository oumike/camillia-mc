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

## Sources

- LilyGo T-Deck — <https://wiki.lilygo.cc/products/t-deck-series/t-deck/>
- Pin map and bring-up — camillia-mt's `src/hal/hw_tdeck.h` and wadamesh's
  T-Deck variant, both running on this hardware.
- Pager and Heltec pin maps and bring-up — camillia-mt's `src/hal/hw_*.h`
  and wadamesh's `lilygo_tlora_pager` and `heltec_v4` variants.
