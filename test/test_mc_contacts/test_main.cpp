// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_contact_util.h"

void setUp() {}
void tearDown() {}

static void test_route_text_from_packed_path_len() {
  char buf[16];
  mcFormatRoute(MC_OUT_PATH_UNKNOWN, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("flood", buf);
  mcFormatRoute(0, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("direct", buf);
  mcFormatRoute(1, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("1 hop", buf);
  // Two-byte hashes (top bits 01), three hops: the hash size is not hops.
  mcFormatRoute(0x43, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("3 hops", buf);
  TEST_ASSERT_EQUAL_INT(-1, mcPathHops(MC_OUT_PATH_UNKNOWN));
  TEST_ASSERT_EQUAL_INT(3, mcPathHops(0x43));
}

static void test_path_hex_by_hash_size() {
  const uint8_t path[] = {0xA1, 0x3F, 0x07, 0xB2};
  char buf[48];
  mcFormatPath(path, 3, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("A1 > 3F > 07", buf);
  mcFormatPath(path, 0x42, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("A13F > 07B2", buf);
  mcFormatPath(path, MC_OUT_PATH_UNKNOWN, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("flood", buf);
  mcFormatPath(path, 0, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("direct", buf);
  // A buffer too small stops at a whole hop, terminated.
  char small[6];
  mcFormatPath(path, 3, small, sizeof small);
  TEST_ASSERT_EQUAL_STRING("A1", small);
}

static void test_age_buckets() {
  char buf[8];
  mcFormatAge(1000, 0, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("-", buf);
  mcFormatAge(1000, 990, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("now", buf);
  mcFormatAge(1000, 2000, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("now", buf);
  mcFormatAge(100000, 100000 - 300, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("5m", buf);
  mcFormatAge(100000, 100000 - 7200, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("2h", buf);
  mcFormatAge(1000000, 1000000 - 3 * 86400, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("3d", buf);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_route_text_from_packed_path_len);
  RUN_TEST(test_path_hex_by_hash_size);
  RUN_TEST(test_age_buckets);
  return UNITY_END();
}
