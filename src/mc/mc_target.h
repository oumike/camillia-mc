// SPDX-License-Identifier: GPL-3.0-or-later
// Board and radio bring-up for meshcomod. Adapted from wadamesh
// variants/lilygo_tdeck/target.{h,cpp} and TDeckBoard.* (GPL-3.0,
// ALLFATHER-BV/wadamesh).
#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <helpers/radiolib/CustomSX1262Wrapper.h>
#include <helpers/ESP32Board.h>
#include "mc/mc_tables.h"
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/SensorManager.h>
#include <SPI.h>

#if defined(DEVICE_TDECK_PRO)
// LilyGo T-Deck Pro V1.1, after wadamesh variants/lilygo_tdeck_pro/
// TDeckProBoard.* (GPL-3.0, ALLFATHER-BV/wadamesh). The SX1262 shares the
// global SPI bus (SCLK36/MISO47/MOSI33) with the e-paper and SD card.
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "LilyGo T-Deck Pro V1.1"; }
};
#else
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "LilyGo T-Deck"; }
};
#endif

extern McBoard board;
extern RADIO_CLASS radio;
extern WRAPPER_CLASS radio_driver;
extern ESP32RTCClock rtc_clock;
extern StdRNG fast_rng;
extern McTables tables;
// No sensors yet; meshcomod's ESP32Board asks it for a GPS to stop before sleep.
extern SensorManager sensors;

// The radio's SPI bus (SCLK40/MISO38/MOSI41), shared with the TFT and SD card.
// On the T-Deck Pro it is SCLK36/MISO47/MOSI33, shared with the e-paper and SD.
SPIClass* mcRadioSPI();

// Powers the peripherals, starts the RTC and the radio. False if the radio failed.
bool mcTargetInit();
mesh::LocalIdentity mcNewIdentity();
