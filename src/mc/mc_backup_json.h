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

struct McBackup {
  McCfgSnapshot cfg;   // with the channels and contacts; the private key, when present, is cfg.identity
  int skipped;         // channels and contacts left out: malformed or past the caps
};

// Whether text looks like a JSON backup rather than a Camillia settings file.
bool mcBackupJsonLooksLike(const char* text, size_t len);
// Fills b (zeroed first). False when text is not JSON or has neither a name,
// radio settings, a key, channels nor contacts.
bool mcBackupJsonParse(const char* text, size_t len, McBackup& b);
