// SPDX-License-Identifier: GPL-3.0-or-later
#include "global/gc_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mc/mc_store.h"

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace {

constexpr uint8_t kMagic[4] = {'G', 'C', 'H', 1};  // last byte: version

// PSRAM when there is some: about 20 KB.
void* allocZeroed(size_t n, size_t size) {
#ifdef ESP_PLATFORM
  void* p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p) return p;
#endif
  return calloc(n, size);
}

uint32_t fnv1a(const uint8_t* p, size_t len) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

struct Out {
  uint8_t* p;
  void raw(const void* v, size_t n) { memcpy(p, v, n); p += n; }
  void u8(uint8_t v) { *p++ = v; }
  void u16(uint16_t v) { u8((uint8_t)v); u8((uint8_t)(v >> 8)); }
  void u32(uint32_t v) { u16((uint16_t)v); u16((uint16_t)(v >> 16)); }
};

struct In {
  const uint8_t* p;
  void raw(void* v, size_t n) { memcpy(v, p, n); p += n; }
  uint8_t u8() { return *p++; }
  uint16_t u16() { const uint16_t a = u8(); return (uint16_t)(a | u8() << 8); }
  uint32_t u32() { const uint32_t a = u16(); return a | (uint32_t)u16() << 16; }
};

void copyCapped(char* out, size_t cap, const char* in) {
  const size_t n = mcUtf8Cap(in, cap - 1);
  memcpy(out, in, n);
  out[n] = '\0';
}

}  // namespace

GcStore::~GcStore() {
  free(msgs_);
  free(names_);
}

bool GcStore::ensureAlloc() {
  if (!msgs_) msgs_ = (GcMsg*)allocZeroed(kMaxMsgs, sizeof(GcMsg));
  if (!names_) names_ = (Name*)allocZeroed(kMaxNames, sizeof(Name));
  return msgs_ && names_;
}

void GcStore::clear() {
  head_ = count_ = unread_ = 0;
  if (names_) memset(names_, 0, sizeof(Name) * kMaxNames);
}

const GcMsg* GcStore::at(int idx) const {
  if (idx < 0 || idx >= count_) return nullptr;
  return &msgs_[(head_ + idx) % kMaxMsgs];
}

GcMsg* GcStore::push() {
  GcMsg* m;
  if (count_ < kMaxMsgs) {
    m = &msgs_[(head_ + count_++) % kMaxMsgs];
  } else {
    m = &msgs_[head_];
    head_ = (head_ + 1) % kMaxMsgs;
  }
  memset(m, 0, sizeof *m);
  m->seq = next_seq_++;
  dirty_ = true;
  return m;
}

void GcStore::setName(uint32_t node, const char* name) {
  Name* slot = nullptr;
  for (int i = 0; i < kMaxNames; i++) {
    if (names_[i].node == node) { slot = &names_[i]; break; }
    // A free slot, else the one unused for longest.
    if (!slot || names_[i].used < slot->used) slot = &names_[i];
  }
  slot->used = ++name_clock_;
  if (slot->node == node && !strcmp(slot->name, name)) return;
  slot->node = node;
  copyCapped(slot->name, sizeof slot->name, name);
  // Messages that arrived before the name did show the bare ID; name them.
  for (int i = 0; i < count_; i++) {
    GcMsg& m = msgs_[(head_ + i) % kMaxMsgs];
    if (!m.outgoing && m.from == node && m.sender[0] == '!') {
      copyCapped(m.sender, sizeof m.sender, name);
    }
  }
  dirty_ = true;
}

void GcStore::nameOf(uint32_t node, char* out, size_t cap) const {
  for (int i = 0; names_ && node && i < kMaxNames; i++) {
    if (names_[i].node == node) {
      snprintf(out, cap, "%s", names_[i].name);
      return;
    }
  }
  snprintf(out, cap, "!%08lx", (unsigned long)node);
}

bool GcStore::receive(const GcIncoming& in, uint32_t ts) {
  if (!ensureAlloc() || !in.from) return false;
  if (in.kind == GcIncoming::Kind::Name) {
    setName(in.from, in.text);
    return false;
  }
  for (int i = 0; i < count_; i++) {
    const GcMsg* m = at(i);
    if (m->from == in.from && m->id == in.id) return false;
  }
  GcMsg* m = push();
  m->ts = ts;
  m->from = in.from;
  m->id = in.id;
  nameOf(in.from, m->sender, sizeof m->sender);
  copyCapped(m->text, sizeof m->text, in.text);
  if (unread_ < kMaxMsgs) unread_++;
  for (int i = 0; i < kMaxNames; i++) {
    if (names_[i].node == in.from) names_[i].used = ++name_clock_;
  }
  return true;
}

bool GcStore::addOutgoing(uint32_t from, uint32_t id, const char* text, uint32_t ts) {
  if (!ensureAlloc()) return false;
  GcMsg* m = push();
  m->ts = ts;
  m->from = from;
  m->id = id;
  m->outgoing = true;
  copyCapped(m->text, sizeof m->text, text);
  return true;
}

void GcStore::markRead() {
  if (!unread_) return;
  unread_ = 0;
  dirty_ = true;
}

size_t GcStore::serialize(uint8_t* out, size_t cap) {
  int names = 0;
  for (int i = 0; names_ && i < kMaxNames; i++) names += names_[i].node != 0;
  const size_t need = 4 + 2 + 2 + 2 + count_ * kMsgBlob + names * kNameBlob + 4;
  if (!out || cap < need) return 0;
  Out o{out};
  o.raw(kMagic, 4);
  o.u16((uint16_t)count_);
  o.u16((uint16_t)unread_);
  o.u16((uint16_t)names);
  for (int i = 0; i < count_; i++) {
    const GcMsg* m = at(i);
    o.u32(m->ts);
    o.u32(m->from);
    o.u32(m->id);
    o.u8(m->outgoing);
    o.raw(m->sender, sizeof m->sender);
    o.raw(m->text, sizeof m->text);
  }
  for (int i = 0; names_ && i < kMaxNames; i++) {
    if (!names_[i].node) continue;
    o.u32(names_[i].node);
    o.raw(names_[i].name, sizeof names_[i].name);
  }
  o.u32(fnv1a(out, need - 4));
  dirty_ = false;
  return need;
}

bool GcStore::deserialize(const uint8_t* in, size_t len) {
  if (!ensureAlloc()) return false;
  clear();
  dirty_ = false;
  if (!in || len < 14 || memcmp(in, kMagic, 4)) return false;
  In r{in + 4};
  const int count = r.u16(), unread = r.u16(), names = r.u16();
  if (count > kMaxMsgs || unread > count || names > kMaxNames) return false;
  if (len != 4 + 2 + 2 + 2 + count * kMsgBlob + names * kNameBlob + 4) return false;
  In sum{in + len - 4};
  if (sum.u32() != fnv1a(in, len - 4)) return false;
  for (int i = 0; i < count; i++) {
    GcMsg* m = push();
    m->ts = r.u32();
    m->from = r.u32();
    m->id = r.u32();
    m->outgoing = r.u8() != 0;
    r.raw(m->sender, sizeof m->sender);
    r.raw(m->text, sizeof m->text);
    m->sender[sizeof m->sender - 1] = '\0';
    m->text[sizeof m->text - 1] = '\0';
  }
  for (int i = 0; i < names; i++) {
    names_[i].node = r.u32();
    r.raw(names_[i].name, sizeof names_[i].name);
    names_[i].name[sizeof names_[i].name - 1] = '\0';
    names_[i].used = ++name_clock_;
  }
  unread_ = unread;
  dirty_ = false;
  return true;
}
