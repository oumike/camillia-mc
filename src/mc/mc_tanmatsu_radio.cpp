// SPDX-License-Identifier: GPL-3.0-or-later
// See mc_tanmatsu_radio.h.
#if defined(DEVICE_TANMATSU)

#include "mc/mc_tanmatsu_radio.h"

#include <Arduino.h>
#include <esp_random.h>
#include <string.h>

// Same default as mc_prefs.cpp; McMesh applies the saved value after init().
#ifndef LORA_CR
#define LORA_CR 5
#endif

namespace {
// Private sync word 0x12: the C6 expands it to 0x1424 on air, RadioLib's
// RADIOLIB_SX126X_SYNC_WORD_PRIVATE (wadamesh TanmatsuLoraRadio.cpp).
constexpr uint8_t kSyncWord = 0x12;

// RadioLibWrapper::preambleLengthForSF(): longer at low SF.
uint16_t preambleFor(uint8_t sf) { return sf <= 8 ? 32 : 16; }
}  // namespace

bool McTanmatsuRadio::init() {
  _freq = LORA_FREQ;
  _bw = LORA_BW;
  _sf = LORA_SF;
  _cr = LORA_CR;
  _power = LORA_TX_POWER;
  if (!push()) return false;
  _started = true;
  (void)_rpc.startReceive();
  return true;
}

// One status round trip and one config push, with the preamble that suits the
// spreading factor, rather than a push per parameter.
bool McTanmatsuRadio::push() {
  const int16_t st = _rpc.begin(_freq, _bw, _sf, _cr, kSyncWord, _power, preambleFor(_sf), 0);
  if (st != RADIOLIB_ERR_NONE) {
    Serial.printf("[tanmatsu] LoRa config failed: %d\n", st);
    return false;
  }
  if (_rx_boost) (void)_rpc.setRxBoostedGainMode(true);
  return true;
}

void McTanmatsuRadio::setParams(float freq, float bw, uint8_t sf, uint8_t cr) {
  _freq = freq;
  _bw = bw;
  _sf = sf;
  _cr = cr;
  if (!_started) return;
  // A config push leaves the C6 in standby; TanmatsuLoraRpc::service() would
  // re-arm within a second, this does it at once.
  if (push()) (void)_rpc.startReceive();
}

void McTanmatsuRadio::setTxPower(int8_t dbm) {
  _power = dbm;
  if (_started && _rpc.setOutputPower(dbm) == RADIOLIB_ERR_NONE) (void)_rpc.startReceive();
}

bool McTanmatsuRadio::setRxBoostedGainMode(bool on) {
  _rx_boost = on;
  if (!_started) return true;
  const bool ok = _rpc.setRxBoostedGainMode(on) == RADIOLIB_ERR_NONE;
  (void)_rpc.startReceive();
  return ok;
}

int McTanmatsuRadio::recvRaw(uint8_t* bytes, int sz) {
  if (!_started) return 0;
  _rpc.service(millis());
  if (!_rpc.rxPending()) return 0;
  const size_t len = _rpc.getPacketLength();
  if (len == 0 || (int)len > sz) {
    // Too big for the caller: drop it rather than hand over a truncated packet.
    uint8_t scratch[256];
    (void)_rpc.readData(scratch, sizeof(scratch));
    _n_recv_errors++;
    return 0;
  }
  if (_rpc.readData(bytes, len) != RADIOLIB_ERR_NONE) {
    _n_recv_errors++;
    return 0;
  }
  _n_recv++;
  return (int)len;
}

uint32_t McTanmatsuRadio::getEstAirtimeFor(int len_bytes) {
  return (uint32_t)(_rpc.getTimeOnAir((size_t)len_bytes) / 1000UL);
}

float McTanmatsuRadio::packetScore(float snr, int packet_len) {
  // RadioLibWrapper's model, as wadamesh TanmatsuLoraRadio::packetScore().
  static const float kSnrThreshold[] = {-7.5f, -10.0f, -12.5f, -15.0f, -17.5f, -20.0f};  // SF7..12
  const int sf = _sf ? _sf : 11;
  if (sf < 7 || sf > 12) return 0.0f;
  const float thr = kSnrThreshold[sf - 7];
  if (snr < thr) return 0.0f;
  float s = ((snr - thr) / 10.0f) * (1.0f - (packet_len / 256.0f));
  if (s < 0.0f) s = 0.0f;
  if (s > 1.0f) s = 1.0f;
  return s;
}

bool McTanmatsuRadio::startSendRaw(const uint8_t* bytes, int len) {
  if (!_started || len <= 0 || len > 253) return false;
  uint8_t buf[256];
  memcpy(buf, bytes, (size_t)len);
  // Blocks until the C6 reports the packet sent (TanmatsuLoraRpc::transmit()).
  _sending = true;
  const int16_t st = _rpc.transmit(buf, (size_t)len);
  if (st != RADIOLIB_ERR_NONE) {
    Serial.printf("[tanmatsu] LoRa TX failed: %d\n", st);
    _sending = false;
    (void)_rpc.startReceive();
    return false;
  }
  _n_sent++;
  return true;
}

bool McTanmatsuRadio::isSendComplete() {
  // The send above returned only once it was on the air.
  return true;
}

void McTanmatsuRadio::onSendFinished() {
  _sending = false;
  (void)_rpc.startReceive();
}

uint32_t McTanmatsuRadio::getRngSeed() {
  return esp_random() ^ (uint32_t)(_rpc.getRSSI() * 1000.0f);
}

void McTanmatsuRadio::powerOff() {
  _started = false;
  _rpc.standby();
}

void McEspRandom::random(uint8_t* dest, size_t sz) {
  esp_fill_random(dest, sz);
}

#endif  // DEVICE_TANMATSU
