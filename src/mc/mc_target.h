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
#if CMC_SIM_RADIO
#include "sim/sim_radio.h"   // linux/sim: a test build's radio
#endif
#endif
#if defined(USE_LR2021)
#include <helpers/radiolib/CustomLR2021Wrapper.h>
#endif
#if defined(DEVICE_TANMATSU)
#include "mc/mc_tanmatsu_radio.h"
#endif
#if !defined(DEVICE_CARDPUTER_ZERO)
#include <helpers/ESP32Board.h>
#endif
#include "mc/mc_tables.h"
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/SensorManager.h>
#include <SPI.h>

#if defined(DEVICE_CARDPUTER_ZERO)
// The CardputerZero (Linux): the SX1262 on the Cap LoRa-1262 through spidev
// and the GPIO character device (linux/hal, from camillia-mt). There is no
// ESP32Board underneath, so the board and clock are Linux ones.
class McBoard : public mesh::MainBoard {
 public:
  void begin() {}
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "M5Stack CardputerZero"; }
  void reboot() override;
  uint8_t getStartupReason() const override { return BD_STARTUP_NORMAL; }
};

// The OS keeps the clock. Setting it needs root, which the app does not have,
// so a time from the mesh or the phone app is kept as an offset instead.
class McRTCClock : public mesh::RTCClock {
  int64_t offset_ = 0;
 public:
  uint32_t getCurrentTime() override;
  void setCurrentTime(uint32_t time) override;
};
#elif defined(DEVICE_WIO_TRACKER_L2)
// Seeed Wio Tracker L2: the SX1262 on its own FSPI bus (wadamesh
// variants/wio_tracker_l2/target.cpp); the battery comes from the ADS1115.
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "Seeed Wio Tracker L2"; }
};
#elif defined(DEVICE_TDECK_PRO)
// LilyGo T-Deck Pro V1.1, after wadamesh variants/lilygo_tdeck_pro/
// TDeckProBoard.* (GPL-3.0, ALLFATHER-BV/wadamesh). The SX1262 shares the
// global SPI bus (SCLK36/MISO47/MOSI33) with the e-paper and SD card.
class McBoard : public ESP32Board {
 public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "LilyGo T-Deck Pro V1.1"; }
};
#elif defined(DEVICE_TLORA_PAGER_TFT)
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
#elif defined(DEVICE_TDISPLAY_P4)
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
#if defined(DEVICE_M9)
  const char* getManufacturerName() const override { return "Elecrow ThinkNode M9"; }
#elif defined(DEVICE_MESH_DECK)
  const char* getManufacturerName() const override { return "Attaky Mesh Deck"; }
#elif defined(DEVICE_CROWPANEL_50)
  const char* getManufacturerName() const override { return "Elecrow CrowPanel Advance 5.0"; }
#elif defined(DEVICE_CROWPANEL_35)
  const char* getManufacturerName() const override { return "Elecrow CrowPanel Advance 3.5"; }
#else
  const char* getManufacturerName() const override { return "LilyGo T-Deck / T-Deck Plus"; }
#endif
};
#endif

#if defined(DEVICE_MESH_DECK)
// The LoRa Pager expansion; documented in hal/mesh_deck_pager.h.
bool meshDeckProbePager();
bool meshDeckPagerPresent();
bool meshDeckRadioBusBlocked();
// dB the Pager 1W's amplifier adds after the radio chip.
int8_t meshDeckPager1wGainDb();
#endif

#if defined(DEVICE_TLORA_PAGER_TFT)
// Peripheral rails up and the panel out of reset. Before the display starts.
void mcPagerPowerOn();
#endif

extern McBoard board;
extern RADIO_CLASS radio;
extern WRAPPER_CLASS radio_driver;
#if defined(DEVICE_CARDPUTER_ZERO)
extern McRTCClock rtc_clock;
#else
extern ESP32RTCClock rtc_clock;
#endif
extern StdRNG fast_rng;
extern McTables tables;
// No sensors yet; meshcomod's ESP32Board asks it for a GPS to stop before sleep.
extern SensorManager sensors;

// The radio's SPI bus. On the T-Deck (SCLK40/MISO38/MOSI41) and the M9
// (SCLK40/MISO38/MOSI47) it is the global Arduino SPI, shared with the TFT and
// SD card.
// On the Wio Tracker L2 the radio has the FSPI bus to itself.
// On the T-Deck Pro it is SCLK36/MISO47/MOSI33, shared with the e-paper and SD.
// On the CardputerZero the radio is on spidev, not an SPIClass: nullptr.
// On the Pager it is SCLK35/MISO33/MOSI34, also shared with the TFT and SD card;
// on the Heltec V4 the radio has SCLK9/MISO11/MOSI10 to itself.
// On the T-Display P4 the radio has its own bus; on the Tanmatsu, which has
// no radio SPI bus, nullptr.
SPIClass* mcRadioSPI();

// Powers the peripherals, starts the RTC and the radio. False if the radio failed.
bool mcTargetInit();
mesh::LocalIdentity mcNewIdentity();
