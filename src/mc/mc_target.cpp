// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh variants/lilygo_tdeck/target.cpp and TDeckBoard.cpp
// (GPL-3.0, ALLFATHER-BV/wadamesh).
#include <Arduino.h>
#include "mc_target.h"

McBoard board;

// The global Arduino SPI object, as camillia-mt drives the radio: the TFT
// (LovyanGFX on SPI2_HOST), SD card and radio share SCLK40/MISO38/MOSI41, and
// all of them are serviced from the Arduino loop task.
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
SimpleMeshTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &SPI; }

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
