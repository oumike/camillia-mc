// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include <string>
#include "mc/mc_store.h"

static McStore* s;

void setUp() { s = new McStore(); }
void tearDown() { delete s; }

static McThreadKey chanKey(uint8_t idx) {
  McThreadKey k{};
  k.is_channel = true;
  k.channel_idx = idx;
  return k;
}

static McThreadKey dmKey(uint8_t b) {
  McThreadKey k{};
  k.is_channel = false;
  memset(k.pub_prefix, b, sizeof k.pub_prefix);
  return k;
}

static McMsg msg(const char* text, bool outgoing = false, uint32_t ts = 100) {
  McMsg m{};
  m.ts = ts;
  m.outgoing = outgoing;
  m.ack = McAck::None;
  strncpy(m.sender, "bob", sizeof m.sender - 1);
  strncpy(m.text, text, sizeof m.text - 1);
  return m;
}

static McMsg pending(const char* text, uint32_t expected_ack) {
  McMsg m = msg(text, true);
  m.ack = McAck::Pending;
  m.expected_ack = expected_ack;
  return m;
}

static void test_add_and_order() {
  McThreadKey k = chanKey(0);
  s->add(k, msg("a"));
  s->add(k, msg("b"));
  s->add(k, msg("c"));
  TEST_ASSERT_EQUAL(3, s->count(k));
  TEST_ASSERT_EQUAL_STRING("a", s->at(k, 0)->text);
  TEST_ASSERT_EQUAL_STRING("b", s->at(k, 1)->text);
  TEST_ASSERT_EQUAL_STRING("c", s->at(k, 2)->text);
  TEST_ASSERT_NULL(s->at(k, 3));
  TEST_ASSERT_NULL(s->at(chanKey(1), 0));
}

static void test_ring_drops_oldest() {
  McThreadKey k = chanKey(0);
  for (int i = 0; i < McStore::kMaxPerThread + 1; i++) {
    s->add(k, msg(std::to_string(i).c_str()));
  }
  TEST_ASSERT_EQUAL(64, s->count(k));
  TEST_ASSERT_EQUAL_STRING("1", s->at(k, 0)->text);
  TEST_ASSERT_EQUAL_STRING("64", s->at(k, 63)->text);
}

static void test_ack_pending_to_acked() {
  McThreadKey k = dmKey(1);
  uint32_t seq = s->add(k, pending("hi", 0xABCD));
  McThreadKey got{};
  uint32_t got_seq = 0;
  TEST_ASSERT_TRUE(s->onAck(0xABCD, &got, &got_seq));
  TEST_ASSERT_TRUE(memcmp(&got, &k, sizeof k) == 0);
  TEST_ASSERT_EQUAL_UINT32(seq, got_seq);
  TEST_ASSERT_EQUAL(McAck::Acked, s->at(k, 0)->ack);
  McAck st = McAck::None;
  TEST_ASSERT_TRUE(s->ackOf(seq, st));
  TEST_ASSERT_EQUAL(McAck::Acked, st);
  TEST_ASSERT_FALSE(s->ackOf(seq + 1, st));
  TEST_ASSERT_FALSE(s->onAck(0xFFFF));
}

