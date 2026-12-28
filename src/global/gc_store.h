// SPDX-License-Identifier: GPL-3.0-or-later
// Global's chat history and the names of the people on it. Apart from the mesh
// history (mc_store.h) because its messages are longer and the two must not
// push each other out. Plain C++; used from the UI task only.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "global/gc_proto.h"

struct GcMsg {
  uint32_t seq;   // increases in add order
  uint32_t ts;    // when it arrived or was sent; 0 if no clock
  uint32_t from;
  uint32_t id;
  bool outgoing;
  char sender[kGcNameMax + 1];
  char text[kGcTextMax + 1];
};

// One emoji under a message, and how many people picked it.
constexpr size_t kGcEmojiCap = 16;
struct GcReactionCount {
  char emoji[kGcEmojiCap];
  uint8_t n;
};

class GcStore {
 public:
  static constexpr int kMaxMsgs = 64;
  static constexpr int kMaxNames = 64;
  static constexpr int kMaxReactions = 64;
  static constexpr size_t kMsgBlob = 4 + 4 + 4 + 1 + (kGcNameMax + 1) + (kGcTextMax + 1);
  static constexpr size_t kNameBlob = 4 + (kGcNameMax + 1);
  static constexpr size_t kReactionBlob = 4 + 4 + kGcEmojiCap;
  static constexpr size_t kMaxBlob = 4 + 4 * 2 + kMaxMsgs * kMsgBlob + kMaxNames * kNameBlob +
                                     kMaxReactions * kReactionBlob + 4;

  GcStore() = default;
  ~GcStore();
  GcStore(const GcStore&) = delete;
  GcStore& operator=(const GcStore&) = delete;

  // Takes a decoded packet. True when it added a message; false for a repeat
  // of one we have, for a name, which only updates the table, and for a
  // reaction, which is kept apart and shown under its message (reactions()).
  bool receive(const GcIncoming& in, uint32_t ts);
  bool addOutgoing(uint32_t from, uint32_t id, const char* text, uint32_t ts);
  // Once per person, message and emoji; the oldest goes when full.
  void addReaction(uint32_t from, uint32_t target, const char* emoji);
  // The reactions to a message, first come first; returns how many it filled.
  int reactions(uint32_t target, GcReactionCount* out, int max) const;
  int count() const { return count_; }
  const GcMsg* at(int idx) const;  // 0 = oldest
  int unread() const { return unread_; }
  void markRead();
  // The name a node announced, else "!<id>".
  void nameOf(uint32_t node, char* out, size_t cap) const;

  bool dirty() const { return dirty_; }
  size_t serialize(uint8_t* out, size_t cap);        // 0 if cap too small; clears dirty
  bool deserialize(const uint8_t* in, size_t len);   // false on a bad blob, left empty

 private:
  struct Name {
    uint32_t node;
    uint32_t used;
    char name[kGcNameMax + 1];
  };
  struct Reaction {
    uint32_t target;
    uint32_t from;
    char emoji[kGcEmojiCap];
  };
  bool ensureAlloc();
  void clear();
  GcMsg* push();
  void setName(uint32_t node, const char* name);

  GcMsg* msgs_ = nullptr;
  Name* names_ = nullptr;
  Reaction* reactions_ = nullptr;  // oldest first
  int reaction_count_ = 0;
  int head_ = 0;   // oldest
  int count_ = 0;
  int unread_ = 0;
  uint32_t next_seq_ = 1;
  uint32_t name_clock_ = 0;
  bool dirty_ = false;
};
