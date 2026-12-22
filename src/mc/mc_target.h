// SPDX-License-Identifier: GPL-3.0-or-later
// Board and radio bring-up for meshcomod. Adapted from wadamesh
// variants/lilygo_tdeck/target.{h,cpp} and TDeckBoard.* (GPL-3.0,
// ALLFATHER-BV/wadamesh).
#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <helpers/radiolib/CustomSX1262Wrapper.h>
#if defined(USE_LR2021)
#include <helpers/radiolib/CustomLR2021Wrapper.h>
#endif
#if defined(DEVICE_TANMATSU)
#include "mc/mc_tanmatsu_radio.h"
#endif
#include <helpers/ESP32Board.h>
#include "mc/mc_tables.h"
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/SensorManager.h>
#include <SPI.h>

#if defined(DEVICE_TDISPLAY_P4)
// LilyGO T-Display P4: the SX1262 or LR2021 on its own SPI bus, RESET and
// DIO1 on the XL9535 expander (wadamesh variants/tdisplay_p4/target.cpp).
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "LilyGo T-Display P4"; }
};

// DIO1 only reaches the expander, so no interrupt ever reports TX done; with
// MESH_RADIO_DIO1_POLLED meshcomod polls RX done, and these poll TX done the
// same way, from the chip's IRQ status over SPI.
class McP4SX1262Wrapper : public CustomSX1262Wrapper {
 public:
  McP4SX1262Wrapper(CustomSX1262& radio, mesh::MainBoard& board) : CustomSX1262Wrapper(radio, board) {}
  bool isSendComplete() override;
};
#if defined(USE_LR2021)
// pollRxDone() and the boosted-gain bookkeeping from wadamesh
// variants/tdisplay_p4/target.h (TDisplayP4LR2021Wrapper).
class McP4LR2021Wrapper : public CustomLR2021Wrapper {
 public:
  McP4LR2021Wrapper(CustomLR2021& radio, mesh::MainBoard& board) : CustomLR2021Wrapper(radio, board) {}
  bool pollRxDone() override;
  bool isSendComplete() override;
  bool setRxBoostedGainMode(bool enabled) override;
  bool getRxBoostedGainMode() const override { return rx_boosted_; }

 private:
#if defined(LR2021_RX_BOOSTED_GAIN) && LR2021_RX_BOOSTED_GAIN
  bool rx_boosted_ = true;
#else
  bool rx_boosted_ = false;
#endif
};
#endif
#elif defined(DEVICE_TANMATSU)
// Nicolai Electronics Tanmatsu: the SX1262 belongs to the ESP32-C6 and is
// reached over the ESP-Hosted link (mc_tanmatsu_radio.h).
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "Nicolai Electronics Tanmatsu"; }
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
// On the T-Display P4 the radio has its own bus; on the Tanmatsu, which has
// no radio SPI bus, nullptr.
SPIClass* mcRadioSPI();

// Powers the peripherals, starts the RTC and the radio. False if the radio failed.
bool mcTargetInit();
mesh::LocalIdentity mcNewIdentity();