static void test_ack_timeout_retries_then_fails() {
  McThreadKey k = dmKey(1);
  uint32_t seq = s->add(k, pending("hi", 0x1111));
  s->setDeadline(seq, 1000);
  McDue due[4];
  TEST_ASSERT_EQUAL(0, s->tick(999, due, 4));
  TEST_ASSERT_EQUAL(1, s->tick(1000, due, 4));
  TEST_ASSERT_EQUAL(seq, due[0].seq);
  TEST_ASSERT_EQUAL(0, due[0].attempt);
  TEST_ASSERT_TRUE(memcmp(&due[0].key, &k, sizeof k) == 0);

  TEST_ASSERT_TRUE(s->rearm(seq, 1, 0x2222, 2000));
  TEST_ASSERT_EQUAL(1, s->tick(2000, due, 4));
  TEST_ASSERT_EQUAL(1, due[0].attempt);
  TEST_ASSERT_TRUE(s->rearm(seq, 2, 0x3333, 3000));
  TEST_ASSERT_EQUAL(McAck::Pending, s->at(k, 0)->ack);

  int failed = -1;
  TEST_ASSERT_EQUAL(0, s->tick(3000, due, 4, &failed));
  TEST_ASSERT_EQUAL(1, failed);
  TEST_ASSERT_EQUAL(McAck::Failed, s->at(k, 0)->ack);
  TEST_ASSERT_EQUAL(0, s->tick(9000, due, 4, &failed));
  TEST_ASSERT_EQUAL(0, failed);

  TEST_ASSERT_TRUE(s->onAck(0x3333));
  TEST_ASSERT_EQUAL(McAck::Acked, s->at(k, 0)->ack);
  TEST_ASSERT_FALSE(s->rearm(0xDEAD, 1, 1, 1));
}

static void test_channel_text_cap() {
  TEST_ASSERT_EQUAL(154, mcChannelTextCap(4));
  TEST_ASSERT_EQUAL(0, mcChannelTextCap(200));
  TEST_ASSERT_EQUAL(0, mcChannelTextCap(158));
}

static void test_serialize_roundtrip() {
  McThreadKey a = chanKey(2);
  McThreadKey b = dmKey(7);
  s->add(a, msg("one"));
  s->add(a, msg("two"));
  McMsg acked = pending("three", 5);
  acked.ack = McAck::Acked;
  s->add(b, acked);
  s->add(b, pending("four", 6));
  TEST_ASSERT_TRUE(s->dirty());

  static uint8_t buf[64 * 1024];
  TEST_ASSERT_EQUAL(0, s->serialize(buf, 8));
  size_t n = s->serialize(buf, sizeof buf);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_FALSE(s->dirty());

  McStore t;
  TEST_ASSERT_TRUE(t.deserialize(buf, n));
  TEST_ASSERT_EQUAL(2, t.count(a));
  TEST_ASSERT_EQUAL(2, t.count(b));
  TEST_ASSERT_EQUAL_STRING("two", t.at(a, 1)->text);
  TEST_ASSERT_EQUAL_STRING("bob", t.at(a, 1)->sender);
  TEST_ASSERT_EQUAL(McAck::Acked, t.at(b, 0)->ack);
  TEST_ASSERT_EQUAL(McAck::Failed, t.at(b, 1)->ack);
  TEST_ASSERT_EQUAL(2, t.unread(a));
  // New messages keep counting up from the loaded sequence numbers.
  uint32_t seq = t.add(a, msg("five"));
  TEST_ASSERT_TRUE(seq > t.at(b, 1)->seq);

  McStore u;
  u.add(a, msg("stale"));
  TEST_ASSERT_FALSE(u.deserialize(buf, n - 1));
  TEST_ASSERT_EQUAL(0, u.count(a));
  TEST_ASSERT_EQUAL(0, u.count(b));
  buf[n / 2] ^= 0x5A;
  TEST_ASSERT_FALSE(u.deserialize(buf, n));
}

static void test_full_store_fits_max_blob() {
  std::string text(160, 'x');
  for (int t = 0; t < McStore::kMaxThreads; t++) {
    for (int i = 0; i < McStore::kMaxPerThread; i++) s->add(dmKey((uint8_t)t), msg(text.c_str()));
  }
  static uint8_t buf[McStore::kMaxBlob];
  TEST_ASSERT_EQUAL(McStore::kMaxBlob, s->serialize(buf, sizeof buf));
}

