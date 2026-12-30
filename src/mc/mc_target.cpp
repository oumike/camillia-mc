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

const char* mcBoardName() { return board.getManufacturerName(); }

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
#if CMC_SIM_RADIO
  return true;
#endif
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

#elif defined(DEVICE_TLORA_PAGER_TFT)
#include "config.h"
#include "battery_util.h"
#include "hal/xl9555.h"

// The global SPI object, as camillia-mt drives it: TFT (CS38), radio (CS36) and
// SD card (CS21) share SCLK35/MISO33/MOSI34, all serviced from the loop task.
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &SPI; }

// Arm the peripheral rails on the XL9555 so the SX1262 sees a clean power-on.
// From camillia-mt src/mesh_radio.cpp pagerPrimeLoRaRail(): invertDirSense is
// the retry for board revisions with the opposite direction-register sense.
static bool pagerPrimeLoRaRail(bool invertDirSense) {
  int expAddr = xl9555FindAddr();
  if (expAddr < 0) {
    Serial.println("[radio] pager expander not found (0x20-0x27)");
    return false;
  }
  uint8_t out0 = 0xFF, out1 = 0xFF, cfg0 = 0xFF, cfg1 = 0xFF;
  (void)xl9555ReadAll((uint8_t)expAddr, out0, out1, cfg0, cfg1);
  if (invertDirSense) {
    // All rails as inputs, which on these units enables the power switches.
    xl9555SetInput(XL9555_PIN_DRV_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_AMP_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_KB_RST, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_LORA_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_GPS_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_NFC_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_GPS_RST, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_KB_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_GPIO_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_SD_EN, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_SD_PULLEN, cfg0, cfg1);
  } else {
    // Haptics, NFC and the speaker amp stay off: nothing here drives them, and
    // the audio code powers the amp only while a sound plays.
    xl9555SetOutput(XL9555_PIN_DRV_EN, false, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_AMP_EN, false, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_KB_RST, true, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_LORA_EN, true, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_GPS_EN, true, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_NFC_EN, false, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_GPS_RST, true, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_KB_EN, true, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_GPIO_EN, true, out0, out1, cfg0, cfg1);
    xl9555SetOutput(XL9555_PIN_SD_EN, true, out0, out1, cfg0, cfg1);
    xl9555SetInput(XL9555_PIN_SD_PULLEN, cfg0, cfg1);
  }
  if (!xl9555WriteAll((uint8_t)expAddr, out0, out1, cfg0, cfg1)) {
    Serial.printf("[radio] pager expander write failed addr=0x%02X invert=%d\n",
                  expAddr, invertDirSense ? 1 : 0);
    return false;
  }
  Serial.printf("[radio] pager expander armed addr=0x%02X invert=%d\n",
                expAddr, invertDirSense ? 1 : 0);
  delay(12);  // let the rails settle before the SX1262 is probed
  return true;
}

// The panel's reset is an expander pin, not a GPIO, and the keyboard's rail is
// there too, so both are settled before the display and keyboard start. Pulse
// from wadamesh variants/lilygo_tlora_pager/TLoraPagerBoard.cpp, which saw black
// screens after a cold boot with the line left floating.
void mcPagerPowerOn() {
  // Nothing on the shared SPI bus may listen while the display is set up.
  static const uint8_t kIdleHigh[] = {P_LORA_NSS, P_LORA_RESET, SD_CS, 39 /* NFC CS */};
  for (uint8_t pin : kIdleHigh) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  Wire.begin(PIN_BOARD_SDA, PIN_BOARD_SCL);
  if (!pagerPrimeLoRaRail(false)) return;
  const int addr = xl9555FindAddr();
  uint8_t out0, out1, cfg0, cfg1;
  if (addr < 0 || !xl9555ReadAll((uint8_t)addr, out0, out1, cfg0, cfg1)) return;
  xl9555SetOutput(XL9555_PIN_DISP_RST, false, out0, out1, cfg0, cfg1);
  (void)xl9555WriteAll((uint8_t)addr, out0, out1, cfg0, cfg1);
  delay(50);
  xl9555SetOutput(XL9555_PIN_DISP_RST, true, out0, out1, cfg0, cfg1);
  (void)xl9555WriteAll((uint8_t)addr, out0, out1, cfg0, cfg1);
  delay(50);
}

void McBoard::begin() {
  ESP32Board::begin();   // Wire on SDA3/SCL2, where the XL9555 is
  pinMode(PIN_USER_BTN, INPUT);
}

uint16_t McBoard::getBattMilliVolts() {
  const float v = batteryReadVoltage();
  return v > 0.0f ? (uint16_t)(v * 1000.0f) : 0;
}

