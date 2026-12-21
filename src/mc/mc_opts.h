// SPDX-License-Identifier: GPL-3.0-or-later
// The MeshCore settings beyond the radio and name: contact auto-add,
// telemetry sharing and the advanced mesh options stock companion firmware
// keeps in NodePrefs. Pure logic (no Arduino, no meshcomod) so the host tests
// run the same rules as the device.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Telemetry modes, as stock TELEM_MODE_*.
enum : uint8_t { MC_TELEM_DENY = 0, MC_TELEM_FLAGS = 1, MC_TELEM_ALL = 2 };
// autoadd_config bits, as stock AUTO_ADD_*.
enum : uint8_t {
  MC_AUTOADD_OVERWRITE = 0x01,
  MC_AUTOADD_CHAT = 0x02,
  MC_AUTOADD_REPEATER = 0x04,
  MC_AUTOADD_ROOM = 0x08,
  MC_AUTOADD_SENSOR = 0x10,
};
// Telemetry permission bits, as stock TELEM_PERM_*. A contact's flags hold
// them shifted left by one (bit 0 is the favourite flag).
enum : uint8_t { MC_TELEM_PERM_BASE = 0x01, MC_TELEM_PERM_LOC = 0x02, MC_TELEM_PERM_ENV = 0x04 };
// Advert types, as stock ADV_TYPE_*.
enum : uint8_t { MC_ADV_CHAT = 1, MC_ADV_REPEATER = 2, MC_ADV_ROOM = 3, MC_ADV_SENSOR = 4 };

static constexpr float kMcAirtimeMax = 9.0f;
static constexpr float kMcRxDelayMax = 20.0f;
static constexpr uint8_t kMcMultiAcksMax = 2;
static constexpr uint8_t kMcAutoAddHopsMax = 64;
static constexpr uint8_t kMcPathHashModeMax = 2;
static constexpr size_t kMcScopeNameMax = 30;

struct McMeshOpts {
  uint8_t manual_add;        // bit 0 set: add only the types in autoadd_config
  uint8_t autoadd_config;    // MC_AUTOADD_* bits
  uint8_t autoadd_max_hops;  // 0 = no limit
  uint8_t telem_base, telem_loc, telem_env;  // MC_TELEM_*
  uint8_t multi_acks;
  float airtime_factor;
  float rx_delay_base;
  bool rx_boost;
  bool client_repeat;
  uint8_t path_hash_mode;    // path hash size is mode + 1 bytes
  char scope_name[kMcScopeNameMax + 1];
  uint8_t scope_key[16];     // all zero = unscoped
  int32_t manual_lat, manual_lon;  // degrees x 1e6; both 0 = none
};

void mcOptsDefaults(McMeshOpts& o);
bool mcOptsValid(const McMeshOpts& o);
// Clamps every field into range; for values loaded from storage.
void mcOptsSanitize(McMeshOpts& o);

// Stock's list of frequencies where a client may repeat.
struct McFreqRange { uint32_t lo_khz, hi_khz; };
extern const McFreqRange kMcRepeatFreqs[];
extern const int kMcRepeatFreqCount;
bool mcRepeatFreqAllowed(uint32_t freq_khz);

// Region scope key from its name, as stock: trim, add a leading '#', first
// 16 bytes of SHA-256. An empty name (or '#' alone) is unscoped: returns false
// with a zero key.
bool mcScopeKey(const char* name, uint8_t key[16]);
bool mcScopeKeyIsNull(const uint8_t key[16]);

// Whether an advert of this type is added to contacts (stock
// shouldAutoAddContactType).
bool mcAutoAddType(const McMeshOpts& o, uint8_t adv_type);

// The telemetry a contact may have (MC_TELEM_PERM_* bits), as stock: each mode
// grants to everyone, to contacts whose flags carry the bit, or to nobody; the
// request's byte 1 removes bits. No BASE bit means no reply.
uint8_t mcTelemPermissions(const McMeshOpts& o, uint8_t contact_flags, uint8_t req_inverse);

// Stock calcRxDelay.
int mcRxDelayMs(float base, float score, uint32_t air_time);
