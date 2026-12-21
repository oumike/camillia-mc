// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_echo.h"

#include <string.h>

namespace {

bool validHashes(uint8_t count, uint8_t size) {
  return size >= 1 && size <= 3 && (int)count * size <= McEchoTracker::kMaxPath;
}

}  // namespace

void McEchoTracker::track(uint32_t fp, const McThreadKey& key, uint32_t seq, bool flood,
                          const uint8_t* path, uint8_t hash_count, uint8_t hash_size) {
  if (fp == 0) return;
  Slot* s = nullptr;
  for (Slot& x : slots_) {
    if (x.fp == fp) s = &x;
  }
  if (!s) {
    s = &slots_[next_];
    next_ = (next_ + 1) % kSlots;
  }
  memset(s, 0, sizeof *s);
  s->fp = fp;
  s->key = key;
  s->seq = seq;
  s->flood = flood;
  if (!flood && path && validHashes(hash_count, hash_size)) {
    s->hash_count = hash_count;
    s->hash_size = hash_size;
    memcpy(s->path, path, (size_t)hash_count * hash_size);
  }
}

bool McEchoTracker::match(uint32_t fp, bool flood, const uint8_t* path, uint8_t hash_count,
                          uint8_t hash_size, McEchoHit& out) const {
  if (fp == 0 || !validHashes(hash_count, hash_size)) return false;
  const Slot* s = nullptr;
  for (const Slot& x : slots_) {
    if (x.fp == fp) s = &x;
  }
  if (!s || s->flood != flood) return false;

  const uint8_t* hop;
  uint8_t sz;
  if (flood) {
    if (hash_count == 0 || !path) return false;
    sz = hash_size;
    hop = path + (size_t)(hash_count - 1) * sz;
  } else {
    // A direct packet keeps the hash size it was sent with.
    if (s->hash_size == 0 || hash_size != s->hash_size || hash_count >= s->hash_count) return false;
    sz = s->hash_size;
    hop = s->path + (size_t)(s->hash_count - hash_count - 1) * sz;
  }
  out.key = s->key;
  out.seq = s->seq;
  memset(out.hop, 0, sizeof out.hop);
  memcpy(out.hop, hop, sz);
  out.hop_sz = sz;
  return true;
}

void McEchoTracker::clear() {
  memset(slots_, 0, sizeof slots_);
  next_ = 0;
}