bool mcTargetInit() {
  board.begin();
  if (time(nullptr) < RTC_TIME_MIN) rtc_clock.begin();
  (void)pagerPrimeLoRaRail(false);
  // Every chip select on the shared bus idle high before the radio talks.
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  if (radio.std_init(&SPI)) return true;
  Serial.println("[radio] retrying init with alternate pager expander polarity");
  return pagerPrimeLoRaRail(true) && radio.std_init(&SPI);
}

#elif defined(DEVICE_TDISPLAY_P4)
#include "battery_util.h"
#include "hal/hw_tdisplay_p4.h"
#include "hal/tdisplay_p4_io.h"
#include "mc/mc_prefs.h"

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
  // The antenna selector (a SKY13453 on XL9535 IO1) is set to the saved choice
  // before the radio exists, so nothing is ever sent into the other one
  // (camillia-mt MeshRadio::init). McMesh::setExternalAntenna() moves it live.
  const bool external = mcPrefsExtAntenna();
  Serial.printf("[radio] antenna: %s\n", external ? "external" : "internal");
  if (!tdisplayP4IoBegin() || !tdisplayP4IoSelectInternalAntenna(!external)) {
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


#elif defined(DEVICE_HELTEC_V4_EXPANSION)
#include "config.h"
#include "battery_util.h"

// The global SPI object (FSPI), as camillia-mt drives the radio: the TFT is on
// SPI3_HOST (hw_heltec_v4.h / hw_heltec_r8.h), so the radio has SCLK9/MISO11/
// MOSI10 to itself.
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock rtc_clock;
StdRNG fast_rng;
McTables tables;
SensorManager sensors;

SPIClass* mcRadioSPI() { return &SPI; }

// From wadamesh variants/heltec_v4/HeltecV4Board.cpp. Vext, the battery-sense
// switch and the display rails stay with the UI (main_lvgl.cpp,
// battery_util.cpp), which drives them with camillia-mt's levels.
void McBoard::begin() {
  ESP32Board::begin();
  fem.init();
  Serial.printf("[radio] Heltec FEM type=%d (0=GC1109 1=KCT8103L 2=other)\n",
                (int)fem.getFEMType());
  pinMode(PIN_USER_BTN, INPUT);
}

void McBoard::onBeforeTransmit() { fem.setTxModeEnable(); }
void McBoard::onAfterTransmit() { fem.setRxModeEnable(); }

const char* McBoard::getManufacturerName() const {
#if defined(DEVICE_HELTEC_R8)
  return "Heltec V4-R8";
#else
  return fem.getFEMType() == KCT8103L_PA ? "Heltec V4.3 TFT" : "Heltec V4 TFT";
#endif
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
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  if (!radio.std_init(&SPI)) return false;
  board.fem.setRxModeEnable();
  return true;
}

#else

// The global Arduino SPI object, as camillia-mt drives the radio. On the
// T-Deck and the M9 the TFT (LovyanGFX on SPI2_HOST), SD card and radio share
// one bus, and all of them are serviced from the Arduino loop task. The Mesh
// Deck and CrowPanel 3.5 panels sit on SPI3_HOST and the CrowPanel 5.0 panel is
// parallel RGB, so there the radio has SPI2 to itself.
// The T-Deck Pro shares SCLK36/MISO47/MOSI33 with its e-paper the same way
// (wadamesh lilygo_tdeck_pro target.cpp).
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
#elif defined(DEVICE_TDECK)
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

#if defined(DEVICE_MESH_DECK)
#include "hal/hw_mesh_deck.h"

#ifndef LORA_CR
#define LORA_CR 5
#endif

// Which LoRa module the frame carries, from camillia-mt's mesh_radio.cpp. The
// LoRa Junior's Ra-01SH runs from a crystal, the Pager's E22 from a TCXO on
// DIO3, so a begin() that keeps the TCXO voltage means a Pager.
static int8_t s_pager = -1;   // -1 not probed, 0 Junior, 1 Pager
static bool s_busBlocked = false;

int8_t meshDeckPager1wGainDb() { return MESH_DECK_PAGER_1W_GAIN_DB; }

static int meshDeckBegin(int8_t dbm, float tcxo) {
  return radio.begin(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR, RADIOLIB_SX126X_SYNC_WORD_PRIVATE,
                     dbm, 16, tcxo);
}

// True when the radio answers nothing at all: status and version all 0xFF.
// Neither module does that when its MISO reaches us, so something else on the
// bus is holding the line high.
static bool meshDeckRadioSilent() {
  pinMode(P_LORA_BUSY, INPUT);
  pinMode(P_LORA_RESET, OUTPUT);
  digitalWrite(P_LORA_RESET, LOW);   // wakes a radio a warm reset left asleep
  delay(2);
  digitalWrite(P_LORA_RESET, HIGH);
  const uint32_t t0 = millis();
  while (digitalRead(P_LORA_BUSY) && millis() - t0 < 100) delay(1);
  uint8_t reply[5];
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(P_LORA_NSS, LOW);
  SPI.transfer(0x1D);   // ReadRegister 0x0320, the version string
  SPI.transfer(0x03);
  SPI.transfer(0x20);
  for (uint8_t& b : reply) b = SPI.transfer(0x00);
  digitalWrite(P_LORA_NSS, HIGH);
  SPI.endTransaction();
  for (uint8_t b : reply) {
    if (b != 0xFF) return false;
  }
  return true;
}

bool meshDeckProbePager() {
  if (s_pager >= 0) return s_pager == 1;
  // The Pager's microSD shares SCK/MOSI/MISO with the radio. Deselect it and
  // clock it, which frees MISO from a card a warm reset left mid-reply. IO39 is
  // unconnected on the Junior, so driving it there is harmless.
  pinMode(MESH_DECK_PAGER_SD_CS, OUTPUT);
  digitalWrite(MESH_DECK_PAGER_SD_CS, HIGH);
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (int i = 0; i < 10; i++) SPI.transfer(0xFF);
  SPI.endTransaction();
  // Some cards never release MISO while deselected, and the radio's replies
  // then never arrive. Only taking the card out fixes that, and it must not
  // pass for a Junior with a broken radio.
  s_busBlocked = meshDeckRadioSilent();
  bool pager = false;
  if (s_busBlocked) {
    Serial.println("[radio] Mesh Deck radio silent: MISO held high -- "
                   "a microSD card that does not release the bus? Remove it.");
  } else {
    // Low power and no transmit: it only has to get through calibration.
    // RadioLib retries on the crystal inside begin() when the TCXO will not
    // start and zeroes tcxoVoltage, so success alone says nothing.
    const int state = meshDeckBegin(2, MESH_DECK_PAGER_TCXO_V);
    pager = state == RADIOLIB_ERR_NONE && radio.tcxoVoltage > 0.0f;
    Serial.printf("[radio] Mesh Deck TCXO %.1f V probe: %d, TCXO %s\n",
                  (double)MESH_DECK_PAGER_TCXO_V, state, pager ? "kept" : "not kept");
    radio.reset();   // DIO3 back off whatever the answer
  }
  s_pager = pager ? 1 : 0;
  if (!pager) pinMode(MESH_DECK_PAGER_SD_CS, INPUT);   // Junior: leave IO39 alone
  Serial.printf("[radio] Mesh Deck module: %s\n",
                pager ? "LoRa Pager (TCXO E22)" : "LoRa Junior (crystal)");
  return pager;
}

bool meshDeckPagerPresent() { return s_pager == 1; }
bool meshDeckRadioBusBlocked() { return s_busBlocked; }

// The Junior takes meshcomod's std_init(), whose TCXO voltage is the env's
// compile-time 0. This is the same sequence for the Pager, with its TCXO and
// RXEN (wadamesh [env:attaky_mesh_series_v19_companion_radio_touch]).
static bool meshDeckRadioInit() {
  if (!meshDeckProbePager()) return radio.std_init(&SPI);
  const int state = meshDeckBegin(LORA_TX_POWER, MESH_DECK_PAGER_TCXO_V);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] Pager init failed: %d\n", state);
    return false;
  }
  radio.setCRC(1);
  radio.setCurrentLimit(SX126X_CURRENT_LIMIT);
  // TXEN is wired to DIO2. RXEN is ours: RadioLib drives it high while
  // receiving and low otherwise. Never touched on a Junior, whose IO15 wiring
  // is unknown.
  radio.setDio2AsRfSwitch(SX126X_DIO2_AS_RF_SWITCH);
  radio.setRfSwitchPins(MESH_DECK_PAGER_RXEN, RADIOLIB_NC);
  radio.setRxBoostedGainMode(SX126X_RX_BOOSTED_GAIN);
#if defined(SX126X_REGISTER_PATCH)
  uint8_t r = 0;
  radio.readRegister(0x8B5, &r, 1);
  r |= 0x01;
  radio.writeRegister(0x8B5, &r, 1);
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
#elif defined(DEVICE_MESH_DECK)
  return meshDeckRadioInit();
#else
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  return radio.std_init(&SPI);
#endif
}

#endif  // DEVICE_CARDPUTER_ZERO

// The T-Display P4 and Tanmatsu arms seed theirs differently, above.
#if !defined(DEVICE_TDISPLAY_P4) && !defined(DEVICE_TANMATSU)
mesh::LocalIdentity mcNewIdentity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
#endif
