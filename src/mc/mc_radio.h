// SPDX-License-Identifier: GPL-3.0-or-later
// LoRa settings: MeshCore's regional presets and the ranges the SX1262 takes.
// The preset table is wadamesh's (src/ui-touch/UITask.cpp, GPL-3.0,
// ALLFATHER-BV/wadamesh), which mirrors the MeshCore community presets.
// Arduino-free, so the host tests drive it.
#pragma once

#include <stddef.h>
#include <stdint.h>

struct McRadioParams {
  float freq;      // MHz
  float bw;        // kHz
  uint8_t sf;
  uint8_t cr;      // 5..8 (4/5..4/8)
  int8_t tx_power; // dBm
};

struct McRadioPreset {
  const char* label;
  float freq;
  float bw;
  uint8_t sf;
  uint8_t cr;
};

extern const McRadioPreset kMcRadioPresets[];
extern const int kMcRadioPresetCount;

// The SX1262's LoRa bandwidths, narrowest first.
extern const float kMcRadioBandwidths[];
extern const int kMcRadioBandwidthCount;

static constexpr float kMcFreqMin = 150.0f;
static constexpr float kMcFreqMax = 960.0f;
static constexpr uint8_t kMcSfMin = 5;
static constexpr uint8_t kMcSfMax = 12;
static constexpr uint8_t kMcCrMin = 5;
static constexpr uint8_t kMcCrMax = 8;
static constexpr int8_t kMcTxPowerMin = -9;
static constexpr int8_t kMcTxPowerMax = 22;   // SX1262 on the T-Deck Plus

// What follows the radio chip on the way to the antenna. Every power stored,
// exported or sent to the phone app is the chip's own setting, as in stock
// MeshCore; the device screen and the web config show it plus gain_db.
struct McTxStage {
  int8_t gain_db;    // dB an external amplifier adds
  int8_t chip_max;   // the most the chip may be set to
};
// No amplifier: 0 dB and the full range. With one, high_power off holds the
// output to what the bare chip reaches (kMcTxPowerMax dBm).
McTxStage mcTxStage(bool amplifier, bool high_power, int8_t gain_db);
// The chip setting under the stage's limit.
int8_t mcTxChipDbm(const McTxStage& st, int8_t chip_dbm);

// Index into kMcRadioBandwidths of a bandwidth the radio takes, or -1.
int mcRadioBwIndex(float bw);
// Every field in range and the bandwidth one the radio has.
bool mcRadioValid(const McRadioParams& p);
// The first preset with this frequency, bandwidth, SF and CR, or -1 (custom).
// TX power is not part of a preset match: turning it down for battery is
// still being on the preset.
int mcRadioPresetMatch(const McRadioParams& p);
// The preset's link settings over p, which keeps its TX power.
void mcRadioApplyPreset(int idx, McRadioParams& p);
