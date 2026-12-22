// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh variants/lilygo_tdeck/target.cpp and TDeckBoard.cpp
// (GPL-3.0, ALLFATHER-BV/wadamesh).
#include <Arduino.h>
#include "mc_target.h"

McBoard board;

#if defined(DEVICE_CARDPUTER_ZERO)
#include <sys/time.h>
#include <time.h>
#include "config.h"
#include "battery_util.h"
#include "app/czero_app.h"
#include "hal/linux_board.h"
#include "hal/linux_hal.h"

// Pins and devices from hw_cardputer_zero.h (camillia-mt linux/hal, verified
// there on hardware). CS is the kernel's (spidev0.1), so the Module has none.
static LinuxHal s_hal(LINUX_LORA_SPI_DEV, LINUX_GPIO_CHIP);
RADIO_CLASS radio = new Module(&s_hal, RADIOLIB_NC, LORA_DIO1, LORA_RST, LORA_BUSY);
WRAPPER_CLASS radio_driver(radio, board);
McRTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return nullptr; }

uint16_t McBoard::getBattMilliVolts() {
  // The BQ27220 gauge through the kernel (battery_util.cpp); 0 when unknown.
  const float v = batteryReadVoltage();
  return v > 0 ? (uint16_t)(v * 1000.0f) : 0;
}

void McBoard::reboot() { czeroRestart(); }

uint32_t McRTCClock::getCurrentTime() { return (uint32_t)((int64_t)time(nullptr) + offset_); }

void McRTCClock::setCurrentTime(uint32_t t) {
  struct timeval tv = {(time_t)t, 0};
  if (settimeofday(&tv, nullptr) == 0) {
    offset_ = 0;
    return;
  }
  offset_ = (int64_t)t - (int64_t)time(nullptr);
}

bool mcTargetInit() {
  // 5 V to the cap and its RF switch armed before the SX1262 is touched, as
  // camillia-mt's MeshRadio::init does for DEVICE_CARDPUTER_ZERO.
  if (!linuxCapPowerOn() || !linuxCapArmRfSwitch()) {
    Serial.println("[radio] CardputerZero cap bring-up failed");
    return false;
  }
  // Fails when another program (camillia, the stock LoRa apps) holds the lines.
  if (!s_hal.claimRadioLines(LORA_RST, LORA_DIO1, LORA_BUSY)) {
    Serial.println("[radio] CardputerZero GPIO unavailable; is another LoRa app running?");
    return false;
  }
  return radio.std_init(nullptr);
}

#elif defined(DEVICE_WIO_TRACKER_L2)
#include "battery_util.h"

// The radio has FSPI to itself (wadamesh variants/wio_tracker_l2/target.cpp);
// the display is on the other host.
static SPIClass radioSpi(FSPI);
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, radioSpi);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &radioSpi; }

void McBoard::begin() {
  ESP32Board::begin();
}

uint16_t McBoard::getBattMilliVolts() {
  const float v = batteryReadVoltage();
  return v > 0.0f ? (uint16_t)(v * 1000.0f) : 0;
}

bool mcTargetInit() {
  board.begin();
  if (time(nullptr) < RTC_TIME_MIN) rtc_clock.begin();
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
  radioSpi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  return radio.std_init(&radioSpi);
}

#else

// The global Arduino SPI object, as camillia-mt drives the radio: the TFT
// (LovyanGFX on SPI2_HOST), SD card and radio share SCLK40/MISO38/MOSI41, and
// all of them are serviced from the Arduino loop task. The T-Deck Pro does the
// same on SCLK36/MISO47/MOSI33 with its e-paper (wadamesh lilygo_tdeck_pro
// target.cpp).
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &SPI; }

#if defined(DEVICE_TDECK_PRO)
#include "battery_util.h"

// wadamesh variants/lilygo_tdeck_pro/TDeckProBoard.cpp begin().
void McBoard::begin() {
  ESP32Board::begin();
  pinMode(PIN_USER_BTN, INPUT_PULLUP);
  // Every chip select on the shared bus idle high (and the radio's reset
  // released) before GPIO46 powers the LoRa module.
  const uint8_t selects[] = { PIN_TFT_CS, P_LORA_NSS, P_LORA_RESET, PIN_SD_CS };
  for (uint8_t pin : selects) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  pinMode(PIN_PERF_POWERON, OUTPUT);
  digitalWrite(PIN_PERF_POWERON, HIGH);
  delay(10);
}

uint16_t McBoard::getBattMilliVolts() {
  // The BQ25896 over I2C, through battery_util.cpp (camillia-mt) so the UI and
  // the mesh share one reader of the charger; 0 when unknown.
  const float v = batteryReadVoltage();
  return v > 0.0f ? (uint16_t)(v * 1000.0f) : 0;
}
#else
void McBoard::begin() {
  ESP32Board::begin();
  pinMode(PIN_PERF_POWERON, OUTPUT);
  digitalWrite(PIN_PERF_POWERON, HIGH);
  pinMode(PIN_USER_BTN, INPUT);
  pinMode(P_LORA_MISO, INPUT_PULLUP);
}

uint16_t McBoard::getBattMilliVolts() {
  // GPIO4 sits behind a 2:1 divider; analogReadMilliVolts is eFuse-calibrated.
  analogReadResolution(12);
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(4);
  return (uint16_t)(2.037f * (sum / 8));
}
#endif  // DEVICE_TDECK_PRO

bool mcTargetInit() {
  board.begin();
  // The UI may already have set the clock (NTP, manual) before the radio comes
  // up; only seed it when nothing has.
  if (time(nullptr) < RTC_TIME_MIN) rtc_clock.begin();
  // Chip select idle high before the first reset talks to the chip.
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  return radio.std_init(&SPI);
}

#endif  // DEVICE_CARDPUTER_ZERO

mesh::LocalIdentity mcNewIdentity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
