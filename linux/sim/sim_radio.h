// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A stand-in radio for trying the CardputerZero apps without a cap (CMake
// -DCMC_SIM_RADIO=ON, never in a release): packets go to every other copy of
// the app on this computer, through sockets in /tmp. Give each copy its own
// CAMILLIA_MC_HOME.
#include <helpers/radiolib/CustomSX1262Wrapper.h>

class SimRadio : public CustomSX1262Wrapper {
 public:
  SimRadio(CustomSX1262& radio, mesh::MainBoard& board) : CustomSX1262Wrapper(radio, board) {}

  void begin() override {}
  void powerOff() override {}
  int recvRaw(uint8_t* bytes, int sz) override;
  uint32_t getEstAirtimeFor(int len_bytes) override { return 40 + (uint32_t)len_bytes * 2; }
  bool startSendRaw(const uint8_t* bytes, int len) override;
  bool isSendComplete() override;
  void onSendFinished() override { sending_ = false; }
  bool isInRecvMode() const override { return !sending_; }
  bool isReceiving() override { return false; }
  bool isReceivingPacket() override { return false; }
  void loop() override {}
  void resetAGC() override {}
  void doResetAGC() override {}
  void triggerNoiseFloorCalibrate(int) override {}
  int getNoiseFloor() const override { return -112; }
  void setParams(float, float, uint8_t, uint8_t) override {}
  float getCurrentRSSI() override { return -110; }
  float getLastRSSI() const override { return -62; }
  float getLastSNR() const override { return 9.5f; }
  uint8_t getSpreadingFactor() const override { return 8; }
  bool setRxBoostedGainMode(bool en) override { boosted_ = en; return true; }
  bool getRxBoostedGainMode() const override { return boosted_; }
  int16_t performChannelScan() override { return RADIOLIB_CHANNEL_FREE; }
  // These two are not virtual: callers name the concrete class.
  uint32_t getRngSeed();
  void setTxPower(int8_t) {}

 private:
  bool open();
  int fd_ = -1;
  char name_[24] = "";
  bool sending_ = false;
  uint32_t sent_at_ = 0, air_ms_ = 0;
  bool boosted_ = true;
};
