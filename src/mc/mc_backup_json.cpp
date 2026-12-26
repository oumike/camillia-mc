// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_backup_json.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <ArduinoJson.h>

#include "utf8_utils.h"

#if defined(ESP32)
#include <esp_heap_caps.h>
#endif

// A backup with a few hundred contacts parses to more than internal RAM
// spares, so on the device the document lives in PSRAM when there is any.
namespace {
struct BackupAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override {
#if defined(ESP32)
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_malloc(n, MALLOC_CAP_8BIT);
#else
    return malloc(n);
#endif
  }
  void deallocate(void* p) override {
#if defined(ESP32)
    heap_caps_free(p);
#else
    free(p);
#endif
  }
  void* reallocate(void* p, size_t n) override {
#if defined(ESP32)
    void* q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return q ? q : heap_caps_realloc(p, n, MALLOC_CAP_8BIT);
#else
    return realloc(p, n);
#endif
  }
};
BackupAllocator s_alloc;
}  // namespace
#define MC_JSON_ALLOC (&s_alloc)

namespace {

using ArduinoJson::JsonArrayConst;
using ArduinoJson::JsonDocument;
using ArduinoJson::JsonObjectConst;
using ArduinoJson::JsonVariantConst;

// Exactly `want` bytes of hex, or false.
bool hexField(JsonVariantConst v, uint8_t* out, size_t want) {
  const char* s = v.as<const char*>();
  if (!s || strlen(s) != want * 2) return false;
  return mcHexDecode(s, out, want) == (int)want;
}

bool isZero(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (p[i]) return false;
  return true;
}

// A number, or a number written as a string (wadamesh's contact positions).
bool numField(JsonVariantConst v, double& out) {
  if (v.is<double>()) {
    out = v.as<double>();
  } else if (const char* s = v.as<const char*>()) {
    char* end = nullptr;
    out = strtod(s, &end);
    if (end == s) return false;
  } else {
    return false;
  }
  return isfinite(out);
}

bool uintField(JsonVariantConst v, uint32_t maxv, uint32_t& out) {
  if (!v.is<uint32_t>()) return false;
  out = v.as<uint32_t>();
  return out <= maxv;
}

bool coord(double deg, double lim, int32_t& out) {
  if (deg < -lim || deg > lim) return false;
  out = (int32_t)lround(deg * 1e6);
  return true;
}

void readRadio(JsonObjectConst r, McCfgSnapshot& s) {
  double f, bw;
  uint32_t sf, cr;
  if (!numField(r["frequency"], f) || !numField(r["bandwidth"], bw) ||
      !uintField(r["spreading_factor"], 255, sf) || !uintField(r["coding_rate"], 255, cr) ||
      !r["tx_power"].is<int>())
    return;
  // Taken in MHz and kHz, or kHz and Hz from writers that use integers.
  if (f > 1000) f /= 1000;
  if (bw > 1000) bw /= 1000;
  const int tx = r["tx_power"].as<int>();
  if (tx < -128 || tx > 127) return;
  McRadioParams p = {(float)f, (float)bw, (uint8_t)sf, (uint8_t)cr, (int8_t)tx};
  if (!mcRadioValid(p)) return;
  s.radio = p;
  s.has |= MC_CFG_RADIO;
}

void readPosition(JsonObjectConst p, McCfgSnapshot& s) {
  double lat, lon;
  if (!numField(p["latitude"], lat) || !numField(p["longitude"], lon)) return;
  int32_t la, lo;
  if (!coord(lat, 90, la) || !coord(lon, 180, lo) || (la == 0 && lo == 0)) return;
  s.opts.manual_lat = la;
  s.opts.manual_lon = lo;
  s.opts_has |= MC_OPT_POSITION;
}

void readWadamesh(JsonObjectConst w, McCfgSnapshot& s) {
  McMeshOpts& o = s.opts;
  uint32_t u;
  double d;
  if (numField(w["airtime_factor"], d) && d >= 0 && d <= kMcAirtimeMax) {
    o.airtime_factor = (float)d;
    s.opts_has |= MC_OPT_AIRTIME;
  }
  if (numField(w["rx_delay_base"], d) && d >= 0 && d <= kMcRxDelayMax) {
    o.rx_delay_base = (float)d;
    s.opts_has |= MC_OPT_RX_DELAY;
  }
  if (uintField(w["rx_boosted_gain"], 1, u)) {
    o.rx_boost = u != 0;
    s.opts_has |= MC_OPT_RX_BOOST;
  }
  if (uintField(w["multi_acks"], kMcMultiAcksMax, u)) {
    o.multi_acks = (uint8_t)u;
    s.opts_has |= MC_OPT_MULTI_ACKS;
  }
  if (uintField(w["manual_add_contacts"], 255, u)) {
    o.manual_add = u ? 1 : 0;
    s.opts_has |= MC_OPT_MANUAL_ADD;
  }
  if (uintField(w["autoadd_config"], 255, u)) {
    o.autoadd_config = (uint8_t)u;
    s.opts_has |= MC_OPT_AUTOADD_TYPES | MC_OPT_OVERWRITE;
  }
  if (uintField(w["autoadd_max_hops"], kMcAutoAddHopsMax, u)) {
    o.autoadd_max_hops = (uint8_t)u;
    s.opts_has |= MC_OPT_MAX_HOPS;
  }
  if (uintField(w["telemetry_mode_base"], MC_TELEM_ALL, u)) {
    o.telem_base = (uint8_t)u;
    s.opts_has |= MC_OPT_TELEM_BASE;
  }
  if (uintField(w["telemetry_mode_loc"], MC_TELEM_ALL, u)) {
    o.telem_loc = (uint8_t)u;
    s.opts_has |= MC_OPT_TELEM_LOC;
  }
  if (uintField(w["telemetry_mode_env"], MC_TELEM_ALL, u)) {
    o.telem_env = (uint8_t)u;
    s.opts_has |= MC_OPT_TELEM_ENV;
  }
  if (uintField(w["path_hash_mode"], kMcPathHashModeMax, u)) {
    o.path_hash_mode = (uint8_t)u;
    s.opts_has |= MC_OPT_PATH_HASH;
  }
  if (uintField(w["client_repeat"], 1, u)) {
    o.client_repeat = u != 0;
    s.opts_has |= MC_OPT_REPEAT;
  }
  const char* scope = w["region_scope"].as<const char*>();
  if (scope && strlen(scope) <= kMcScopeNameMax) {
    memcpy(o.scope_name, scope, strlen(scope) + 1);
    s.opts_has |= MC_OPT_SCOPE;
  }
  if (uintField(w["advert_loc_policy"], 255, u)) {
    s.share_loc = u != 0;
    s.has |= MC_CFG_SHARE_LOC;
  }
  if (uintField(w["gps_enabled"], 1, u)) {
    s.gps_on = u != 0;
    s.has |= MC_CFG_GPS;
  }
  // 0 is wadamesh's "no PIN set"; a set one is six digits.
  if (uintField(w["ble_pin"], 999999, u) && u >= 100000) {
    s.ble_pin = u;
    s.has |= MC_CFG_BLE_PIN;
  }
}

void readWifi(JsonObjectConst w, McCfgSnapshot& s) {
  const char* ssid = w["ssid"].as<const char*>();
  if (!ssid || !*ssid || strlen(ssid) >= sizeof s.wifi_ssid) return;
  const char* pass = w["password"].as<const char*>();
  if (pass && strlen(pass) >= sizeof s.wifi_pass) return;
  memcpy(s.wifi_ssid, ssid, strlen(ssid) + 1);
  s.has |= MC_CFG_WIFI_SSID;
  if (pass) {
    memcpy(s.wifi_pass, pass, strlen(pass) + 1);
    s.has |= MC_CFG_WIFI_PASS;
  }
}

void readIdentity(JsonObjectConst root, McCfgSnapshot& s) {
  if (!hexField(root["private_key"], s.identity, 64) || isZero(s.identity, 64)) {
    memset(s.identity, 0, sizeof s.identity);
    return;
  }
  s.identity_len = 64;
  // The public key too, as mc_datastore keeps it, when the file has it.
  if (hexField(root["public_key"], s.identity + 64, 32)) s.identity_len = 96;
  else memset(s.identity + 64, 0, 32);
  s.has |= MC_CFG_IDENTITY;
}

bool readChannel(JsonObjectConst c, McBackupChannel& out) {
  memset(&out, 0, sizeof out);
  const char* name = c["name"].as<const char*>();
  if (!name || !*name || strlen(name) >= sizeof out.name) return false;
  const char* hex = c["secret"].as<const char*>();
  if (!hex) return false;
  const size_t n = strlen(hex) / 2;
  if ((n != 16 && n != 32) || !hexField(c["secret"], out.secret, n) || isZero(out.secret, n))
    return false;
  memcpy(out.name, name, strlen(name) + 1);
  out.secret_len = (uint8_t)n;
  return true;
}

bool readContact(JsonObjectConst c, McBackupContact& out) {
  memset(&out, 0, sizeof out);
  if (!hexField(c["public_key"], out.pub_key, 32) || isZero(out.pub_key, 32)) return false;
  uint32_t u;
  if (!uintField(c["type"], MC_ADV_SENSOR, u) || u < MC_ADV_CHAT) return false;
  out.type = (uint8_t)u;
  utf8util::copyTruncate(out.name, sizeof out.name, c["name"].as<const char*>());
  if (uintField(c["flags"], 255, u)) out.flags = (uint8_t)u;
  double lat, lon;
  int32_t la, lo;
  if (numField(c["latitude"], lat) && numField(c["longitude"], lon) && coord(lat, 90, la) &&
      coord(lon, 180, lo)) {
    out.lat = la;
    out.lon = lo;
  }
  if (uintField(c["last_advert"], UINT32_MAX, u)) out.last_advert = u;
  if (uintField(c["last_modified"], UINT32_MAX, u)) out.lastmod = u;
  return true;
}

}  // namespace

