// SPDX-License-Identifier: GPL-3.0-or-later
// "Repeats heard": the repeaters we hear re-broadcasting a message we sent.
//
// A packet's hash covers its payload type and payload but not its path, so a
// repeater's copy hashes the same as what we sent. McMesh fingerprints each
// text it sends (track()) and tests every TXT_MSG / GRP_TXT it hears against
// the recent sends (match()), which also says which repeater sent the copy:
//   flood:  each repeater appends its hash, so it is the last one in the path;
//   direct: each repeater drops itself from the front of the remaining path,
//           so it is the hop just before what is left of the path we sent.
// Same approach as meshcomod's companion example (MyMesh::logRxRaw).
// Plain C++ (no Arduino, no meshcomod) so it runs under the host tests.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc/mc_store.h"

struct McEchoHit {
  McThreadKey key;
  uint32_t seq;
  uint8_t hop[3];    // the repeater's path hash (hop_sz bytes used)
  uint8_t hop_sz;
};

class McEchoTracker {
 public:
  static constexpr int kSlots = 16;      // sends we still listen for
  static constexpr int kMaxPath = 64;    // meshcomod's MAX_PATH_SIZE

  // fp is non-zero. path holds hash_count hashes of hash_size bytes: the
  // route of a direct send; ignored for a flood. A second track() of the same
  // fp moves it to the new message.
  void track(uint32_t fp, const McThreadKey& key, uint32_t seq, bool flood,
             const uint8_t* path, uint8_t hash_count, uint8_t hash_size);
  // A heard packet with fingerprint fp and its own route. False when it is not
  // a copy of a recent send, or the repeater cannot be told.
  bool match(uint32_t fp, bool flood, const uint8_t* path, uint8_t hash_count,
             uint8_t hash_size, McEchoHit& out) const;
  void clear();

 private:
  struct Slot {
    uint32_t fp;
    McThreadKey key;
    uint32_t seq;
    bool flood;
    uint8_t hash_count;
    uint8_t hash_size;
    uint8_t path[kMaxPath];
  };
  Slot slots_[kSlots] = {};
  int next_ = 0;
};
