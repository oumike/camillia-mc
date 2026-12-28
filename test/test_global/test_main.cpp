// SPDX-License-Identifier: GPL-3.0-or-later
#include <string.h>
#include <unity.h>

#include <string>
#include <vector>

#include "global/gc_proto.h"
#include "global/gc_store.h"

void setUp() {}
void tearDown() {}

// Captured from camillia-mt's own encoders (encodeTextMessage, encodeNodeInfo,
// encryptPayload, encodeServiceEnvelope), from !a1b2c3d4.
static const uint32_t kFrom = 0xA1B2C3D4;
static const uint32_t kMe = 0x11223344;
static const char kMtTextBody[] = "Hello from MT \xF0\x9F\x91\x8B";
static const uint8_t kMtText[] = {  // id 0x01020304
    0x0a, 0x38, 0x0d, 0xd4, 0xc3, 0xb2, 0xa1, 0x15, 0xff, 0xff, 0xff, 0xff, 0x18, 0x40, 0x2a, 0x18,
    0x40, 0xdd, 0x6f, 0x39, 0xd4, 0xa2, 0x21, 0x4f, 0x4b, 0x8b, 0xb4, 0x04, 0x0c, 0x99, 0x0b, 0xea,
    0x96, 0x85, 0x96, 0xac, 0xcf, 0xfb, 0xd4, 0x7e, 0x35, 0x04, 0x03, 0x02, 0x01, 0x45, 0x00, 0x00,
    0x00, 0x00, 0x48, 0x00, 0x78, 0x00, 0x98, 0x01, 0xd4, 0x01, 0x12, 0x06, 0x47, 0x6c, 0x6f, 0x62,
    0x61, 0x6c, 0x1a, 0x09, 0x21, 0x61, 0x31, 0x62, 0x32, 0x63, 0x33, 0x64, 0x34,
};
static const uint8_t kMtName[] = {  // id 0x01020305, "Base Camp"
    0x0a, 0x4c, 0x0d, 0xd4, 0xc3, 0xb2, 0xa1, 0x15, 0xff, 0xff, 0xff, 0xff, 0x18, 0x40, 0x2a, 0x2c,
    0x76, 0x01, 0xe2, 0xaf, 0xc3, 0x44, 0x9d, 0x97, 0x20, 0x2f, 0x74, 0xb2, 0x23, 0x8c, 0xab, 0x27,
    0xeb, 0xa5, 0x93, 0xee, 0xaf, 0xf7, 0xbb, 0xf4, 0x6c, 0x90, 0x1f, 0x92, 0xc6, 0x41, 0x7a, 0x65,
    0x08, 0xd7, 0x7c, 0x5e, 0xe4, 0x02, 0xc5, 0x72, 0xb9, 0x57, 0x85, 0x7c, 0x35, 0x05, 0x03, 0x02,
    0x01, 0x45, 0x00, 0x00, 0x00, 0x00, 0x48, 0x00, 0x78, 0x00, 0x98, 0x01, 0xd4, 0x01, 0x12, 0x06,
    0x47, 0x6c, 0x6f, 0x62, 0x61, 0x6c, 0x1a, 0x09, 0x21, 0x61, 0x31, 0x62, 0x32, 0x63, 0x33, 0x64,
    0x34,
};

static const uint8_t kMtReaction[] = {  // id 0x01020306, thumbs up to 0x0A0B0C0D
    0x0a, 0x34, 0x0d, 0xd4, 0xc3, 0xb2, 0xa1, 0x15, 0xff, 0xff, 0xff, 0xff, 0x18, 0x40, 0x2a, 0x14,
    0xcb, 0x68, 0x1b, 0xba, 0x3f, 0xad, 0x02, 0xde, 0x08, 0xc4, 0x2b, 0xf4, 0x3f, 0x28, 0x4d, 0xa5,
    0x2b, 0x15, 0x53, 0xe5, 0x35, 0x06, 0x03, 0x02, 0x01, 0x45, 0x00, 0x00, 0x00, 0x00, 0x48, 0x00,
    0x78, 0x00, 0x98, 0x01, 0xd4, 0x01, 0x12, 0x06, 0x47, 0x6c, 0x6f, 0x62, 0x61, 0x6c, 0x1a, 0x09,
    0x21, 0x61, 0x31, 0x62, 0x32, 0x63, 0x33, 0x64, 0x34,
};

