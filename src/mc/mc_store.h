// SPDX-License-Identifier: GPL-3.0-or-later
// Message history for channels and DMs, with the ACK state of sent DMs.
// Plain C++ (no Arduino, no meshcomod) so it runs under the host tests.
// Not thread-safe: McMesh guards every call with one mutex.
#pragma once

#include <stddef.h>
#include <stdint.h>

enum class McAck : uint8_t { None, Pending, Acked, Failed };

// A channel thread uses channel_idx; a DM thread uses the contact's 6-byte
// public-key prefix. The unused field is ignored when comparing keys.
struct McThreadKey {
  bool is_channel;
  uint8_t channel_idx;
  uint8_t pub_prefix[6];
};

struct McMsg {
  uint32_t ts;            // sender's timestamp; 0 if no clock
  uint32_t seq;           // assigned by add(); increases in add order
  bool outgoing;
  McAck ack;
  uint32_t expected_ack;
  uint8_t attempt;        // 0 = first send
  uint8_t hops;
  char sender[32];
  char text[161];
  // Repeaters heard re-broadcasting a message we sent (see mc_echo.h).
  // rpt_n counts each one once; the first kMaxRepeaterIds IDs are kept, each
  // rpt_sz bytes of the repeater's path hash.
  uint8_t rpt_n;
  uint8_t rpt_sz;
  uint8_t rpt[8][3];
};

// A sent DM whose ACK deadline passed with attempts left: resend it.
struct McDue {
  McThreadKey key;
  uint32_t seq;
  uint8_t attempt;        // the attempt that timed out
};

class McStore {
 public:
  static constexpr int kMaxPerThread = 64;
  static constexpr int kMaxAttempts = 3;
  // When all threads are in use, add() to a new thread drops the thread
  // with the oldest last message.
  static constexpr int kMaxThreads = 48;
  // Bytes serialize() writes for a full store (see the layout in mc_store.cpp).
  static constexpr int kMaxRepeaterIds = 8;
  static constexpr size_t kMsgBlob = 4 + 4 + 1 + 1 + 4 + 1 + 1 + 32 + 161 + 1 + 1 + 8 * 3;
  static constexpr size_t kThreadBlob = 1 + 1 + 6 + 2 + 2 + 4;
  static constexpr size_t kMaxBlob =
      4 + 4 + 2 + kMaxThreads * (kThreadBlob + kMaxPerThread * kMsgBlob) + 4;

  McStore();
  ~McStore();
  McStore(const McStore&) = delete;
  McStore& operator=(const McStore&) = delete;

  uint32_t add(const McThreadKey& key, const McMsg& msg);  // returns seq
  // Pending/Failed -> Acked; key_out / seq_out (optional) get the message's
  // thread and seq.
  bool onAck(uint32_t expected_ack, McThreadKey* key_out = nullptr, uint32_t* seq_out = nullptr);
  void setDeadline(uint32_t seq, uint32_t deadline_ms);
  // A repeater (hop: sz bytes of its path hash, sz 1..3) was heard passing on
  // our message seq. False when seq is gone, not ours, or hop already counted.
  bool addRepeater(uint32_t seq, const uint8_t* hop, uint8_t sz);
  // The ACK state of message seq; false when it is no longer stored.
  bool ackOf(uint32_t seq, McAck& out) const;
  // Pending past its deadline: attempts left -> written to out for a resend
  // (the caller then calls rearm); none left -> Failed, counted in failed_out.
  // Returns entries written.
  int tick(uint32_t now_ms, McDue* out, int max_out, int* failed_out = nullptr);
  bool rearm(uint32_t seq, uint8_t attempt, uint32_t expected_ack, uint32_t deadline_ms);
  int count(const McThreadKey& key) const;
  const McMsg* at(const McThreadKey& key, int idx) const;  // 0 = oldest
  int unread(const McThreadKey& key) const;
  void markRead(const McThreadKey& key);
  // Unread across every DM thread (channels not counted).
  int unreadDmTotal() const;
  // DM threads holding at least one message, newest activity first. Returns
  // how many were written to out.
  int dmThreads(McThreadKey* out, int max_out) const;
  void forgetThread(const McThreadKey& key);
  void forgetContact(const uint8_t pub_prefix[6]);         // drops that DM thread
  bool dirty() const { return dirty_; }                    // changed since last save
  // Writes the store to out and clears dirty. When it does not fit in cap, the
  // oldest messages of the longest threads are left out of the blob (the store
  // itself keeps them). 0 when not even the threads fit.
  size_t serialize(uint8_t* out, size_t cap);
  bool deserialize(const uint8_t* in, size_t len);         // false on a bad blob, store left empty

 private:
  struct Slot;
  struct Thread;

  bool ensureAlloc();
  void clear();
  Thread* find(const McThreadKey& key) const;
  Thread* findOrCreate(const McThreadKey& key);
  Slot* slotAt(const Thread& t, int idx) const;
  Slot* findSeq(uint32_t seq) const;

  Thread* threads_ = nullptr;
  uint32_t next_seq_ = 1;
  bool dirty_ = false;
};

// Largest history blob to save on a filesystem of fs_total bytes. A save writes
// a second copy before replacing the first, and contacts, channels and the
// Global channel need room too. Launcher gives a 16 MB board only 448 KB.
size_t mcHistoryBudget(size_t fs_total);

// Byte length of `in`, cut to at most max_bytes at a whole UTF-8 code point.
size_t mcUtf8Cap(const char* in, size_t max_bytes);
// How many leading bytes of `ins` can be appended to `cur_len` bytes of text
// without passing `cap` bytes or splitting a UTF-8 sequence (0 when none fit).
size_t mcUtf8InsertFits(size_t cur_len, const char* ins, size_t cap);
// Room left for channel text: MeshCore sends "<name>: <text>" in 160 bytes.
size_t mcChannelTextCap(size_t node_name_len);
