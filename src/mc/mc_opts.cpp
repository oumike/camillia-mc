// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc_opts.h"

#include <math.h>
#include <string.h>

#include "mc_sha256.h"

const McFreqRange kMcRepeatFreqs[] = {
    {433000, 433000},
    {869495, 869495},
    {918000, 918000},
};
const int kMcRepeatFreqCount = sizeof(kMcRepeatFreqs) / sizeof(kMcRepeatFreqs[0]);

void mcOptsDefaults(McMeshOpts& o) {
  memset(&o, 0, sizeof(o));
  // Stock is 0; we keep the overwrite-oldest behaviour the device had.
  o.autoadd_config = MC_AUTOADD_OVERWRITE;
  o.airtime_factor = 1.0f;
  o.rx_boost = true;
}

static bool latLonValid(int32_t lat, int32_t lon) {
  return lat >= -90000000 && lat <= 90000000 && lon >= -180000000 && lon <= 180000000;
}

bool mcOptsValid(const McMeshOpts& o) {
  if (o.manual_add > 1) return false;
  if (o.autoadd_config & ~0x1F) return false;
  if (o.autoadd_max_hops > kMcAutoAddHopsMax) return false;
  if (o.telem_base > MC_TELEM_ALL || o.telem_loc > MC_TELEM_ALL || o.telem_env > MC_TELEM_ALL)
    return false;
  if (o.multi_acks > kMcMultiAcksMax) return false;
  if (!(o.airtime_factor >= 0.0f && o.airtime_factor <= kMcAirtimeMax)) return false;
  if (!(o.rx_delay_base >= 0.0f && o.rx_delay_base <= kMcRxDelayMax)) return false;
  if (o.path_hash_mode > kMcPathHashModeMax) return false;
  if (memchr(o.scope_name, 0, sizeof(o.scope_name)) == nullptr) return false;
  return latLonValid(o.manual_lat, o.manual_lon);
}

template <typename T>
static T clampT(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void mcOptsSanitize(McMeshOpts& o) {
  o.manual_add &= 1;
  o.autoadd_config &= 0x1F;
  o.autoadd_max_hops = clampT<uint8_t>(o.autoadd_max_hops, 0, kMcAutoAddHopsMax);
  o.telem_base = clampT<uint8_t>(o.telem_base, 0, MC_TELEM_ALL);
  o.telem_loc = clampT<uint8_t>(o.telem_loc, 0, MC_TELEM_ALL);
  o.telem_env = clampT<uint8_t>(o.telem_env, 0, MC_TELEM_ALL);
  o.multi_acks = clampT<uint8_t>(o.multi_acks, 0, kMcMultiAcksMax);
  if (!(o.airtime_factor >= 0.0f)) o.airtime_factor = 1.0f;
  o.airtime_factor = clampT(o.airtime_factor, 0.0f, kMcAirtimeMax);
  if (!(o.rx_delay_base >= 0.0f)) o.rx_delay_base = 0.0f;
  o.rx_delay_base = clampT(o.rx_delay_base, 0.0f, kMcRxDelayMax);
  o.path_hash_mode = clampT<uint8_t>(o.path_hash_mode, 0, kMcPathHashModeMax);
  o.scope_name[kMcScopeNameMax] = '\0';
  if (!latLonValid(o.manual_lat, o.manual_lon)) o.manual_lat = o.manual_lon = 0;
}

bool mcRepeatFreqAllowed(uint32_t freq_khz) {
  for (int i = 0; i < kMcRepeatFreqCount; i++) {
    if (freq_khz >= kMcRepeatFreqs[i].lo_khz && freq_khz <= kMcRepeatFreqs[i].hi_khz) return true;
  }
  return false;
}

static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool mcScopeKey(const char* name, uint8_t key[16]) {
  memset(key, 0, 16);
  if (!name) return false;
  while (isSpace(*name)) name++;
  size_t n = strlen(name);
  while (n > 0 && isSpace(name[n - 1])) n--;
  char tag[kMcScopeNameMax + 2];
  size_t t = 0;
  if (n == 0 || name[0] != '#') tag[t++] = '#';
  if (n > sizeof(tag) - 1 - t) n = sizeof(tag) - 1 - t;
  memcpy(tag + t, name, n);
  t += n;
  if (t <= 1) return false;
  uint8_t h[32];
  mcSha256(tag, t, h);
  memcpy(key, h, 16);
  return true;
}

bool mcScopeKeyIsNull(const uint8_t key[16]) {
  for (int i = 0; i < 16; i++) {
    if (key[i]) return false;
  }
  return true;
}

bool mcAutoAddType(const McMeshOpts& o, uint8_t adv_type) {
  if ((o.manual_add & 1) == 0) return true;
  uint8_t bit;
  switch (adv_type) {
    case MC_ADV_CHAT: bit = MC_AUTOADD_CHAT; break;
    case MC_ADV_REPEATER: bit = MC_AUTOADD_REPEATER; break;
    case MC_ADV_ROOM: bit = MC_AUTOADD_ROOM; break;
    case MC_ADV_SENSOR: bit = MC_AUTOADD_SENSOR; break;
    default: return false;
  }
  return (o.autoadd_config & bit) != 0;
}

static uint8_t grant(uint8_t mode, uint8_t contact_perms, uint8_t bit) {
  if (mode == MC_TELEM_ALL) return bit;
  if (mode == MC_TELEM_FLAGS) return contact_perms & bit;
  return 0;
}

uint8_t mcTelemPermissions(const McMeshOpts& o, uint8_t contact_flags, uint8_t req_inverse) {
  const uint8_t cp = contact_flags >> 1;
  uint8_t p = grant(o.telem_base, cp, MC_TELEM_PERM_BASE) |
              grant(o.telem_loc, cp, MC_TELEM_PERM_LOC) |
              grant(o.telem_env, cp, MC_TELEM_PERM_ENV);
  return p & (uint8_t)~req_inverse;
}

int mcRxDelayMs(float base, float score, uint32_t air_time) {
  if (base <= 0.0f) return 0;
  return (int)((powf(base, 0.85f - score) - 1.0f) * (float)air_time);
}
