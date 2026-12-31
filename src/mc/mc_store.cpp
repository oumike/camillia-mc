// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_store.h"

#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace {

constexpr size_t kMaxText = 160;
constexpr uint8_t kMagic[4] = {'C', 'M', 'S', '2'};
constexpr uint8_t kMagicV1[4] = {'C', 'M', 'S', '1'};  // no repeat fields

bool keyEq(const McThreadKey& a, const McThreadKey& b) {
  if (a.is_channel != b.is_channel) return false;
  if (a.is_channel) return a.channel_idx == b.channel_idx;
  return memcmp(a.pub_prefix, b.pub_prefix, sizeof a.pub_prefix) == 0;
}

McThreadKey normalized(const McThreadKey& k) {
  McThreadKey n{};
  n.is_channel = k.is_channel;
  if (k.is_channel) {
    n.channel_idx = k.channel_idx;
  } else {
    memcpy(n.pub_prefix, k.pub_prefix, sizeof n.pub_prefix);
  }
  return n;
}

// Deadlines are millis() values, which wrap.
bool reached(uint32_t now, uint32_t deadline) { return (int32_t)(now - deadline) >= 0; }

uint32_t fnv1a(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

class Writer {
 public:
  Writer(uint8_t* out, size_t cap) : out_(out), cap_(cap) {}
  void bytes(const void* p, size_t n) {
    if (pos_ + n > cap_) {
      ok_ = false;
      return;
    }
    memcpy(out_ + pos_, p, n);
    pos_ += n;
  }
  void u8(uint8_t v) { bytes(&v, 1); }
  void u16(uint16_t v) {
    uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
    bytes(b, 2);
  }
  void u32(uint32_t v) {
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    bytes(b, 4);
  }
  bool ok() const { return ok_; }
  size_t pos() const { return pos_; }

 private:
  uint8_t* out_;
  size_t cap_;
  size_t pos_ = 0;
  bool ok_ = true;
};

class Reader {
 public:
  Reader(const uint8_t* in, size_t len) : in_(in), len_(len) {}
  bool bytes(void* p, size_t n) {
    if (pos_ + n > len_) return false;
    memcpy(p, in_ + pos_, n);
    pos_ += n;
    return true;
  }
  bool u8(uint8_t& v) { return bytes(&v, 1); }
  bool u16(uint16_t& v) {
    uint8_t b[2];
    if (!bytes(b, 2)) return false;
    v = (uint16_t)(b[0] | (b[1] << 8));
    return true;
  }
  bool u32(uint32_t& v) {
    uint8_t b[4];
    if (!bytes(b, 4)) return false;
    v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
  }
  bool done() const { return pos_ == len_; }

 private:
  const uint8_t* in_;
  size_t len_;
  size_t pos_ = 0;
};

}  // namespace

struct McStore::Slot {
  McMsg m;
  uint32_t deadline;
  bool has_deadline;
};

struct McStore::Thread {
  bool used;
  McThreadKey key;
  uint16_t head;   // index of the oldest slot
  uint16_t count;
  uint16_t unread;
  uint32_t last_seq;
  Slot slots[kMaxPerThread];
};

McStore::McStore() { ensureAlloc(); }

// The store is a global, so the constructor can run before PSRAM is up (the
// ESP32-P4 boards): the allocation then fails and is retried on first use.
bool McStore::ensureAlloc() {
  if (threads_) return true;
  size_t bytes = sizeof(Thread) * kMaxThreads;
#ifdef ESP_PLATFORM
  threads_ = (Thread*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!threads_) threads_ = (Thread*)malloc(bytes);
#else
  threads_ = (Thread*)malloc(bytes);
#endif
  if (!threads_) return false;
  memset(threads_, 0, bytes);
  return true;
}

McStore::~McStore() { free(threads_); }

void McStore::clear() {
  if (threads_) memset(threads_, 0, sizeof(Thread) * kMaxThreads);
  next_seq_ = 1;
}

McStore::Thread* McStore::find(const McThreadKey& key) const {
  if (!threads_) return nullptr;
  for (int i = 0; i < kMaxThreads; i++) {
    if (threads_[i].used && keyEq(threads_[i].key, key)) return &threads_[i];
  }
  return nullptr;
}

McStore::Thread* McStore::findOrCreate(const McThreadKey& key) {
  if (!ensureAlloc()) return nullptr;
  if (Thread* t = find(key)) return t;
  Thread* pick = nullptr;
  for (int i = 0; i < kMaxThreads; i++) {
    Thread& t = threads_[i];
    if (!t.used) {
      pick = &t;
      break;
    }
    if (!pick || t.last_seq < pick->last_seq) pick = &t;
  }
  memset(pick, 0, sizeof *pick);
  pick->used = true;
  pick->key = normalized(key);
  return pick;
}