static void test_aes256_ctr_nist() {
  // NIST SP 800-38A F.5.5, all four blocks.
  const uint8_t key[32] = {0x60, 0x3d, 0xeb, 0x10, 0x15, 0xca, 0x71, 0xbe, 0x2b, 0x73, 0xae,
                           0xf0, 0x85, 0x7d, 0x77, 0x81, 0x1f, 0x35, 0x2c, 0x07, 0x3b, 0x61,
                           0x08, 0xd7, 0x2d, 0x98, 0x10, 0xa3, 0x09, 0x14, 0xdf, 0xf4};
  const uint8_t iv[16] = {0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
                          0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff};
  const uint8_t plain[64] = {
      0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96, 0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a,
      0xae, 0x2d, 0x8a, 0x57, 0x1e, 0x03, 0xac, 0x9c, 0x9e, 0xb7, 0x6f, 0xac, 0x45, 0xaf, 0x8e, 0x51,
      0x30, 0xc8, 0x1c, 0x46, 0xa3, 0x5c, 0xe4, 0x11, 0xe5, 0xfb, 0xc1, 0x19, 0x1a, 0x0a, 0x52, 0xef,
      0xf6, 0x9f, 0x24, 0x45, 0xdf, 0x4f, 0x9b, 0x17, 0xad, 0x2b, 0x41, 0x7b, 0xe6, 0x6c, 0x37, 0x10};
  const uint8_t want[64] = {
      0x60, 0x1e, 0xc3, 0x13, 0x77, 0x57, 0x89, 0xa5, 0xb7, 0xa7, 0xf5, 0x04, 0xbb, 0xf3, 0xd2, 0x28,
      0xf4, 0x43, 0xe3, 0xca, 0x4d, 0x62, 0xb5, 0x9a, 0xca, 0x84, 0xe9, 0x90, 0xca, 0xca, 0xf5, 0xc5,
      0x2b, 0x09, 0x30, 0xda, 0xa2, 0x3d, 0xe9, 0x4c, 0xe8, 0x70, 0x17, 0xba, 0x2d, 0x84, 0x98, 0x8d,
      0xdf, 0xc9, 0xc5, 0x8d, 0xb6, 0x7a, 0xad, 0xa6, 0x13, 0xc2, 0xdd, 0x08, 0x45, 0x79, 0x41, 0xa6};
  uint8_t out[64];
  gcAes256Ctr(key, iv, plain, out, 64);
  TEST_ASSERT_EQUAL_MEMORY(want, out, 64);
  gcAes256Ctr(key, iv, out, out, 64);  // in place
  TEST_ASSERT_EQUAL_MEMORY(plain, out, 64);
}

static void test_reads_camillia_mt() {
  GcIncoming in;
  TEST_ASSERT_TRUE(gcDecode(kMtText, sizeof kMtText, kMe, in));
  TEST_ASSERT_TRUE(in.kind == GcIncoming::Kind::Text);
  TEST_ASSERT_EQUAL_HEX32(kFrom, in.from);
  TEST_ASSERT_EQUAL_HEX32(0x01020304, in.id);
  TEST_ASSERT_EQUAL_STRING(kMtTextBody, in.text);
  TEST_ASSERT_TRUE(gcDecode(kMtName, sizeof kMtName, kMe, in));
  TEST_ASSERT_TRUE(in.kind == GcIncoming::Kind::Name);
  TEST_ASSERT_EQUAL_STRING("Base Camp", in.text);
}