// A filesystem too small for the whole history (a Launcher install): the save
// keeps the newest messages and leaves short conversations whole.
static void test_small_blob_drops_oldest_of_longest() {
  McThreadKey busy = chanKey(0), quiet = dmKey(9);
  s->add(quiet, msg("q0"));
  s->add(quiet, msg("q1"));
  for (int i = 0; i < McStore::kMaxPerThread; i++) s->add(busy, msg(std::to_string(i).c_str()));
  static uint8_t buf[McStore::kMaxBlob];
  const size_t cap = 14 + 2 * McStore::kThreadBlob + 12 * McStore::kMsgBlob;
  TEST_ASSERT_EQUAL(cap, s->serialize(buf, cap + 1));
  TEST_ASSERT_FALSE(s->dirty());
  TEST_ASSERT_EQUAL(McStore::kMaxPerThread, s->count(busy));
  McStore t;
  TEST_ASSERT_TRUE(t.deserialize(buf, cap));
  TEST_ASSERT_EQUAL(2, t.count(quiet));
  TEST_ASSERT_EQUAL_STRING("q0", t.at(quiet, 0)->text);
  TEST_ASSERT_EQUAL(10, t.count(busy));
  TEST_ASSERT_EQUAL(10, t.unread(busy));
  TEST_ASSERT_EQUAL_STRING("54", t.at(busy, 0)->text);
  TEST_ASSERT_EQUAL_STRING("63", t.at(busy, 9)->text);
}

static void test_history_budget() {
  TEST_ASSERT_EQUAL(0, mcHistoryBudget(0));
  TEST_ASSERT_EQUAL(136 * 1024, mcHistoryBudget(0x70000));             // Launcher's partition
  TEST_ASSERT_EQUAL(McStore::kMaxBlob, mcHistoryBudget(0x350000));      // our own tables
  TEST_ASSERT_EQUAL(McStore::kMaxBlob, mcHistoryBudget(0x3D0000));
}

static void test_utf8_cap_160() {
  std::string a(158, 'x');
  a += "\xC3\xA9";
  TEST_ASSERT_EQUAL(160, mcUtf8Cap(a.c_str(), 160));
  std::string b(159, 'x');
  b += "\xC3\xA9";
  TEST_ASSERT_EQUAL(159, mcUtf8Cap(b.c_str(), 160));
  std::string c;
  for (int i = 0; i < 41; i++) c += "\xF0\x9F\x99\x82";
  TEST_ASSERT_EQUAL(164, c.size());
  TEST_ASSERT_EQUAL(160, mcUtf8Cap(c.c_str(), 160));
  TEST_ASSERT_EQUAL(3, mcUtf8Cap("abc", 160));
}

static void test_utf8_insert_fits() {
  TEST_ASSERT_EQUAL(2, mcUtf8InsertFits(158, "ab", 160));
  TEST_ASSERT_EQUAL(1, mcUtf8InsertFits(159, "ab", 160));
  TEST_ASSERT_EQUAL(0, mcUtf8InsertFits(157, "\xF0\x9F\x98\x80", 160));
  TEST_ASSERT_EQUAL(4, mcUtf8InsertFits(156, "\xF0\x9F\x98\x80", 160));
  TEST_ASSERT_EQUAL(0, mcUtf8InsertFits(161, "a", 160));
}

static void test_unread_and_markRead() {
  McThreadKey k = chanKey(0);
  s->add(k, msg("a"));
  s->add(k, msg("b"));
  s->add(k, msg("mine", true));
  TEST_ASSERT_EQUAL(2, s->unread(k));
  s->markRead(k);
  TEST_ASSERT_EQUAL(0, s->unread(k));
}

static void test_forget_channel_thread() {
  s->add(chanKey(2), msg("old"));
  s->add(chanKey(3), msg("keep"));
  s->forgetThread(chanKey(2));
  TEST_ASSERT_EQUAL(0, s->count(chanKey(2)));
  TEST_ASSERT_EQUAL(1, s->count(chanKey(3)));
  s->add(chanKey(2), msg("new"));
  TEST_ASSERT_EQUAL(1, s->count(chanKey(2)));
  TEST_ASSERT_EQUAL_STRING("new", s->at(chanKey(2), 0)->text);
}

