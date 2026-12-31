// SPDX-License-Identifier: GPL-3.0-or-later
// Record layouts match wadamesh's /contacts3 and /channels2 files.
#include "mc/mc_datastore.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <nvs.h>
#include <string.h>

static const char* kIdentity = "/cmc/identity";
static const char* kContacts = "/cmc/contacts";
static const char* kChannels = "/cmc/channels";
static const char* kIdNvsNs = "cmc_id";

static bool idNvsRead(uint8_t* buf, size_t cap, size_t* len) {
  nvs_handle_t h;
  if (nvs_open(kIdNvsNs, NVS_READONLY, &h) != ESP_OK) return false;
  size_t n = cap;
  bool ok = nvs_get_blob(h, "main", buf, &n) == ESP_OK && n > 0;
  nvs_close(h);
  if (ok) *len = n;
  return ok;
}

static void idNvsWrite(const uint8_t* buf, size_t len) {
  nvs_handle_t h;
  if (nvs_open(kIdNvsNs, NVS_READWRITE, &h) != ESP_OK) return;
  if (nvs_set_blob(h, "main", buf, len) == ESP_OK) nvs_commit(h);
  nvs_close(h);
}

bool McDataStore::begin() {
  // The Arduino default label is "spiffs"; our partition is "littlefs".
  mounted_ = LittleFS.begin(true, "/littlefs", 10, "littlefs");
  if (mounted_ && !LittleFS.exists("/cmc")) LittleFS.mkdir("/cmc");
  // A save interrupted after its .tmp was written but before the rename.
  if (mounted_) {
    const char* files[] = {kIdentity, kContacts, kChannels, "/cmc/history.bin", "/cmc/global.bin"};
    for (const char* f : files) {
      char tmp[48];
      snprintf(tmp, sizeof tmp, "%s.tmp", f);
      if (!LittleFS.exists(tmp)) continue;
      if (!LittleFS.exists(f)) {
        LittleFS.rename(tmp, f);
      } else {
        LittleFS.remove(tmp);
      }
    }
  }
  return mounted_;
}

size_t McDataStore::totalBytes() const { return mounted_ ? LittleFS.totalBytes() : 0; }

void McDataStore::eraseAll() {
  if (!mounted_) return;
  File dir = LittleFS.open("/cmc");
  if (!dir || !dir.isDirectory()) return;
  char paths[16][48];
  int n = 0;
  // Collected first: removing while the directory is open skips entries.
  for (File f = dir.openNextFile(); f && n < 16; f = dir.openNextFile()) {
    if (!f.isDirectory()) snprintf(paths[n++], sizeof paths[0], "/cmc/%s", f.name());
    f.close();
  }
  dir.close();
  for (int i = 0; i < n; i++) LittleFS.remove(paths[i]);
}

size_t McDataStore::readFile(const char* path, uint8_t* buf, size_t cap) {
  if (!mounted_ || !LittleFS.exists(path)) return 0;
  File f = LittleFS.open(path, "r");
  if (!f) return 0;
  size_t n = f.size() <= cap ? f.read(buf, f.size()) : 0;
  f.close();
  return n;
}

bool McDataStore::writeFileAtomic(const char* path, const uint8_t* data, size_t len) {
  if (!mounted_) return false;
  char tmp[48];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  File f = LittleFS.open(tmp, "w");
  if (!f) return false;
  bool ok = f.write(data, len) == len;
  f.close();
  if (!ok) {
    LittleFS.remove(tmp);
    return false;
  }
  // LittleFS rename replaces an existing target atomically.
  return LittleFS.rename(tmp, path);
}

// LocalIdentity::readFrom(buf, len) takes the private key alone or private + public.
static bool readIdentity(mesh::LocalIdentity& id, const uint8_t* buf, size_t len) {
  if (len != PRV_KEY_SIZE && len != PRV_KEY_SIZE + PUB_KEY_SIZE) return false;
  id.readFrom(buf, len);
  return true;
}

// The identity file is the main copy; NVS holds a second one so a missing or
// reformatted filesystem (or a Launcher install) keeps the node's key.
bool McDataStore::loadIdentity(mesh::LocalIdentity& id) {
  uint8_t buf[128];
  size_t n = readFile(kIdentity, buf, sizeof buf);
  uint8_t copy[128];
  size_t copy_len = 0;
  bool have_copy = idNvsRead(copy, sizeof copy, &copy_len);
  if (readIdentity(id, buf, n)) {
    if (!have_copy) idNvsWrite(buf, n);
    return true;
  }
  if (have_copy && readIdentity(id, copy, copy_len)) {
    if (mounted_) writeFileAtomic(kIdentity, copy, copy_len);
    return true;
  }
  return false;
}

