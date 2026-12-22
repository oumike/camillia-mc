// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh variants/lilygo_tdeck/target.cpp and TDeckBoard.cpp
// (GPL-3.0, ALLFATHER-BV/wadamesh).
#include <Arduino.h>
#include "mc_target.h"

McBoard board;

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

mesh::LocalIdentity mcNewIdentity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