static void test_thread_survives_contact_eviction() {
  McThreadKey p = dmKey(3);
  McThreadKey q = dmKey(4);
  McThreadKey c = chanKey(0);
  s->add(p, msg("p"));
  s->add(q, msg("q"));
  s->add(c, msg("c"));
  uint8_t prefix[6];
  memset(prefix, 3, sizeof prefix);
  s->forgetContact(prefix);
  TEST_ASSERT_EQUAL(0, s->count(p));
  TEST_ASSERT_EQUAL(1, s->count(q));
  TEST_ASSERT_EQUAL(1, s->count(c));
}

static void test_order_without_clock() {
  McThreadKey k = chanKey(0);
  uint32_t s1 = s->add(k, msg("a", false, 0));
  uint32_t s2 = s->add(k, msg("b", false, 0));
  uint32_t s3 = s->add(k, msg("c", false, 0));
  TEST_ASSERT_TRUE(s1 < s2 && s2 < s3);
  TEST_ASSERT_EQUAL_STRING("a", s->at(k, 0)->text);
  TEST_ASSERT_EQUAL_STRING("c", s->at(k, 2)->text);
  TEST_ASSERT_EQUAL(s3, s->at(k, 2)->seq);
}

// DM threads come newest-activity first, skip channels, and the DM unread
// total ignores channel traffic.
static void test_dm_threads_and_unread_total() {
  s->add(dmKey(1), msg("a"));
  s->add(chanKey(0), msg("c"));
  s->add(dmKey(2), msg("b"));
  s->add(dmKey(2), msg("b2"));
  s->add(dmKey(1), msg("mine", true));
  McThreadKey out[4];
  TEST_ASSERT_EQUAL_INT(2, s->dmThreads(out, 4));
  TEST_ASSERT_EQUAL_HEX8(1, out[0].pub_prefix[0]);
  TEST_ASSERT_EQUAL_HEX8(2, out[1].pub_prefix[0]);
  TEST_ASSERT_EQUAL_INT(1, s->dmThreads(out, 1));
  TEST_ASSERT_EQUAL_INT(3, s->unreadDmTotal());
  s->markRead(dmKey(2));
  TEST_ASSERT_EQUAL_INT(1, s->unreadDmTotal());
}

static void test_repeaters_counted_once() {
  McThreadKey k = chanKey(0);
  uint32_t mine = s->add(k, msg("hi", true));
  uint32_t theirs = s->add(k, msg("yo"));
  const uint8_t a[] = {0xAA}, b[] = {0xBB};
  TEST_ASSERT_TRUE(s->addRepeater(mine, a, 1));
  TEST_ASSERT_FALSE(s->addRepeater(mine, a, 1));
  TEST_ASSERT_TRUE(s->addRepeater(mine, b, 1));
  TEST_ASSERT_FALSE(s->addRepeater(theirs, a, 1));
  TEST_ASSERT_FALSE(s->addRepeater(mine + 99, a, 1));
  TEST_ASSERT_FALSE(s->addRepeater(mine, a, 4));
  const McMsg* m = s->at(k, 0);
  TEST_ASSERT_EQUAL_UINT8(2, m->rpt_n);
  TEST_ASSERT_EQUAL_UINT8(1, m->rpt_sz);
  TEST_ASSERT_EQUAL_HEX8(0xAA, m->rpt[0][0]);
  TEST_ASSERT_EQUAL_HEX8(0xBB, m->rpt[1][0]);
}