static void test_text_is_byte_identical_to_camillia_mt() {
  uint8_t out[kGcEnvelopeMax];
  TEST_ASSERT_EQUAL(sizeof kMtText,
                    gcEncodeText(kFrom, 0x01020304, kMtTextBody, out, sizeof out));
  TEST_ASSERT_EQUAL_MEMORY(kMtText, out, sizeof kMtText);
}

static void test_reaction_like_camillia_mt() {
  static const char kThumb[] = "\xF0\x9F\x91\x8D";
  GcIncoming in;
  TEST_ASSERT_TRUE(gcDecode(kMtReaction, sizeof kMtReaction, kMe, in));
  TEST_ASSERT_TRUE(in.kind == GcIncoming::Kind::Text);
  TEST_ASSERT_EQUAL_HEX32(0x0A0B0C0D, in.react_to);
  TEST_ASSERT_EQUAL_STRING(kThumb, in.text);
  uint8_t out[kGcEnvelopeMax];
  TEST_ASSERT_EQUAL(sizeof kMtReaction,
                    gcEncodeText(kFrom, 0x01020306, kThumb, out, sizeof out, 0x0A0B0C0D));
  TEST_ASSERT_EQUAL_MEMORY(kMtReaction, out, sizeof kMtReaction);
  TEST_ASSERT_TRUE(gcDecode(kMtText, sizeof kMtText, kMe, in));
  TEST_ASSERT_EQUAL(0, in.react_to);
}

static void test_name_round_trip() {
  uint8_t out[kGcEnvelopeMax];
  GcIncoming in;
  const size_t n = gcEncodeName(kFrom, 9, "A name well over the thirty-one byte cap", out, sizeof out);
  TEST_ASSERT_TRUE(n > 0 && gcDecode(out, n, kMe, in));
  TEST_ASSERT_EQUAL(kGcNameMax, strlen(in.text));
  TEST_ASSERT_EQUAL(0, gcEncodeName(kFrom, 9, "", out, sizeof out));
}

static void test_send_limits() {
  uint8_t out[kGcEnvelopeMax];
  GcIncoming in;
  const std::string most(kGcSendCap, 'x');
  const size_t n = gcEncodeText(kFrom, 1, most.c_str(), out, sizeof out);
  TEST_ASSERT_TRUE(n > 0 && gcDecode(out, n, kMe, in));
  TEST_ASSERT_EQUAL_STRING(most.c_str(), in.text);
  TEST_ASSERT_EQUAL(0, gcEncodeText(kFrom, 1, (most + "x").c_str(), out, sizeof out));
  TEST_ASSERT_EQUAL(0, gcEncodeText(kFrom, 1, "", out, sizeof out));
  TEST_ASSERT_EQUAL(0, gcEncodeText(kFrom, 1, "hi", out, 20));
}

static void test_drops_what_is_not_ours_to_show() {
  GcIncoming in;
  TEST_ASSERT_FALSE(gcDecode(kMtText, sizeof kMtText, kFrom, in));  // our own echo
  TEST_ASSERT_FALSE(gcDecode(kMtText, sizeof kMtText, 0, in));      // no identity yet
  std::vector<uint8_t> b(kMtText, kMtText + sizeof kMtText);
  b[8] = 0x00;  // to: not a broadcast
  TEST_ASSERT_FALSE(gcDecode(b.data(), b.size(), kMe, in));
  b.assign(kMtText, kMtText + sizeof kMtText);
  b[13] ^= 1;  // channel hash
  TEST_ASSERT_FALSE(gcDecode(b.data(), b.size(), kMe, in));
  b.assign(kMtText, kMtText + sizeof kMtText);
  b[14] = 0x22;  // decoded (plaintext), not encrypted
  TEST_ASSERT_FALSE(gcDecode(b.data(), b.size(), kMe, in));
  b.assign(kMtText, kMtText + sizeof kMtText);
  b[60] = 'X';  // channel_id
  TEST_ASSERT_FALSE(gcDecode(b.data(), b.size(), kMe, in));
}

