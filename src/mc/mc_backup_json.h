// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the JSON backup wadamesh writes (meshcore-backup*.json), which is the
// MeshCore phone app's backup with a wadamesh_settings block and Wi-Fi added:
// see wadamesh's MyMesh::uiExportBackup. A stock app backup has the same
// shape without those, and loads the same way. Arduino-free, so the host tests
// drive it.
//
// Everything in the file is untrusted: a field that is missing, the wrong
// type or out of range is left out (of s.has, or the lists) rather than
// failing the whole file.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc/mc_cfg_text.h"

static constexpr int kMcBackupMaxChannels = 40;   // MAX_GROUP_CHANNELS
static constexpr int kMcBackupMaxContacts = 350;  // MAX_CONTACTS

struct McBackupChannel {
  char name[32];
  uint8_t secret[32];
  uint8_t secret_len;  // 16 or 32
};

struct McBackupContact {
  uint8_t pub_key[32];
  char name[32];
  uint8_t type;   // MC_ADV_*
  uint8_t flags;
  int32_t lat, lon;  // degrees x 1e6
  uint32_t last_advert, lastmod;
};

struct McBackup {
  McCfgSnapshot cfg;   // the private key, when present, is cfg.identity
  McBackupChannel channels[kMcBackupMaxChannels];
  int channel_count;
  McBackupContact contacts[kMcBackupMaxContacts];
  int contact_count;
  int skipped;         // channels and contacts left out: malformed or past the caps
};

// Whether text looks like a JSON backup rather than a Camillia settings file.
bool mcBackupJsonLooksLike(const char* text, size_t len);
// Fills b (zeroed first). False when text is not JSON or has neither a name,
// radio settings, a key, channels nor contacts.
bool mcBackupJsonParse(const char* text, size_t len, McBackup& b);