bool mcBackupJsonLooksLike(const char* text, size_t len) {
  if (!text) return false;
  size_t i = 0;
  // A UTF-8 byte order mark, then blanks.
  if (len >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF)
    i = 3;
  while (i < len && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) i++;
  return i < len && text[i] == '{';
}

bool mcBackupJsonParse(const char* text, size_t len, McBackup& b) {
  memset(&b, 0, sizeof b);
  if (!mcBackupJsonLooksLike(text, len)) return false;

  // Only the fields read below are kept: the app prefs block can be large.
  JsonDocument filter(MC_JSON_ALLOC);
  for (const char* k : {"name", "public_key", "private_key", "radio_settings",
                        "position_settings", "wadamesh_settings"})
    filter[k] = true;
  filter["app_settings"]["wifi"] = true;
  filter["channels"][0]["name"] = true;
  filter["channels"][0]["secret"] = true;
  for (const char* k : {"type", "name", "public_key", "flags", "latitude", "longitude",
                        "last_advert", "last_modified"})
    filter["contacts"][0][k] = true;

  JsonDocument doc(MC_JSON_ALLOC);
  const auto err = deserializeJson(doc, text, len, ArduinoJson::DeserializationOption::Filter(filter));
  if (err || !doc.is<JsonObjectConst>()) return false;
  JsonObjectConst root = doc.as<JsonObjectConst>();

  McCfgSnapshot& s = b.cfg;
  mcOptsDefaults(s.opts);
  if (const char* name = root["name"].as<const char*>()) {
    if (*name) {
      utf8util::copyTruncate(s.node_name, sizeof s.node_name, name);
      s.has |= MC_CFG_NAME;
    }
  }
  readIdentity(root, s);
  if (root["radio_settings"].is<JsonObjectConst>()) readRadio(root["radio_settings"], s);
  if (root["position_settings"].is<JsonObjectConst>()) readPosition(root["position_settings"], s);
  if (root["wadamesh_settings"].is<JsonObjectConst>()) readWadamesh(root["wadamesh_settings"], s);
  if (root["app_settings"]["wifi"].is<JsonObjectConst>()) readWifi(root["app_settings"]["wifi"], s);

  for (JsonVariantConst v : root["channels"].as<JsonArrayConst>()) {
    if (b.channel_count < kMcBackupMaxChannels && v.is<JsonObjectConst>() &&
        readChannel(v, b.channels[b.channel_count]))
      b.channel_count++;
    else
      b.skipped++;
  }
  for (JsonVariantConst v : root["contacts"].as<JsonArrayConst>()) {
    if (b.contact_count < kMcBackupMaxContacts && v.is<JsonObjectConst>() &&
        readContact(v, b.contacts[b.contact_count]))
      b.contact_count++;
    else
      b.skipped++;
  }
  return s.has != 0 || s.opts_has != 0 || b.channel_count > 0 || b.contact_count > 0;
}
