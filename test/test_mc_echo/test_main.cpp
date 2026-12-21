// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_echo.h"

static McEchoTracker* t;

void setUp() { t = new McEchoTracker(); }
void tearDown() { delete t; }

static McThreadKey chan(uint8_t idx) {
  McThreadKey k{};
  k.is_channel = true;
  k.channel_idx = idx;
  return k;
}

static void test_flood_hop_is_last_path_hash() {
  t->track(0x1234, chan(2), 7, true, nullptr, 0, 1);
  const uint8_t path[] = {0xAA, 0xBB, 0xCC};
  McEchoHit h;
  TEST_ASSERT_TRUE(t->match(0x1234, true, path, 3, 1, h));
  TEST_ASSERT_TRUE(h.key.is_channel);
  TEST_ASSERT_EQUAL_UINT8(2, h.key.channel_idx);
  TEST_ASSERT_EQUAL_UINT32(7, h.seq);
  TEST_ASSERT_EQUAL_UINT8(1, h.hop_sz);
  TEST_ASSERT_EQUAL_HEX8(0xCC, h.hop[0]);
}

static void test_flood_two_byte_hashes() {
  t->track(9, chan(0), 1, true, nullptr, 0, 1);
  const uint8_t path[] = {0x01, 0x02, 0x03, 0x04};
  McEchoHit h;
  TEST_ASSERT_TRUE(t->match(9, true, path, 2, 2, h));
  TEST_ASSERT_EQUAL_UINT8(2, h.hop_sz);
  TEST_ASSERT_EQUAL_HEX8(0x03, h.hop[0]);
  TEST_ASSERT_EQUAL_HEX8(0x04, h.hop[1]);
}

static void test_flood_with_empty_path_is_not_a_repeat() {
  t->track(9, chan(0), 1, true, nullptr, 0, 1);
  McEchoHit h;
  TEST_ASSERT_FALSE(t->match(9, true, nullptr, 0, 1, h));
}

static void test_direct_hop_precedes_remaining_path() {
  McThreadKey dm{};
  memset(dm.pub_prefix, 0x55, sizeof dm.pub_prefix);
  const uint8_t sent[] = {0x10, 0x20, 0x30};
  t->track(42, dm, 3, false, sent, 3, 1);
  McEchoHit h;
  // The first repeater forwards with {0x20, 0x30} left.
  TEST_ASSERT_TRUE(t->match(42, false, sent + 1, 2, 1, h));
  TEST_ASSERT_EQUAL_HEX8(0x10, h.hop[0]);
  // The last one forwards with nothing left.
  TEST_ASSERT_TRUE(t->match(42, false, nullptr, 0, 1, h));
  TEST_ASSERT_EQUAL_HEX8(0x30, h.hop[0]);
  // A longer path than we sent is not a copy of ours.
  TEST_ASSERT_FALSE(t->match(42, false, sent, 3, 1, h));
}

static void test_route_type_must_match() {
  t->track(5, chan(1), 1, true, nullptr, 0, 1);
  const uint8_t p[] = {0x01};
  McEchoHit h;
  TEST_ASSERT_FALSE(t->match(5, false, p, 1, 1, h));
}

static void test_unknown_fingerprint_misses() {
  t->track(5, chan(1), 1, true, nullptr, 0, 1);
  const uint8_t p[] = {0x01};
  McEchoHit h;
  TEST_ASSERT_FALSE(t->match(6, true, p, 1, 1, h));
}

static void test_oldest_send_is_evicted() {
  for (int i = 0; i <= McEchoTracker::kSlots; i++) {
    t->track(100 + i, chan(0), i + 1, true, nullptr, 0, 1);
  }
  const uint8_t p[] = {0x01};
  McEchoHit h;
  TEST_ASSERT_FALSE(t->match(100, true, p, 1, 1, h));
  TEST_ASSERT_TRUE(t->match(101, true, p, 1, 1, h));
  TEST_ASSERT_TRUE(t->match(100 + McEchoTracker::kSlots, true, p, 1, 1, h));
}

static void test_retrack_moves_fingerprint() {
  t->track(77, chan(0), 1, true, nullptr, 0, 1);
  t->track(77, chan(3), 9, true, nullptr, 0, 1);
  const uint8_t p[] = {0x01};
  McEchoHit h;
  TEST_ASSERT_TRUE(t->match(77, true, p, 1, 1, h));
  TEST_ASSERT_EQUAL_UINT32(9, h.seq);
  TEST_ASSERT_EQUAL_UINT8(3, h.key.channel_idx);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_flood_hop_is_last_path_hash);
  RUN_TEST(test_flood_two_byte_hashes);
  RUN_TEST(test_flood_with_empty_path_is_not_a_repeat);
  RUN_TEST(test_direct_hop_precedes_remaining_path);
  RUN_TEST(test_route_type_must_match);
  RUN_TEST(test_unknown_fingerprint_misses);
  RUN_TEST(test_oldest_send_is_evicted);
  RUN_TEST(test_retrack_moves_fingerprint);
  return UNITY_END();
}
