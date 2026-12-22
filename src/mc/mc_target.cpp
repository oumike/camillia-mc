// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh variants/lilygo_tdeck/target.cpp and TDeckBoard.cpp,
// variants/thinknode_m9/target.cpp and M9Board.cpp,
// variants/attaky_mesh_series/target.cpp, variants/crowpanel_35/target.cpp and
// CrowPanel35Board.h, and variants/crowpanel_50/target.cpp (GPL-3.0,
// ALLFATHER-BV/wadamesh).
#include <Arduino.h>
#include "mc_target.h"
#if !defined(DEVICE_TDECK)
#include "battery_util.h"
#endif

McBoard board;

// The global Arduino SPI object, as camillia-mt drives the radio. On the
// T-Deck and the M9 the TFT (LovyanGFX on SPI2_HOST), SD card and radio share
// one bus, and all of them are serviced from the Arduino loop task. The Mesh
// Deck and CrowPanel 3.5 panels sit on SPI3_HOST and the CrowPanel 5.0 panel is
// parallel RGB, so there the radio has SPI2 to itself.
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &SPI; }

#if defined(DEVICE_TDECK)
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
#else
void McBoard::begin() {
#if defined(DEVICE_CROWPANEL_35) && !defined(DEVICE_CROWPANEL_50)
  // GPIO45 LOW routes the expansion slot to the LoRa module rather than the
  // microphone (wadamesh CrowPanel35Board.h; camillia-mt hw_crowpanel_35.h
  // LORA_POWER_ENABLE_PIN). The SD card's chip select, GPIO7 (hw_crowpanel_35.h
  // SD_CS), idles high. Literal pins: this file stays clear of config.h.
  digitalWrite(7, HIGH);
  pinMode(7, OUTPUT);
  digitalWrite(45, LOW);
  pinMode(45, OUTPUT);
#endif
  ESP32Board::begin();
}

// camillia-mt's battery path, which knows each board's divider or fuel gauge
// (the Mesh Deck's MAX17048). 0 when the board has no battery sense.
uint16_t McBoard::getBattMilliVolts() {
  return (uint16_t)(batteryReadVoltage() * 1000.0f);
}
#endif

#if defined(DEVICE_M9)
#ifndef LORA_CR
#define LORA_CR 5
#endif

// CustomLR1110 has no std_init(); this is wadamesh's thinknode_m9 radio_init().
static bool m9RadioInit() {
  const float tcxo = LR11X0_DIO3_TCXO_VOLTAGE;
  int status = radio.begin(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR,
                           RADIOLIB_LR11X0_LORA_SYNC_WORD_PRIVATE,
                           LORA_TX_POWER, 16, tcxo);
  if (status != RADIOLIB_ERR_NONE) {
    // One retry after a settle: the first begin() enables the TCXO supply, and
    // the clock may not be stable for the first calibration.
    delay(150);
    status = radio.begin(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR,
                         RADIOLIB_LR11X0_LORA_SYNC_WORD_PRIVATE,
                         LORA_TX_POWER, 16, tcxo);
  }
  // Pre-production M9s ship old LR1110 firmware; the version line shows it
  // (see tools/patch_radiolib_lr11x0.py).
  LR11x0VersionInfo_t vinfo;
  uint16_t chipErrors = 0;
  if (radio.getVersionInfo(&vinfo) == RADIOLIB_ERR_NONE) {
    radio.getErrors(&chipErrors);
    Serial.printf("[mc] LR1110 hw=0x%02X device=0x%02X fw=%u.%u errors=0x%04X\n",
                  vinfo.hardware, vinfo.device, vinfo.fwMajor, vinfo.fwMinor, chipErrors);
  } else {
    Serial.println("[mc] LR1110 getVersionInfo failed (chip not answering)");
  }
  if (status != RADIOLIB_ERR_NONE) {
    Serial.printf("[mc] LR1110 init failed: %d\n", status);
    return false;
  }

  radio.setCRC(2);
  radio.explicitHeader();
  radio.setRegulatorDCDC();

  // DIO5 -> RFSW0_V1, DIO6 -> RFSW1_V2 (wadamesh, schematic-confirmed pins;
  // the per-mode levels are the convention of MeshCore's 2-pin LR1110 boards).
  static const uint32_t rfswitchDios[Module::RFSWITCH_MAX_PINS] = {
      RADIOLIB_LR11X0_DIO5, RADIOLIB_LR11X0_DIO6, RADIOLIB_NC, RADIOLIB_NC, RADIOLIB_NC};
  static const Module::RfSwitchMode_t rfswitchTable[] = {
      {LR11x0::MODE_STBY, {LOW, LOW}},  {LR11x0::MODE_RX, {HIGH, LOW}},
      {LR11x0::MODE_TX, {HIGH, HIGH}},  {LR11x0::MODE_TX_HP, {LOW, HIGH}},
      {LR11x0::MODE_TX_HF, {LOW, LOW}}, {LR11x0::MODE_GNSS, {LOW, LOW}},
      {LR11x0::MODE_WIFI, {LOW, LOW}},  END_OF_MODE_TABLE,
  };
  radio.setRfSwitchTable(rfswitchDios, rfswitchTable);

  // Recalibrate now the DC-DC and RF switch are active on a stable clock.
  radio.calibrate(RADIOLIB_LR11X0_CALIBRATE_ALL);
  radio.calibrateImageRejection(LORA_FREQ - 4.0f, LORA_FREQ + 4.0f);
#ifdef RX_BOOSTED_GAIN
  radio.setRxBoostedGainMode(RX_BOOSTED_GAIN);
#endif
  return true;
}
#endif

bool mcTargetInit() {
  board.begin();
  // The UI may already have set the clock (NTP, manual) before the radio comes
  // up; only seed it when nothing has.
  if (time(nullptr) < RTC_TIME_MIN) rtc_clock.begin();
  // Chip select idle high before the first reset talks to the chip.
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
#if defined(DEVICE_M9)
  // The SD card (CS48, camillia-mt hw_m9.h SD_CS) shares the bus; park it
  // too, as wadamesh M9Board.cpp does.
  pinMode(48, OUTPUT);
  digitalWrite(48, HIGH);
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI, -1);
  return m9RadioInit();
#else
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  return radio.std_init(&SPI);
#endif
}

mesh::LocalIdentity mcNewIdentity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
