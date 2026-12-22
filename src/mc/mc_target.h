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

#if defined(DEVICE_TLORA_PAGER_TFT)
// LilyGo T-LoRa Pager: the SX1262 shares SPI with the TFT and SD card, and its
// power rail is on the XL9555 expander (camillia-mt mesh_radio.cpp); the
// battery comes from the BQ27220 gauge (battery_util.cpp).
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "LilyGo T-LoRa Pager"; }
};
#elif defined(DEVICE_HELTEC_V4_EXPANSION)
// Heltec WiFi LoRa 32 V4 (and V4-R8) with the TFT expansion: the SX1262 sits
// behind a front-end module switched around each transmit, and the peripherals
// hang off the Vext rail (wadamesh variants/heltec_v4/HeltecV4Board.*).
#include "mc/heltec_fem.h"
class McBoard : public ESP32Board {
 public:
  LoRaFEMControl fem;
  void begin();
  uint16_t getBattMilliVolts() override;
  void onBeforeTransmit() override;
  void onAfterTransmit() override;
  const char* getManufacturerName() const override;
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
// On the Pager it is SCLK35/MISO33/MOSI34, also shared with the TFT and SD card;
// on the Heltec V4 the radio has SCLK9/MISO11/MOSI10 to itself.
SPIClass* mcRadioSPI();

// Powers the peripherals, starts the RTC and the radio. False if the radio failed.
bool mcTargetInit();
mesh::LocalIdentity mcNewIdentity();
