// SPDX-License-Identifier: GPL-3.0-or-later
// Node settings in NVS (namespace "cmc"). NVS needs no filesystem, so these
// survive a Launcher install.
#pragma once

#include <stdint.h>

struct McPrefs {
  char node_name[32];
  float freq;
  float bw;
  uint8_t sf;
  uint8_t cr;
  int8_t tx_power;
};

// Defaults come from the env's LORA_* flags; default_name when none is saved.
void mcPrefsLoad(McPrefs& out, const char* default_name);
bool mcPrefsSave(const McPrefs& p);
