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
  p.end();
  return ok;
}