static void test_malformed_input() {
  // Every truncation and every single-byte change: never a crash, and text
  // always comes back terminated and in bounds.
  GcIncoming in;
  for (size_t n = 0; n < sizeof kMtText; n++) {
    std::vector<uint8_t> b(kMtText, kMtText + n);
    gcDecode(b.data(), n, kMe, in);
  }
  for (size_t i = 0; i < sizeof kMtText; i++) {
    for (int v = 0; v < 256; v++) {
      std::vector<uint8_t> b(kMtText, kMtText + sizeof kMtText);
      b[i] = (uint8_t)v;
      gcDecode(b.data(), b.size(), kMe, in);
      TEST_ASSERT_TRUE(memchr(in.text, 0, sizeof in.text) != nullptr);
    }
  }
  const uint8_t wrap[] = {0x0a, 0xF5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0, 0};
  TEST_ASSERT_FALSE(gcDecode(wrap, sizeof wrap, kMe, in));
}

static void test_node_id_and_topics() {
  uint8_t a[32] = {1}, b[32] = {2};
  TEST_ASSERT_EQUAL_HEX32(gcNodeId(a, 32), gcNodeId(a, 32));
  TEST_ASSERT_TRUE(gcNodeId(a, 32) != gcNodeId(b, 32));
  char t[kGcTopicMax];
  TEST_ASSERT_TRUE(gcPublishTopic(t, sizeof t, 0x0000BEEF));
  TEST_ASSERT_EQUAL_STRING("msh/US/Camillia/2/e/Global/!0000beef", t);
  TEST_ASSERT_TRUE(gcSubscribeTopic(t, sizeof t));
  TEST_ASSERT_EQUAL_STRING("msh/US/Camillia/2/e/Global/#", t);
  TEST_ASSERT_FALSE(gcPublishTopic(t, 10, 1));
}

static void test_announce_schedule() {
  TEST_ASSERT_TRUE(gcAnnounceDue(false, false, 0, 0));
  TEST_ASSERT_TRUE(gcAnnounceDue(true, true, 10, 5));
  TEST_ASSERT_FALSE(gcAnnounceDue(false, true, kGcAnnounceMs - 1, 0));
  TEST_ASSERT_TRUE(gcAnnounceDue(false, true, kGcAnnounceMs, 0));
  TEST_ASSERT_FALSE(gcAnnounceDue(false, true, 5, 0xFFFFFFF0u));  // clock wrapped
}

static GcIncoming text(uint32_t from, uint32_t id, const char* s) {
  GcIncoming in{};
  in.kind = GcIncoming::Kind::Text;
  in.from = from;
  in.id = id;
  strncpy(in.text, s, sizeof in.text - 1);
  return in;
}
static GcIncoming name(uint32_t from, const char* s) {
  GcIncoming in = text(from, 0, s);
  in.kind = GcIncoming::Kind::Name;
  return in;
}

static void test_store_messages() {
  GcStore s;
  TEST_ASSERT_TRUE(s.at(0) == nullptr);
  TEST_ASSERT_TRUE(s.receive(text(5, 1, "one"), 100));
  TEST_ASSERT_FALSE(s.receive(text(5, 1, "one"), 101));  // repeat
  TEST_ASSERT_TRUE(s.receive(text(6, 1, "two"), 102));   // same id, other sender
  TEST_ASSERT_EQUAL(2, s.unread());
  TEST_ASSERT_TRUE(s.addOutgoing(9, 2, "mine", 103));
  TEST_ASSERT_EQUAL(2, s.unread());
  TEST_ASSERT_EQUAL(3, s.count());
  TEST_ASSERT_TRUE(s.at(2)->outgoing);
  TEST_ASSERT_EQUAL_STRING("!00000005", s.at(0)->sender);
  s.markRead();
  TEST_ASSERT_EQUAL(0, s.unread());
}