static void test_repeaters_past_kept_ids_still_count() {
  McThreadKey k = chanKey(0);
  uint32_t seq = s->add(k, msg("hi", true));
  for (uint8_t i = 0; i < McStore::kMaxRepeaterIds + 2; i++) {
    uint8_t h[2] = {i, 0x01};
    TEST_ASSERT_TRUE(s->addRepeater(seq, h, 2));
  }
  const McMsg* m = s->at(k, 0);
  TEST_ASSERT_EQUAL_UINT8(McStore::kMaxRepeaterIds + 2, m->rpt_n);
  TEST_ASSERT_EQUAL_HEX8(7, m->rpt[7][0]);
}

static void test_repeaters_survive_round_trip() {
  McThreadKey k = dmKey(3);
  uint32_t seq = s->add(k, pending("hi", 1));
  const uint8_t h[] = {0x12, 0x34, 0x56};
  s->addRepeater(seq, h, 3);
  static uint8_t buf[4096];
  size_t n = s->serialize(buf, sizeof buf);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_EQUAL_MEMORY("CMS2", buf, 4);
  McStore u;
  TEST_ASSERT_TRUE(u.deserialize(buf, n));
  const McMsg* m = u.at(k, 0);
  TEST_ASSERT_EQUAL_UINT8(1, m->rpt_n);
  TEST_ASSERT_EQUAL_UINT8(3, m->rpt_sz);
  TEST_ASSERT_EQUAL_MEMORY(h, m->rpt[0], 3);
}

static uint32_t testFnv(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

static void test_cms1_history_loads_without_repeats() {
  // A "CMS1" blob (before repeats): one channel thread with one message.
  std::string b = "CMS1";
  auto u8 = [&](uint8_t v) { b.push_back((char)v); };
  auto u16 = [&](uint16_t v) { u8((uint8_t)v); u8((uint8_t)(v >> 8)); };
  auto u32 = [&](uint32_t v) { u16((uint16_t)v); u16((uint16_t)(v >> 16)); };
  u32(2);                       // next_seq
  u16(1);                       // threads
  u8(1); u8(4); b.append(6, '\0');
  u16(1); u16(0); u32(1);       // count, unread, last_seq
  u32(100); u32(1); u8(1); u8((uint8_t)McAck::Acked); u32(0); u8(0); u8(2);
  std::string sender("me"), text("old");
  sender.resize(32, '\0');
  text.resize(161, '\0');
  b += sender + text;
  u32(testFnv((const uint8_t*)b.data(), b.size()));
  TEST_ASSERT_TRUE(s->deserialize((const uint8_t*)b.data(), b.size()));
  const McMsg* m = s->at(chanKey(4), 0);
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL_STRING("old", m->text);
  TEST_ASSERT_EQUAL_UINT8(0, m->rpt_n);
  const uint8_t h[] = {0x09};
  TEST_ASSERT_TRUE(s->addRepeater(m->seq, h, 1));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_add_and_order);
  RUN_TEST(test_ring_drops_oldest);
  RUN_TEST(test_ack_pending_to_acked);
  RUN_TEST(test_ack_timeout_retries_then_fails);
  RUN_TEST(test_channel_text_cap);
  RUN_TEST(test_serialize_roundtrip);
  RUN_TEST(test_full_store_fits_max_blob);
  RUN_TEST(test_utf8_cap_160);
  RUN_TEST(test_utf8_insert_fits);
  RUN_TEST(test_unread_and_markRead);
  RUN_TEST(test_forget_channel_thread);
  RUN_TEST(test_thread_survives_contact_eviction);
  RUN_TEST(test_order_without_clock);
  RUN_TEST(test_dm_threads_and_unread_total);
  RUN_TEST(test_repeaters_counted_once);
  RUN_TEST(test_repeaters_past_kept_ids_still_count);
  RUN_TEST(test_repeaters_survive_round_trip);
  RUN_TEST(test_cms1_history_loads_without_repeats);
  RUN_TEST(test_small_blob_drops_oldest_of_longest);
  RUN_TEST(test_history_budget);
  return UNITY_END();
}
