// SPDX-License-Identifier: GPL-3.0-or-later
// Preset table from wadamesh src/ui-touch/UITask.cpp (GPL-3.0,
// ALLFATHER-BV/wadamesh); keep in step with it.
#include "mc/mc_radio.h"

#include <math.h>

const McRadioPreset kMcRadioPresets[] = {
    {"Australia", 915.8f, 250.f, 10, 5},
    {"Australia (Mid)", 915.075f, 125.f, 9, 5},
    {"Australia (Narrow)", 916.575f, 62.5f, 7, 8},
    {"Australia: SA, WA", 923.125f, 62.5f, 8, 8},
    {"Australia: QLD", 923.125f, 62.5f, 8, 5},
    {"Australia: NSW (SF11)", 915.8f, 250.f, 11, 5},
    {"New Zealand", 917.375f, 250.f, 11, 5},
    {"New Zealand (Narrow)", 917.375f, 62.5f, 7, 5},
    {"EU/UK (Narrow)", 869.618f, 62.5f, 8, 8},
    {"EU/UK (Deprecated)", 869.525f, 250.f, 11, 5},
    {"Switzerland (Narrow)", 869.618f, 62.5f, 8, 8},
    {"Czech Republic (Narrow)", 869.432f, 62.5f, 7, 5},
    {"Slovakia (Narrow)", 869.618f, 62.5f, 7, 5},
    {"Portugal (Narrow)", 869.618f, 62.5f, 7, 6},
    {"EU 433MHz (Long Range)", 433.65f, 250.f, 11, 5},
    {"US/Canada", 910.525f, 62.5f, 7, 5},
    {"USA: SoCal (Community)", 927.875f, 62.5f, 7, 5},
    {"USA: San Francisco (Community)", 910.525f, 62.5f, 7, 5},
    {"USA: Sacramento (Community)", 909.875f, 62.5f, 9, 5},
    {"USA: Pacific NW (Community)", 910.525f, 62.5f, 7, 5},
    {"Brazil", 923.125f, 62.5f, 8, 8},
};
const int kMcRadioPresetCount = (int)(sizeof(kMcRadioPresets) / sizeof(kMcRadioPresets[0]));

const float kMcRadioBandwidths[] = {7.8f, 10.4f, 15.6f, 20.8f, 31.25f, 41.7f, 62.5f, 125.f, 250.f, 500.f};
const int kMcRadioBandwidthCount =
    (int)(sizeof(kMcRadioBandwidths) / sizeof(kMcRadioBandwidths[0]));

McTxStage mcTxStage(bool amplifier, bool high_power, int8_t gain_db) {
  if (!amplifier) return McTxStage{0, kMcTxPowerMax};
  return McTxStage{gain_db, high_power ? kMcTxPowerMax : (int8_t)(kMcTxPowerMax - gain_db)};
}

int8_t mcTxChipDbm(const McTxStage& st, int8_t chip_dbm) {
  return chip_dbm > st.chip_max ? st.chip_max : chip_dbm;
}

int mcRadioBwIndex(float bw) {
  for (int i = 0; i < kMcRadioBandwidthCount; i++) {
    if (fabsf(bw - kMcRadioBandwidths[i]) <= 0.02f) return i;
  }
  return -1;
}

bool mcRadioValid(const McRadioParams& p) {
  // NaN fails every comparison, so it is out of range too.
  if (!(p.freq >= kMcFreqMin && p.freq <= kMcFreqMax)) return false;
  if (mcRadioBwIndex(p.bw) < 0) return false;
  if (p.sf < kMcSfMin || p.sf > kMcSfMax) return false;
  if (p.cr < kMcCrMin || p.cr > kMcCrMax) return false;
  return p.tx_power >= kMcTxPowerMin && p.tx_power <= kMcTxPowerMax;
}

int mcRadioPresetMatch(const McRadioParams& p) {
  for (int i = 0; i < kMcRadioPresetCount; i++) {
    const McRadioPreset& r = kMcRadioPresets[i];
    if (fabsf(p.freq - r.freq) <= 0.002f && fabsf(p.bw - r.bw) <= 0.02f && p.sf == r.sf &&
        p.cr == r.cr)
      return i;
  }
  return -1;
}

void mcRadioApplyPreset(int idx, McRadioParams& p) {
  if (idx < 0 || idx >= kMcRadioPresetCount) return;
  const McRadioPreset& r = kMcRadioPresets[idx];
  p.freq = r.freq;
  p.bw = r.bw;
  p.sf = r.sf;
  p.cr = r.cr;
}