static void test_store_names() {
  GcStore s;
  s.receive(text(5, 1, "before the name"), 0);
  TEST_ASSERT_FALSE(s.receive(name(5, "Base"), 0));
  TEST_ASSERT_EQUAL_STRING("Base", s.at(0)->sender);
  s.receive(text(5, 2, "after"), 0);
  TEST_ASSERT_EQUAL_STRING("Base", s.at(1)->sender);
  s.receive(name(5, "Camp"), 0);  // a rename leaves old messages alone
  TEST_ASSERT_EQUAL_STRING("Base", s.at(1)->sender);
  // A full table drops whoever was quiet longest, not the one just heard.
  for (uint32_t i = 0; i < GcStore::kMaxNames - 1; i++) s.receive(name(1000 + i, "N"), 0);
  s.receive(text(5, 3, "still here"), 0);
  s.receive(name(5000, "New"), 0);
  char out[kGcNameMax + 1];
  s.nameOf(5, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("Camp", out);
  s.nameOf(1000, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("!000003e8", out);
}

static void test_store_wraps() {
  GcStore s;
  for (uint32_t i = 1; i <= GcStore::kMaxMsgs + 5; i++) s.receive(text(5, i, "m"), i);
  TEST_ASSERT_EQUAL(GcStore::kMaxMsgs, s.count());
  TEST_ASSERT_EQUAL(GcStore::kMaxMsgs, s.unread());
  TEST_ASSERT_EQUAL(6, s.at(0)->ts);
  TEST_ASSERT_EQUAL(GcStore::kMaxMsgs + 5, s.at(s.count() - 1)->ts);
}

static GcIncoming reaction(uint32_t from, uint32_t target, const char* emoji) {
  static uint32_t id = 9000;
  GcIncoming in = text(from, id++, emoji);
  in.react_to = target;
  return in;
}

static void test_store_reactions() {
  GcStore s;
  GcReactionCount r[3];
  s.receive(text(5, 100, "hi"), 1);
  s.markRead();
  TEST_ASSERT_EQUAL(0, s.reactions(100, r, 3));
  TEST_ASSERT_FALSE(s.receive(reaction(6, 100, "A"), 2));
  s.receive(reaction(7, 100, "B"), 2);
  s.receive(reaction(8, 100, "A"), 2);
  s.receive(reaction(8, 100, "A"), 2);  // the same person again
  s.addReaction(kMe, 100, "A");
  s.receive(reaction(6, 101, "C"), 2);  // another message
  TEST_ASSERT_EQUAL(1, s.count());      // none is a message of its own
  TEST_ASSERT_EQUAL(0, s.unread());
  TEST_ASSERT_EQUAL(2, s.reactions(100, r, 3));
  TEST_ASSERT_EQUAL_STRING("A", r[0].emoji);
  TEST_ASSERT_EQUAL(3, r[0].n);
  TEST_ASSERT_EQUAL_STRING("B", r[1].emoji);
  TEST_ASSERT_EQUAL(1, r[1].n);
  TEST_ASSERT_EQUAL(1, s.reactions(100, r, 1));
  TEST_ASSERT_EQUAL(3, r[0].n);
  TEST_ASSERT_EQUAL(0, s.reactions(0, r, 3));

  for (uint32_t i = 0; i < GcStore::kMaxReactions; i++) s.receive(reaction(i + 1, 200, "D"), 3);
  TEST_ASSERT_EQUAL(0, s.reactions(100, r, 3));  // the oldest went
  TEST_ASSERT_EQUAL(1, s.reactions(200, r, 3));
  TEST_ASSERT_EQUAL(GcStore::kMaxReactions, r[0].n);
}

// v0.2.0 test builds saved a history without reactions.
static void test_store_loads_version_1() {
  GcStore s, t;
  s.receive(text(5, 1, "old"), 1);
  std::vector<uint8_t> b(GcStore::kMaxBlob);
  b.resize(s.serialize(b.data(), b.size()));
  b[3] = 1;
  b.erase(b.begin() + 10, b.begin() + 12);  // the reaction count
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < b.size() - 4; i++) h = (h ^ b[i]) * 16777619u;
  for (int i = 0; i < 4; i++) b[b.size() - 4 + i] = (uint8_t)(h >> (8 * i));
  TEST_ASSERT_TRUE(t.deserialize(b.data(), b.size()));
  TEST_ASSERT_EQUAL_STRING("old", t.at(0)->text);
}

static void test_store_save_and_load() {
  GcStore s, t;
  const std::string longest(kGcTextMax, 'z');
  for (uint32_t i = 1; i <= GcStore::kMaxMsgs + 3; i++) s.receive(text(i, i, longest.c_str()), i);
  for (uint32_t i = 1; i <= GcStore::kMaxNames; i++) s.receive(name(i, "Name"), 0);
  s.markRead();
  s.receive(text(77, 1, "new"), 9);
  for (uint32_t i = 1; i <= GcStore::kMaxReactions; i++) s.receive(reaction(i, 77, "E"), 0);
  TEST_ASSERT_TRUE(s.dirty());
  std::vector<uint8_t> b(GcStore::kMaxBlob);
  const size_t n = s.serialize(b.data(), b.size());
  TEST_ASSERT_EQUAL(GcStore::kMaxBlob, n);
  TEST_ASSERT_FALSE(s.dirty());
  TEST_ASSERT_TRUE(t.deserialize(b.data(), n));
  TEST_ASSERT_FALSE(t.dirty());
  TEST_ASSERT_EQUAL(s.count(), t.count());
  TEST_ASSERT_EQUAL(1, t.unread());
  TEST_ASSERT_EQUAL_STRING(longest.c_str(), t.at(0)->text);
  TEST_ASSERT_EQUAL_STRING("new", t.at(t.count() - 1)->text);
  GcReactionCount rc;
  TEST_ASSERT_EQUAL(1, t.reactions(77, &rc, 1));
  TEST_ASSERT_EQUAL_STRING("E", rc.emoji);
  TEST_ASSERT_EQUAL(GcStore::kMaxReactions, rc.n);
  TEST_ASSERT_FALSE(t.receive(text(77, 1, "new"), 9));  // still known after a restart
  char out[kGcNameMax + 1];
  t.nameOf(1, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("Name", out);
  TEST_ASSERT_EQUAL(0, s.serialize(b.data(), n - 1));

  b[200] ^= 1;
  TEST_ASSERT_FALSE(t.deserialize(b.data(), n));  // damaged: left empty
  TEST_ASSERT_EQUAL(0, t.count());
  TEST_ASSERT_FALSE(t.deserialize(b.data(), 3));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_aes256_ctr_nist);
  RUN_TEST(test_reads_camillia_mt);
  RUN_TEST(test_text_is_byte_identical_to_camillia_mt);
  RUN_TEST(test_reaction_like_camillia_mt);
  RUN_TEST(test_name_round_trip);
  RUN_TEST(test_send_limits);
  RUN_TEST(test_drops_what_is_not_ours_to_show);
  RUN_TEST(test_malformed_input);
  RUN_TEST(test_node_id_and_topics);
  RUN_TEST(test_announce_schedule);
  RUN_TEST(test_store_messages);
  RUN_TEST(test_store_names);
  RUN_TEST(test_store_wraps);
  RUN_TEST(test_store_reactions);
  RUN_TEST(test_store_loads_version_1);
  RUN_TEST(test_store_save_and_load);
  return UNITY_END();
}
