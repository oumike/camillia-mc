// SPDX-License-Identifier: GPL-3.0-or-later
// Board and radio bring-up for meshcomod. Adapted from wadamesh
// variants/<board>/target.{h,cpp} and the board classes there (GPL-3.0,
// ALLFATHER-BV/wadamesh); each board's arm in mc_target.cpp cites its source.
#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#if defined(USE_LR1110)
#include <helpers/radiolib/CustomLR1110Wrapper.h>
#if defined(DEVICE_M9)
#include "mc/mc_m9_lr1110.h"
#endif
#else
#include <helpers/radiolib/CustomSX1262Wrapper.h>
#endif
#include <helpers/ESP32Board.h>
#include "mc/mc_tables.h"
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/SensorManager.h>
#include <SPI.h>

class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
#if defined(DEVICE_M9)
  const char* getManufacturerName() const override { return "Elecrow ThinkNode M9"; }
#elif defined(DEVICE_MESH_DECK)
  const char* getManufacturerName() const override { return "Attaky Mesh Deck"; }
#elif defined(DEVICE_CROWPANEL_50)
  const char* getManufacturerName() const override { return "Elecrow CrowPanel Advance 5.0"; }
#elif defined(DEVICE_CROWPANEL_35)
  const char* getManufacturerName() const override { return "Elecrow CrowPanel Advance 3.5"; }
#else
  const char* getManufacturerName() const override { return "LilyGo T-Deck"; }
#endif
};

extern McBoard board;
extern RADIO_CLASS radio;
extern WRAPPER_CLASS radio_driver;
extern ESP32RTCClock rtc_clock;
extern StdRNG fast_rng;
extern McTables tables;
// No sensors yet; meshcomod's ESP32Board asks it for a GPS to stop before sleep.
extern SensorManager sensors;

// The radio's SPI bus: the global Arduino SPI on every board. On the T-Deck
// (SCLK40/MISO38/MOSI41) and the M9 (SCLK40/MISO38/MOSI47) it is shared with
// the TFT and SD card; elsewhere the radio has it to itself.
SPIClass* mcRadioSPI();

// Powers the peripherals, starts the RTC and the radio. False if the radio failed.
bool mcTargetInit();
mesh::LocalIdentity mcNewIdentity();
