// SPDX-License-Identifier: GPL-3.0-or-later
// Node settings in NVS (namespace "cmc"), one key each, so a field added
// later reads its default on a device that saved before it existed. NVS needs
// no filesystem, so these survive a Launcher install.
#pragma once

#include <stdint.h>

#include "mc/mc_opts.h"

struct McPrefs {
  char node_name[32];
  float freq;
  float bw;
  uint8_t sf;
  uint8_t cr;
  int8_t tx_power;
  // Put our GPS position in adverts (companion_radio's advert_loc_policy).
  bool share_loc;
  // The GPS receiver is powered and parsed.
  bool gps_on;
  // Companion link (MeshCore phone app). Both off by default: BLE costs heap
  // and power, and USB framing would clutter the serial log.
  bool ble_on;
  bool usb_companion;
  // 6-digit BLE pairing PIN; 0 = not chosen yet (the companion picks a random
  // one on first use and saves it).
  uint32_t ble_pin;
  // Mesh Deck with a LoRa Pager: which one (the radio cannot tell them apart),
  // and whether the 1W may use its full output.
  bool pager_1w;
  bool pager_high_power;
  // T-Display P4: the radio on the external socket rather than the on-board
  // antenna. Never exported: a restored backup must not select an empty socket.
  bool ext_antenna;
  // The internet-only Global channel (src/global/gc_chat.h).
  bool global_on;
  // Contacts, telemetry and advanced mesh options (stock NodePrefs).
  McMeshOpts opts;
};

// Defaults come from the env's LORA_* flags; default_name when none is saved.
void mcPrefsLoad(McPrefs& out, const char* default_name);
bool mcPrefsSave(const McPrefs& p);
// ext_antenna alone, for the radio bring-up that runs before the mesh loads the
// rest: the antenna is chosen before the radio can transmit.
bool mcPrefsExtAntenna();
