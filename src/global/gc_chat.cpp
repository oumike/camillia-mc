// SPDX-License-Identifier: GPL-3.0-or-later
#include "global/gc_chat.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <string.h>

#include "config.h"
#include "global/gc_client.h"
#include "global/gc_store.h"
#include "mc/mc_mesh.h"

static const char* kFile = "/cmc/global.bin";
static const char* kTmp = "/cmc/global.bin.tmp";
static constexpr uint32_t kSaveDelayMs = 10000;

static GcStore s_store;
static uint32_t s_node = 0;
static bool s_ready = false;
static uint32_t s_dirty_ms = 0;  // when the unsaved change was first seen; 0 = none

static uint8_t* allocBlob() {
  void* p = heap_caps_malloc(GcStore::kMaxBlob, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return (uint8_t*)(p ? p : malloc(GcStore::kMaxBlob));
}

void gcBegin() {
  s_node = gcNodeId(the_mesh.identity().pub_key, PUB_KEY_SIZE);
  s_ready = true;
  if (!LittleFS.exists(kFile)) return;
  File f = LittleFS.open(kFile, "r");
  uint8_t* buf = f ? allocBlob() : nullptr;
  const size_t len = f ? f.size() : 0;
  if (buf && len <= GcStore::kMaxBlob && f.read(buf, len) == len) s_store.deserialize(buf, len);
  free(buf);
}

void gcSaveNow() {
  if (!s_ready || !s_store.dirty()) return;
  s_dirty_ms = 0;
  uint8_t* buf = allocBlob();
  if (!buf) return;
  const size_t len = s_store.serialize(buf, GcStore::kMaxBlob);
  File f = LittleFS.open(kTmp, "w");
  const bool ok = f && len && f.write(buf, len) == len;
  if (f) f.close();
  free(buf);
  if (ok) LittleFS.rename(kTmp, kFile);
  else LittleFS.remove(kTmp);
}

bool gcEnabled() { return GLOBAL_CHANNEL_ENABLED && s_ready && the_mesh.globalEnabled(); }

bool gcConnected() { return gcClientConnected(); }

bool gcService(bool& new_message) {
  new_message = false;
  if (!s_ready) return false;
  char name[kGcNameMax + 1];
  the_mesh.nodeName(name, sizeof name);
  gcClientConfigure(gcEnabled(), s_node, name);

  bool changed = false;
  static GcIncoming in;
  for (int i = 0; i < 8 && gcClientPoll(in); i++) {
    if (!gcEnabled()) continue;
    if (s_store.receive(in, the_mesh.rtcNow())) new_message = true;
    changed = true;  // a name may retitle messages already shown
  }

  if (s_store.dirty()) {
    const uint32_t now = millis();
    if (!s_dirty_ms) s_dirty_ms = now | 1;
    if ((uint32_t)(now - s_dirty_ms) >= kSaveDelayMs) gcSaveNow();
  }
  return changed;
}

bool chatIsGlobal(const McThreadKey& key) {
  return key.is_channel && key.channel_idx == (uint8_t)CHAN_GLOBAL;
}

int chatMsgCount(const McThreadKey& key) {
  return chatIsGlobal(key) ? s_store.count() : the_mesh.msgCount(key);
}

bool chatMsgAt(const McThreadKey& key, int idx, ChatMsg& out) {
  out.global = chatIsGlobal(key);
  out.global_id = 0;
  out.reaction_n = 0;
  if (!out.global) return the_mesh.msgAt(key, idx, out);
  const GcMsg* m = s_store.at(idx);
  if (!m) return false;
  static_cast<McMsg&>(out) = McMsg{};
  out.ts = m->ts;
  out.seq = m->seq;
  out.outgoing = m->outgoing;
  out.ack = McAck::None;
  out.hops = 0xFF;
  strlcpy(out.sender, m->sender, sizeof out.sender);
  strlcpy(out.long_text, m->text, sizeof out.long_text);
  out.global_id = m->id;
  out.reaction_n = s_store.reactions(m->id, out.reaction, ChatMsg::kMaxReactions);
  return true;
}

int chatUnread(const McThreadKey& key) {
  return chatIsGlobal(key) ? s_store.unread() : the_mesh.unread(key);
}

void chatMarkRead(const McThreadKey& key) {
  if (chatIsGlobal(key)) s_store.markRead();
  else the_mesh.markRead(key);
}

size_t chatTextCap(const McThreadKey& key) {
  return chatIsGlobal(key) ? kGcSendCap : the_mesh.channelTextCap();
}

static uint32_t newId() {
  const uint32_t id = esp_random();
  return id ? id : 1;
}

bool chatSend(const McThreadKey& key, const char* text) {
  if (!chatIsGlobal(key)) return the_mesh.sendChannelText(key.channel_idx, text);
  if (!gcEnabled()) return false;
  const uint32_t id = newId();
  if (!gcClientSend(id, text)) return false;
  s_store.addOutgoing(s_node, id, text, the_mesh.rtcNow());
  return true;
}

bool chatReact(uint32_t global_id, const char* emoji) {
  if (!gcEnabled() || !global_id) return false;
  if (!gcClientSend(newId(), emoji, global_id)) return false;
  s_store.addReaction(s_node, global_id, emoji);
  return true;
}