McStore::Slot* McStore::slotAt(const Thread& t, int idx) const {
  if (idx < 0 || idx >= t.count) return nullptr;
  return const_cast<Slot*>(&t.slots[(t.head + idx) % kMaxPerThread]);
}

bool McStore::ackOf(uint32_t seq, McAck& out) const {
  const Slot* s = findSeq(seq);
  if (!s) return false;
  out = s->m.ack;
  return true;
}

McStore::Slot* McStore::findSeq(uint32_t seq) const {
  if (!threads_ || seq == 0) return nullptr;
  for (int i = 0; i < kMaxThreads; i++) {
    const Thread& t = threads_[i];
    if (!t.used) continue;
    for (int j = 0; j < t.count; j++) {
      Slot* s = slotAt(t, j);
      if (s->m.seq == seq) return s;
    }
  }
  return nullptr;
}

uint32_t McStore::add(const McThreadKey& key, const McMsg& msg) {
  Thread* t = findOrCreate(key);
  if (!t) return 0;
  Slot* s;
  if (t->count < kMaxPerThread) {
    s = &t->slots[(t->head + t->count) % kMaxPerThread];
    t->count++;
  } else {
    s = &t->slots[t->head];
    t->head = (uint16_t)((t->head + 1) % kMaxPerThread);
  }
  memset(s, 0, sizeof *s);
  s->m = msg;
  s->m.sender[sizeof s->m.sender - 1] = '\0';
  s->m.text[sizeof s->m.text - 1] = '\0';
  s->m.seq = next_seq_++;
  if (!msg.outgoing && t->unread < kMaxPerThread) t->unread++;
  if (t->unread > t->count) t->unread = t->count;
  t->last_seq = s->m.seq;
  dirty_ = true;
  return s->m.seq;
}

bool McStore::onAck(uint32_t expected_ack, McThreadKey* key_out, uint32_t* seq_out) {
  if (!threads_) return false;
  for (int i = 0; i < kMaxThreads; i++) {
    const Thread& t = threads_[i];
    if (!t.used) continue;
    for (int j = 0; j < t.count; j++) {
      Slot* s = slotAt(t, j);
      bool waiting = s->m.ack == McAck::Pending || s->m.ack == McAck::Failed;
      if (waiting && s->m.expected_ack == expected_ack) {
        s->m.ack = McAck::Acked;
        s->has_deadline = false;
        dirty_ = true;
        if (key_out) *key_out = t.key;
        if (seq_out) *seq_out = s->m.seq;
        return true;
      }
    }
  }
  return false;
}

bool McStore::addRepeater(uint32_t seq, const uint8_t* hop, uint8_t sz) {
  Slot* s = findSeq(seq);
  if (!s || !hop || sz < 1 || sz > 3 || !s->m.outgoing) return false;
  McMsg& m = s->m;
  if (m.rpt_n > 0 && m.rpt_sz != sz) return false;
  int kept = m.rpt_n < kMaxRepeaterIds ? m.rpt_n : kMaxRepeaterIds;
  for (int i = 0; i < kept; i++) {
    if (memcmp(m.rpt[i], hop, sz) == 0) return false;
  }
  if (m.rpt_n == 255) return false;
  if (m.rpt_n < kMaxRepeaterIds) {
    memset(m.rpt[m.rpt_n], 0, sizeof m.rpt[0]);
    memcpy(m.rpt[m.rpt_n], hop, sz);
  }
  m.rpt_sz = sz;
  m.rpt_n++;
  dirty_ = true;
  return true;
}

void McStore::setDeadline(uint32_t seq, uint32_t deadline_ms) {
  if (Slot* s = findSeq(seq)) {
    s->deadline = deadline_ms;
    s->has_deadline = true;
  }
}

int McStore::tick(uint32_t now_ms, McDue* out, int max_out, int* failed_out) {
  if (failed_out) *failed_out = 0;
  if (!threads_) return 0;
  int n = 0;
  for (int i = 0; i < kMaxThreads; i++) {
    const Thread& t = threads_[i];
    if (!t.used) continue;
    for (int j = 0; j < t.count; j++) {
      Slot* s = slotAt(t, j);
      if (s->m.ack != McAck::Pending || !s->has_deadline || !reached(now_ms, s->deadline)) continue;
      if (s->m.attempt + 1 >= kMaxAttempts) {
        s->m.ack = McAck::Failed;
        s->has_deadline = false;
        dirty_ = true;
        if (failed_out) (*failed_out)++;
      } else if (n < max_out) {
        out[n].key = t.key;
        out[n].seq = s->m.seq;
        out[n].attempt = s->m.attempt;
        n++;
        s->has_deadline = false;
      }
    }
  }
  return n;
}

