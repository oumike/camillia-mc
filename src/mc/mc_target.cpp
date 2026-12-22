// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh variants/lilygo_tdeck/target.cpp and TDeckBoard.cpp
// (GPL-3.0, ALLFATHER-BV/wadamesh).
#include <Arduino.h>
#include "mc_target.h"

McBoard board;

#if defined(DEVICE_TDISPLAY_P4)
#include "battery_util.h"
#include "hal/hw_tdisplay_p4.h"
#include "hal/tdisplay_p4_io.h"

// Radio on its own SPI bus (SCLK2/MOSI3/MISO4, CS24, BUSY6). RESET and DIO1
// are XL9535 pins, so RadioLib gets neither (P_LORA_RESET/DIO_1 = -1): reset
// is pulsed through the expander below and RX/TX done are polled over SPI.
// Wiring from wadamesh variants/tdisplay_p4/target.cpp and camillia-mt
// src/hal/hw_tdisplay_p4.h.
static SPIClass radioSpi(FSPI);
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, radioSpi);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &radioSpi; }

void McBoard::begin() {
  // Starts Wire on the main bus (PIN_BOARD_SDA/SCL), as tdisplayP4IoBegin does.
  ESP32Board::begin();
  pinMode(PIN_USER_BTN, INPUT_PULLUP);
}

uint16_t McBoard::getBattMilliVolts() {
  // The BQ27220 gauge (battery_util.cpp); 0 when unknown.
  const float v = batteryReadVoltage();
  return v > 0 ? (uint16_t)(v * 1000.0f) : 0;
}

#if defined(USE_LR2021)
// LilyGo routes the LR2021's sub-GHz and 2.4 GHz front ends through internal
// DIO6/7/8/10 (wadamesh variants/tdisplay_p4/target.cpp).
static const uint32_t kLr2021RfSwitchDios[] = {
  RADIOLIB_LR2021_DIO6, RADIOLIB_LR2021_DIO7, RADIOLIB_LR2021_DIO8, RADIOLIB_LR2021_DIO10, RADIOLIB_NC,
};
static const Module::RfSwitchMode_t kLr2021RfSwitchTable[] = {
  {LR2021::MODE_STBY, {LOW, LOW, LOW, LOW, LOW}},
  {LR2021::MODE_RX, {LOW, LOW, HIGH, LOW, LOW}},
  {LR2021::MODE_TX, {LOW, LOW, HIGH, LOW, LOW}},
  {LR2021::MODE_RX_HF, {HIGH, LOW, LOW, HIGH, LOW}},
  {LR2021::MODE_TX_HF, {LOW, HIGH, LOW, HIGH, LOW}},
  END_OF_MODE_TABLE,
};
#endif

bool mcTargetInit() {
  board.begin();
  if (time(nullptr) < RTC_TIME_MIN) rtc_clock.begin();
  // The antenna selector (a SKY13453 on XL9535 IO1) is set once, to the
  // on-board antenna, before the radio exists (camillia-mt MeshRadio::init).
  if (!tdisplayP4IoBegin() || !tdisplayP4IoSelectInternalAntenna(true)) {
    Serial.println("[radio] T-Display P4 XL9535 initialization failed");
    return false;
  }
  // On the 3.x core digitalWrite() ignores a pin pinMode() has not claimed;
  // chip select idles high before the first command (camillia-mt).
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
  // Reset pulse through the expander (wadamesh Xl9535::radioReset).
  tdisplayP4IoSetRadioResetReleased(false);
  delay(2);
  tdisplayP4IoSetRadioResetReleased(true);
  delay(5);
  radioSpi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI, P_LORA_NSS);
  if (!radio.std_init(nullptr)) return false;
#if defined(USE_LR2021)
  radio.setRfSwitchTable(kLr2021RfSwitchDios, kLr2021RfSwitchTable);
#endif
  return true;
}

mesh::LocalIdentity mcNewIdentity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}

bool McP4SX1262Wrapper::isSendComplete() {
  if (CustomSX1262Wrapper::isSendComplete()) return true;
  radioAcquire();
  const bool done = (_radio->getIrqFlags() & RADIOLIB_SX126X_IRQ_TX_DONE) != 0;
  radioRelease();
  if (done) n_sent++;
  return done;
}

#if defined(USE_LR2021)
bool McP4LR2021Wrapper::pollRxDone() {
  return (static_cast<CustomLR2021*>(_radio)->getIrqFlags() & RADIOLIB_LR2021_IRQ_RX_DONE) != 0;
}

bool McP4LR2021Wrapper::isSendComplete() {
  if (CustomLR2021Wrapper::isSendComplete()) return true;
  radioAcquire();
  const bool done = (_radio->getIrqFlags() & RADIOLIB_LR2021_IRQ_TX_DONE) != 0;
  radioRelease();
  if (done) n_sent++;
  return done;
}

bool McP4LR2021Wrapper::setRxBoostedGainMode(bool enabled) {
  const bool applied = CustomLR2021Wrapper::setRxBoostedGainMode(enabled);
  if (applied) rx_boosted_ = enabled;
  return applied;
}
#endif

#elif defined(DEVICE_TANMATSU)
#include "battery_util.h"
#include "hal/tanmatsu_lora.h"

// No radio SPI: the C6 owns the SX1262 and the P4 drives it over the hosted
// link (wadamesh variants/tanmatsu/target.cpp, camillia-mt src/hal/tanmatsu_lora.*).
RADIO_CLASS radio;
WRAPPER_CLASS radio_driver(radio);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return nullptr; }

void McBoard::begin() { ESP32Board::begin(); }

uint16_t McBoard::getBattMilliVolts() {
  // The coprocessor's cell reading (battery_util.cpp); 0 when unknown.
  const float v = batteryReadVoltage();
  return v > 0 ? (uint16_t)(v * 1000.0f) : 0;
}

bool mcTargetInit() {
  board.begin();
  if (time(nullptr) < RTC_TIME_MIN) rtc_clock.begin();
  return radio_driver.init();
}

mesh::LocalIdentity mcNewIdentity() {
  // No PhysicalLayer to listen to noise on; the hardware RNG is seeded by the
  // ESP-Hosted Wi-Fi, which is up by now.
  McEspRandom rng;
  return mesh::LocalIdentity(&rng);
}

#else
// The global Arduino SPI object, as camillia-mt drives the radio: the TFT
// (LovyanGFX on SPI2_HOST), SD card and radio share SCLK40/MISO38/MOSI41, and
// all of them are serviced from the Arduino loop task.
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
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
#endif
