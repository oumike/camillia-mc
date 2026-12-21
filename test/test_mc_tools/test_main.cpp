// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_tools_util.h"

void setUp() {}
void tearDown() {}

static void test_airtime_pct_basic() {
  TEST_ASSERT_EQUAL_FLOAT(50.0f, mcAirPct(0, 500, 1000));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, mcAirPct(700, 700, 1000));
}

static void test_airtime_pct_wrap() {
  TEST_ASSERT_EQUAL_FLOAT(0.0f, mcAirPct(900, 100, 1000));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, mcAirPct(0, 100, 0));
}

static void test_airtime_pct_clamp() {
  TEST_ASSERT_EQUAL_FLOAT(100.0f, mcAirPct(0, 3000, 1000));
}

static void makeResp(uint8_t* p, uint8_t type, int8_t snr, uint32_t tag, uint8_t keyByte) {
  p[0] = 0x90 | type;
  p[1] = (uint8_t)snr;
  memcpy(&p[2], &tag, 4);
  memset(&p[6], keyByte, 8);
}

static void test_parse_discover_ok() {
  uint8_t p[14];
  makeResp(p, 2, -20, 0x11223344, 0xAB);
  McDiscovered d;
  TEST_ASSERT_TRUE(mcParseDiscoverResp(p, sizeof p, 0x11223344, 24, d));
  TEST_ASSERT_EQUAL_UINT8(2, d.type);
  TEST_ASSERT_EQUAL_INT8(-20, d.snrThemX4);
  TEST_ASSERT_EQUAL_INT8(24, d.snrUsX4);
  TEST_ASSERT_EQUAL_HEX8(0xAB, d.prefix[0]);
  TEST_ASSERT_EQUAL_HEX8(0xAB, d.prefix[7]);
}

static void test_parse_discover_short() {
  uint8_t p[14];
  makeResp(p, 2, 0, 1, 0xAB);
  McDiscovered d;
  TEST_ASSERT_FALSE(mcParseDiscoverResp(p, 13, 1, 0, d));
  TEST_ASSERT_FALSE(mcParseDiscoverResp(nullptr, 14, 1, 0, d));
}

static void test_parse_discover_wrong_type() {
  uint8_t p[14];
  makeResp(p, 2, 0, 1, 0xAB);
  p[0] = 0x82;   // a request, not a reply
  McDiscovered d;
  TEST_ASSERT_FALSE(mcParseDiscoverResp(p, sizeof p, 1, 0, d));
}

static void test_parse_discover_stale_tag() {
  uint8_t p[14];
  makeResp(p, 2, 0, 7, 0xAB);
  McDiscovered d;
  TEST_ASSERT_FALSE(mcParseDiscoverResp(p, sizeof p, 8, 0, d));
  TEST_ASSERT_FALSE(mcParseDiscoverResp(p, sizeof p, 0, 0, d));   // none pending
}

static McDiscovered entry(uint8_t key, int8_t snrUs) {
  McDiscovered d{};
  memset(d.prefix, key, 8);
  d.type = 2;
  d.snrUsX4 = snrUs;
  return d;
}

static void test_merge_dedup_sorted() {
  McDiscovered list[3];
  int n = 0;
  n = mcDiscoverMerge(list, n, 3, entry(1, 4));
  n = mcDiscoverMerge(list, n, 3, entry(2, 20));
  TEST_ASSERT_EQUAL(2, n);
  TEST_ASSERT_EQUAL_HEX8(2, list[0].prefix[0]);   // strongest first
  n = mcDiscoverMerge(list, n, 3, entry(1, 40));  // same node again, stronger
  TEST_ASSERT_EQUAL(2, n);
  TEST_ASSERT_EQUAL_HEX8(1, list[0].prefix[0]);
  TEST_ASSERT_EQUAL_INT8(40, list[0].snrUsX4);
  n = mcDiscoverMerge(list, n, 3, entry(3, 0));
  n = mcDiscoverMerge(list, n, 3, entry(4, 0));   // full: dropped
  TEST_ASSERT_EQUAL(3, n);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_airtime_pct_basic);
  RUN_TEST(test_airtime_pct_wrap);
  RUN_TEST(test_airtime_pct_clamp);
  RUN_TEST(test_parse_discover_ok);
  RUN_TEST(test_parse_discover_short);
  RUN_TEST(test_parse_discover_wrong_type);
  RUN_TEST(test_parse_discover_stale_tag);
  RUN_TEST(test_merge_dedup_sorted);
  return UNITY_END();
}