bool McStore::rearm(uint32_t seq, uint8_t attempt, uint32_t expected_ack, uint32_t deadline_ms) {
  Slot* s = findSeq(seq);
  if (!s) return false;
  s->m.attempt = attempt;
  s->m.expected_ack = expected_ack;
  s->m.ack = McAck::Pending;
  s->deadline = deadline_ms;
  s->has_deadline = true;
  dirty_ = true;
  return true;
}

int McStore::count(const McThreadKey& key) const {
  const Thread* t = find(key);
  return t ? t->count : 0;
}

const McMsg* McStore::at(const McThreadKey& key, int idx) const {
  const Thread* t = find(key);
  if (!t) return nullptr;
  Slot* s = slotAt(*t, idx);
  return s ? &s->m : nullptr;
}

int McStore::unread(const McThreadKey& key) const {
  const Thread* t = find(key);
  return t ? t->unread : 0;
}

void McStore::markRead(const McThreadKey& key) {
  Thread* t = find(key);
  if (t && t->unread) {
    t->unread = 0;
    dirty_ = true;
  }
}

int McStore::unreadDmTotal() const {
  if (!threads_) return 0;
  int n = 0;
  for (int i = 0; i < kMaxThreads; i++) {
    if (threads_[i].used && !threads_[i].key.is_channel) n += threads_[i].unread;
  }
  return n;
}

int McStore::dmThreads(McThreadKey* out, int max_out) const {
  if (!threads_ || !out || max_out <= 0) return 0;
  const Thread* picked[kMaxThreads];
  int n = 0;
  for (int i = 0; i < kMaxThreads; i++) {
    const Thread& t = threads_[i];
    if (!t.used || t.key.is_channel || t.count == 0) continue;
    // Insertion sort on last_seq, newest first; at most kMaxThreads entries.
    int j = n++;
    while (j > 0 && picked[j - 1]->last_seq < t.last_seq) {
      picked[j] = picked[j - 1];
      j--;
    }
    picked[j] = &t;
  }
  if (n > max_out) n = max_out;
  for (int i = 0; i < n; i++) out[i] = picked[i]->key;
  return n;
}

void McStore::forgetThread(const McThreadKey& key) {
  if (Thread* t = find(key)) {
    memset(t, 0, sizeof *t);
    dirty_ = true;
  }
}

void McStore::forgetContact(const uint8_t pub_prefix[6]) {
  McThreadKey k{};
  memcpy(k.pub_prefix, pub_prefix, sizeof k.pub_prefix);
  forgetThread(k);
}

// Layout (little-endian): "CMS2", next_seq u32, threads u16, then per thread
// key (8 bytes), count u16, unread u16, last_seq u32 and its messages oldest
// first, each ending in rpt_n u8, rpt_sz u8, rpt 8x3 bytes; FNV-1a u32 of
// everything before it at the end. "CMS1" is the same without the rpt fields.
size_t McStore::serialize(uint8_t* out, size_t cap) {
  if (!threads_) return 0;
  Writer w(out, cap);
  w.bytes(kMagic, sizeof kMagic);
  w.u32(next_seq_);
  uint16_t used = 0;
  for (int i = 0; i < kMaxThreads; i++) used += threads_[i].used ? 1 : 0;
  w.u16(used);
  // The most messages per thread that fit in cap.
  int keep = kMaxPerThread;
  for (; keep > 0; keep--) {
    size_t need = sizeof kMagic + 4 + 2 + 4;
    for (int i = 0; i < kMaxThreads; i++) {
      const Thread& t = threads_[i];
      if (t.used) need += kThreadBlob + (size_t)(t.count < keep ? t.count : keep) * kMsgBlob;
    }
    if (need <= cap) break;
  }
  for (int i = 0; i < kMaxThreads && w.ok(); i++) {
    const Thread& t = threads_[i];
    if (!t.used) continue;
    const int n = t.count < keep ? t.count : keep;
    w.u8(t.key.is_channel ? 1 : 0);
    w.u8(t.key.channel_idx);
    w.bytes(t.key.pub_prefix, sizeof t.key.pub_prefix);
    w.u16((uint16_t)n);
    w.u16((uint16_t)(t.unread < n ? t.unread : n));
    w.u32(t.last_seq);
    for (int j = t.count - n; j < t.count; j++) {
      const McMsg& m = slotAt(t, j)->m;
      w.u32(m.ts);
      w.u32(m.seq);
      w.u8(m.outgoing ? 1 : 0);
      w.u8((uint8_t)m.ack);
      w.u32(m.expected_ack);
      w.u8(m.attempt);
      w.u8(m.hops);
      w.bytes(m.sender, sizeof m.sender);
      w.bytes(m.text, sizeof m.text);
      w.u8(m.rpt_n);
      w.u8(m.rpt_sz);
      w.bytes(m.rpt, sizeof m.rpt);
    }
  }
  if (!w.ok()) return 0;
  w.u32(fnv1a(out, w.pos()));
  if (!w.ok()) return 0;
  dirty_ = false;
  return w.pos();
}

