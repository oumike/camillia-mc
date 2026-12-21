// SPDX-License-Identifier: GPL-3.0-or-later
// Identity, contacts, channels and history on the internal LittleFS partition
// (label "littlefs"), under /cmc. Adapted from wadamesh src/DataStore.*
// (GPL-3.0, ALLFATHER-BV/wadamesh).
//
// A Launcher install has no filesystem partition. Then mounted() is false,
// every file operation fails softly, and the identity still persists through
// its NVS copy.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <Identity.h>
#include <helpers/BaseChatMesh.h>

class McDataStore {
 public:
  bool begin();
  bool mounted() const { return mounted_; }

  bool loadIdentity(mesh::LocalIdentity& id);
  bool saveIdentity(const mesh::LocalIdentity& id);

  // Contacts are added to the mesh with addContact; channels fill slots by index.
  void loadContacts(BaseChatMesh& mesh);
  bool saveContacts(BaseChatMesh& mesh);
  bool loadChannels(BaseChatMesh& mesh);   // false when there is no channels file
  bool saveChannels(BaseChatMesh& mesh);

  // Deletes every file under /cmc (factory reset). The NVS copy of the
  // identity goes with cfgFactoryEraseNvs().
  void eraseAll();

  // Whole-file blobs, written to <path>.tmp and renamed into place.
  size_t readFile(const char* path, uint8_t* buf, size_t cap);
  bool writeFileAtomic(const char* path, const uint8_t* data, size_t len);

 private:
  bool mounted_ = false;
};
