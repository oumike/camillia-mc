// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_prefs.h"

#include <Preferences.h>
#include <string.h>

#ifndef LORA_CR
#define LORA_CR 5
#endif

template <typename T>
static T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void mcPrefsLoad(McPrefs& out, const char* default_name) {
  memset(&out, 0, sizeof out);
  strncpy(out.node_name, default_name, sizeof out.node_name - 1);
  out.freq = LORA_FREQ;
  out.bw = LORA_BW;
  out.sf = LORA_SF;
  out.cr = LORA_CR;
  out.tx_power = LORA_TX_POWER;
  out.share_loc = false;
  out.gps_on = true;
  out.ble_on = false;
  out.usb_companion = false;
  out.ble_pin = 0;
  out.pager_1w = false;
  out.pager_high_power = true;
  out.ext_antenna = false;
  out.global_on = true;
  mcOptsDefaults(out.opts);

  Preferences p;
  if (!p.begin("cmc", true)) return;
  if (p.isKey("name")) p.getString("name", out.node_name, sizeof out.node_name);
  out.freq = clampv(p.getFloat("freq", out.freq), 150.0f, 960.0f);
  out.bw = clampv(p.getFloat("bw", out.bw), 7.8f, 500.0f);
  out.sf = clampv<uint8_t>(p.getUChar("sf", out.sf), 5, 12);
  out.cr = clampv<uint8_t>(p.getUChar("cr", out.cr), 5, 8);
  out.tx_power = clampv<int8_t>(p.getChar("tx_power", out.tx_power), -9, LORA_TX_POWER);
  out.share_loc = p.getBool("share_loc", out.share_loc);
  out.gps_on = p.getBool("gps_on", out.gps_on);
  out.ble_on = p.getBool("ble_on", out.ble_on);
  out.usb_companion = p.getBool("usb_comp", out.usb_companion);
  out.ble_pin = p.getUInt("ble_pin", out.ble_pin);
  if (out.ble_pin != 0 && (out.ble_pin < 100000 || out.ble_pin > 999999)) out.ble_pin = 0;
  out.pager_1w = p.getBool("pgr_1w", out.pager_1w);
  out.pager_high_power = p.getBool("pgr_hp", out.pager_high_power);
  out.ext_antenna = p.getBool("ant_ext", out.ext_antenna);
  out.global_on = p.getBool("global_on", out.global_on);
  McMeshOpts& o = out.opts;
  o.manual_add = p.getUChar("man_add", o.manual_add);
  o.autoadd_config = p.getUChar("aa_cfg", o.autoadd_config);
  o.autoadd_max_hops = p.getUChar("aa_hops", o.autoadd_max_hops);
  o.telem_base = p.getUChar("tm_base", o.telem_base);
  o.telem_loc = p.getUChar("tm_loc", o.telem_loc);
  o.telem_env = p.getUChar("tm_env", o.telem_env);
  o.multi_acks = p.getUChar("m_acks", o.multi_acks);
  o.airtime_factor = p.getFloat("af", o.airtime_factor);
  o.rx_delay_base = p.getFloat("rxd", o.rx_delay_base);
  o.rx_boost = p.getBool("rx_boost", o.rx_boost);
  o.client_repeat = p.getBool("c_rep", o.client_repeat);
  o.path_hash_mode = p.getUChar("ph_mode", o.path_hash_mode);
  if (p.isKey("scope_n") && p.getBytesLength("scope_n") == sizeof o.scope_name) p.getBytes("scope_n", o.scope_name, sizeof o.scope_name);
  if (p.isKey("scope_k") && p.getBytesLength("scope_k") == sizeof o.scope_key) p.getBytes("scope_k", o.scope_key, sizeof o.scope_key);
  o.manual_lat = p.getInt("m_lat", o.manual_lat);
  o.manual_lon = p.getInt("m_lon", o.manual_lon);
  mcOptsSanitize(o);
  p.end();
  if (!out.node_name[0]) strncpy(out.node_name, default_name, sizeof out.node_name - 1);
}

bool mcPrefsSave(const McPrefs& in) {
  Preferences p;
  if (!p.begin("cmc", false)) return false;
  bool ok = p.putString("name", in.node_name) > 0;
  ok = p.putFloat("freq", in.freq) > 0 && ok;
  ok = p.putFloat("bw", in.bw) > 0 && ok;
  ok = p.putUChar("sf", in.sf) > 0 && ok;
  ok = p.putUChar("cr", in.cr) > 0 && ok;
  ok = p.putChar("tx_power", in.tx_power) > 0 && ok;
  ok = p.putBool("share_loc", in.share_loc) > 0 && ok;
  ok = p.putBool("gps_on", in.gps_on) > 0 && ok;
  ok = p.putBool("ble_on", in.ble_on) > 0 && ok;
  ok = p.putBool("usb_comp", in.usb_companion) > 0 && ok;
  ok = p.putUInt("ble_pin", in.ble_pin) > 0 && ok;
  ok = p.putBool("pgr_1w", in.pager_1w) > 0 && ok;
  ok = p.putBool("pgr_hp", in.pager_high_power) > 0 && ok;
  ok = p.putBool("ant_ext", in.ext_antenna) > 0 && ok;
  ok = p.putBool("global_on", in.global_on) > 0 && ok;
  const McMeshOpts& o = in.opts;
  ok = p.putUChar("man_add", o.manual_add) > 0 && ok;
  ok = p.putUChar("aa_cfg", o.autoadd_config) > 0 && ok;
  ok = p.putUChar("aa_hops", o.autoadd_max_hops) > 0 && ok;
  ok = p.putUChar("tm_base", o.telem_base) > 0 && ok;
  ok = p.putUChar("tm_loc", o.telem_loc) > 0 && ok;
  ok = p.putUChar("tm_env", o.telem_env) > 0 && ok;
  ok = p.putUChar("m_acks", o.multi_acks) > 0 && ok;
  ok = p.putFloat("af", o.airtime_factor) > 0 && ok;
  ok = p.putFloat("rxd", o.rx_delay_base) > 0 && ok;
  ok = p.putBool("rx_boost", o.rx_boost) > 0 && ok;
  ok = p.putBool("c_rep", o.client_repeat) > 0 && ok;
  ok = p.putUChar("ph_mode", o.path_hash_mode) > 0 && ok;
  ok = p.putBytes("scope_n", o.scope_name, sizeof o.scope_name) > 0 && ok;
  ok = p.putBytes("scope_k", o.scope_key, sizeof o.scope_key) > 0 && ok;
  ok = p.putInt("m_lat", o.manual_lat) > 0 && ok;
  ok = p.putInt("m_lon", o.manual_lon) > 0 && ok;
  p.end();
  return ok;
}

bool mcPrefsExtAntenna() {
  Preferences p;
  if (!p.begin("cmc", true)) return false;
  const bool external = p.getBool("ant_ext", false);
  p.end();
  return external;
}