bool McStore::deserialize(const uint8_t* in, size_t len) {
  ensureAlloc();
  clear();
  dirty_ = false;
  if (!threads_ || len < sizeof kMagic + 4 + 2 + 4) return false;
  size_t body = len - 4;
  uint32_t sum = (uint32_t)in[body] | ((uint32_t)in[body + 1] << 8) |
                 ((uint32_t)in[body + 2] << 16) | ((uint32_t)in[body + 3] << 24);
  if (fnv1a(in, body) != sum) return false;
  bool v2 = memcmp(in, kMagic, sizeof kMagic) == 0;
  if (!v2 && memcmp(in, kMagicV1, sizeof kMagicV1) != 0) return false;

  Reader r(in + sizeof kMagic, body - sizeof kMagic);
  uint32_t next_seq;
  uint16_t used;
  bool ok = r.u32(next_seq) && r.u16(used) && used <= kMaxThreads;
  for (int i = 0; ok && i < used; i++) {
    Thread& t = threads_[i];
    uint8_t is_channel;
    ok = r.u8(is_channel) && r.u8(t.key.channel_idx) &&
         r.bytes(t.key.pub_prefix, sizeof t.key.pub_prefix) && r.u16(t.count) &&
         r.u16(t.unread) && r.u32(t.last_seq) && is_channel <= 1 &&
         t.count <= kMaxPerThread && t.unread <= t.count;
    if (!ok) break;
    t.used = true;
    t.key.is_channel = is_channel == 1;
    t.key = normalized(t.key);
    for (int j = 0; ok && j < t.count; j++) {
      McMsg& m = t.slots[j].m;
      uint8_t outgoing = 0, ack = 0;
      ok = r.u32(m.ts) && r.u32(m.seq) && r.u8(outgoing) && r.u8(ack) &&
           r.u32(m.expected_ack) && r.u8(m.attempt) && r.u8(m.hops) &&
           r.bytes(m.sender, sizeof m.sender) && r.bytes(m.text, sizeof m.text) &&
           outgoing <= 1 && ack <= (uint8_t)McAck::Failed && m.seq < next_seq;
      if (ok && v2) {
        ok = r.u8(m.rpt_n) && r.u8(m.rpt_sz) && r.bytes(m.rpt, sizeof m.rpt) && m.rpt_sz <= 3;
      }
      m.outgoing = outgoing == 1;
      m.ack = (McAck)ack;
      // A Pending message's retries did not survive the reboot.
      if (m.ack == McAck::Pending) m.ack = McAck::Failed;
      m.sender[sizeof m.sender - 1] = '\0';
      m.text[sizeof m.text - 1] = '\0';
    }
  }
  if (!ok || !r.done()) {
    clear();
    return false;
  }
  next_seq_ = next_seq;
  return true;
}

size_t mcHistoryBudget(size_t fs_total) {
  // Two copies each of 350 contacts (about 53 KB), the Global channel (22 KB)
  // and the channels (3 KB), plus LittleFS's own blocks.
  static constexpr size_t kReserve = 176 * 1024;
  if (fs_total <= kReserve) return 0;
  const size_t half = (fs_total - kReserve) / 2;
  return half < McStore::kMaxBlob ? half : McStore::kMaxBlob;
}

size_t mcUtf8Cap(const char* in, size_t max_bytes) {
  size_t len = strlen(in);
  if (len <= max_bytes) return len;
  size_t i = max_bytes;
  while (i > 0 && ((uint8_t)in[i] & 0xC0) == 0x80) i--;
  return i;
}

size_t mcUtf8InsertFits(size_t cur_len, const char* ins, size_t cap) {
  if (!ins || cur_len >= cap) return 0;
  return mcUtf8Cap(ins, cap - cur_len);
}

size_t mcChannelTextCap(size_t node_name_len) {
  size_t prefix = node_name_len + 2;
  return prefix >= kMaxText ? 0 : kMaxText - prefix;
}