bool McDataStore::saveIdentity(const mesh::LocalIdentity& id) {
  uint8_t buf[128];
  mesh::LocalIdentity tmp = id;
  size_t n = tmp.writeTo(buf, sizeof buf);
  if (n == 0) return false;
  idNvsWrite(buf, n);
  return writeFileAtomic(kIdentity, buf, n) || !mounted_;
}

void McDataStore::loadContacts(BaseChatMesh& mesh) {
  if (!mounted_ || !LittleFS.exists(kContacts)) return;
  File file = LittleFS.open(kContacts, "r");
  if (!file) return;
  while (true) {
    ContactInfo c;
    memset(&c, 0, sizeof c);
    uint8_t pub_key[32];
    uint8_t unused;
    bool ok = file.read(pub_key, 32) == 32;
    ok = ok && file.read((uint8_t*)c.name, 32) == 32;
    ok = ok && file.read(&c.type, 1) == 1;
    ok = ok && file.read(&c.flags, 1) == 1;
    ok = ok && file.read(&unused, 1) == 1;
    ok = ok && file.read((uint8_t*)&c.sync_since, 4) == 4;
    ok = ok && file.read(&c.out_path_len, 1) == 1;
    ok = ok && file.read((uint8_t*)&c.last_advert_timestamp, 4) == 4;
    ok = ok && file.read(c.out_path, 64) == 64;
    ok = ok && file.read((uint8_t*)&c.lastmod, 4) == 4;
    ok = ok && file.read((uint8_t*)&c.gps_lat, 4) == 4;
    ok = ok && file.read((uint8_t*)&c.gps_lon, 4) == 4;
    if (!ok) break;
    if (c.type == ADV_TYPE_NONE || !c.name[0]) continue;
    c.name[sizeof c.name - 1] = '\0';
    c.id = mesh::Identity(pub_key);
    if (!mesh.addContact(c)) break;  // table full
  }
  file.close();
}

bool McDataStore::saveContacts(BaseChatMesh& mesh) {
  if (!mounted_) return false;
  char tmp[48];
  snprintf(tmp, sizeof tmp, "%s.tmp", kContacts);
  File file = LittleFS.open(tmp, "w");
  if (!file) return false;
  bool ok = true;
  uint8_t unused = 0;
  ContactInfo c;
  for (int i = 0; ok && mesh.getContactByIdx(i, c); i++) {
    ok = file.write(c.id.pub_key, 32) == 32;
    ok = ok && file.write((const uint8_t*)c.name, 32) == 32;
    ok = ok && file.write(&c.type, 1) == 1;
    ok = ok && file.write(&c.flags, 1) == 1;
    ok = ok && file.write(&unused, 1) == 1;
    ok = ok && file.write((const uint8_t*)&c.sync_since, 4) == 4;
    ok = ok && file.write(&c.out_path_len, 1) == 1;
    ok = ok && file.write((const uint8_t*)&c.last_advert_timestamp, 4) == 4;
    ok = ok && file.write(c.out_path, 64) == 64;
    ok = ok && file.write((const uint8_t*)&c.lastmod, 4) == 4;
    ok = ok && file.write((const uint8_t*)&c.gps_lat, 4) == 4;
    ok = ok && file.write((const uint8_t*)&c.gps_lon, 4) == 4;
  }
  file.close();
  if (!ok) {
    LittleFS.remove(tmp);
    return false;
  }
  return LittleFS.rename(tmp, kContacts);
}

// Every slot is saved, empty ones included, so a channel keeps its index.
bool McDataStore::loadChannels(BaseChatMesh& mesh) {
  if (!mounted_ || !LittleFS.exists(kChannels)) return false;
  File file = LittleFS.open(kChannels, "r");
  if (!file) return false;
  for (int idx = 0; idx < MAX_GROUP_CHANNELS; idx++) {
    ChannelDetails ch;
    memset(&ch, 0, sizeof ch);
    uint8_t unused[4];
    bool ok = file.read(unused, 4) == 4;
    ok = ok && file.read((uint8_t*)ch.name, 32) == 32;
    ok = ok && file.read(ch.channel.secret, 32) == 32;
    if (!ok) break;
    ch.name[sizeof ch.name - 1] = '\0';
    mesh.setChannel(idx, ch);
  }
  file.close();
  return true;
}

bool McDataStore::saveChannels(BaseChatMesh& mesh) {
  if (!mounted_) return false;
  static uint8_t buf[MAX_GROUP_CHANNELS * 68];
  size_t n = 0;
  for (int idx = 0; idx < MAX_GROUP_CHANNELS; idx++) {
    ChannelDetails ch;
    memset(&ch, 0, sizeof ch);
    mesh.getChannel(idx, ch);
    memset(buf + n, 0, 4);
    memcpy(buf + n + 4, ch.name, 32);
    memcpy(buf + n + 36, ch.channel.secret, 32);
    n += 68;
  }
  return writeFileAtomic(kChannels, buf, n);
}
