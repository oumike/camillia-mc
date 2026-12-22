// SPDX-License-Identifier: GPL-3.0-or-later
// MeshCore's mesh::Radio on the Tanmatsu, whose SX1262 belongs to the ESP32-C6
// and is reached over ESP-Hosted. Modeled on wadamesh
// variants/tanmatsu/TanmatsuLoraRadio.{h,cpp} (GPL-3.0, ALLFATHER-BV/wadamesh),
// but driving camillia-mt's TanmatsuLoraRpc (src/hal/tanmatsu_lora.*) rather
// than the ESP-IDF tanmatsu-lora component, which the Arduino build lacks.
#pragma once

#include <Mesh.h>
#include "hal/tanmatsu_lora.h"

class McTanmatsuRadio : public mesh::Radio {
 public:
  explicit McTanmatsuRadio(TanmatsuLoraRpc& rpc) : _rpc(rpc) {}

  // Opens the link and pushes the build's default PHY settings; McMesh then
  // applies the saved ones through setParams(). False if the C6 does not answer.
  bool init();

  // The RadioLibWrapper calls McMesh makes.
  void radioAcquire() {}
  void radioRelease() {}
  void setParams(float freq, float bw, uint8_t sf, uint8_t cr);
  void setTxPower(int8_t dbm);
  bool setRxBoostedGainMode(bool on);
  bool getRxBoostedGainMode() const { return _rx_boost; }
  uint32_t getPacketsRecv() const { return _n_recv; }
  uint32_t getPacketsSent() const { return _n_sent; }
  uint32_t getPacketsRecvErrors() const { return _n_recv_errors; }
  uint32_t getRngSeed();
  // ESP32Board::enterDeepSleep: leave the C6's radio in standby.
  void powerOff();

  // mesh::Radio
  int recvRaw(uint8_t* bytes, int sz) override;
  uint32_t getEstAirtimeFor(int len_bytes) override;
  float packetScore(float snr, int packet_len) override;
  bool startSendRaw(const uint8_t* bytes, int len) override;
  bool isSendComplete() override;
  void onSendFinished() override;
  bool isInRecvMode() const override { return _started && !_sending; }
  float getLastRSSI() const override { return _rpc.getRSSI(); }
  float getLastSNR() const override { return _rpc.getSNR(); }

 private:
  bool push();

  TanmatsuLoraRpc& _rpc;
  float _freq = 0;
  float _bw = 0;
  uint8_t _sf = 0;
  uint8_t _cr = 0;
  int8_t _power = 0;
  bool _rx_boost = false;
  bool _started = false;
  bool _sending = false;
  uint32_t _n_recv = 0;
  uint32_t _n_sent = 0;
  uint32_t _n_recv_errors = 0;
};

// The hardware RNG for key generation: there is no local PhysicalLayer to
// sample noise from, and ESP-Hosted's Wi-Fi seeds esp_random() (see
// esp_fill_random()).
class McEspRandom : public mesh::RNG {
 public:
  void random(uint8_t* dest, size_t sz) override;
};
