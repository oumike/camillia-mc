// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_opts.h"
#include "mc/mc_sha256.h"

void setUp() {}
void tearDown() {}

static void test_defaults_valid() {
  McMeshOpts o;
  mcOptsDefaults(o);
  TEST_ASSERT_TRUE(mcOptsValid(o));
  TEST_ASSERT_EQUAL_HEX8(MC_AUTOADD_OVERWRITE, o.autoadd_config);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, o.airtime_factor);
  TEST_ASSERT_TRUE(o.rx_boost);
  TEST_ASSERT_FALSE(o.client_repeat);
  TEST_ASSERT_EQUAL(0, o.manual_add);
}

static void test_ranges() {
  McMeshOpts o;
  mcOptsDefaults(o); o.airtime_factor = 9.1f; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.rx_delay_base = 20.1f; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.multi_acks = 3; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.autoadd_max_hops = 65; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.telem_loc = 3; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.path_hash_mode = 3; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.manual_lat = 90000001; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.manual_lon = -180000001; TEST_ASSERT_FALSE(mcOptsValid(o));
  mcOptsDefaults(o); o.airtime_factor = 12.0f; o.multi_acks = 9;
  mcOptsSanitize(o);
  TEST_ASSERT_TRUE(mcOptsValid(o));
}

static void test_repeat_freq_allowed() {
  TEST_ASSERT_TRUE(mcRepeatFreqAllowed(869495));
  TEST_ASSERT_TRUE(mcRepeatFreqAllowed(433000));
  TEST_ASSERT_TRUE(mcRepeatFreqAllowed(918000));
  TEST_ASSERT_FALSE(mcRepeatFreqAllowed(869618));
}

static void test_scope_key_matches_stock() {
  uint8_t want[32], k[16];
  mcSha256("#foo", 4, want);
  TEST_ASSERT_TRUE(mcScopeKey(" foo ", k));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(want, k, 16);
  TEST_ASSERT_TRUE(mcScopeKey("#foo", k));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(want, k, 16);
  const uint8_t zero[16] = {0};
  TEST_ASSERT_FALSE(mcScopeKey("", k));   TEST_ASSERT_EQUAL_HEX8_ARRAY(zero, k, 16);
  TEST_ASSERT_FALSE(mcScopeKey("#", k));  TEST_ASSERT_EQUAL_HEX8_ARRAY(zero, k, 16);
  TEST_ASSERT_FALSE(mcScopeKey("  ", k)); TEST_ASSERT_EQUAL_HEX8_ARRAY(zero, k, 16);
  TEST_ASSERT_FALSE(mcScopeKey(nullptr, k));
}

static void test_autoadd_type() {
  McMeshOpts o;
  mcOptsDefaults(o);
  for (uint8_t t = 0; t < 8; t++) TEST_ASSERT_TRUE(mcAutoAddType(o, t));
  o.manual_add = 1;
  o.autoadd_config = MC_AUTOADD_CHAT;
  TEST_ASSERT_TRUE(mcAutoAddType(o, MC_ADV_CHAT));
  TEST_ASSERT_FALSE(mcAutoAddType(o, MC_ADV_REPEATER));
  TEST_ASSERT_FALSE(mcAutoAddType(o, 7));
  o.autoadd_config = MC_AUTOADD_REPEATER | MC_AUTOADD_ROOM | MC_AUTOADD_SENSOR;
  TEST_ASSERT_TRUE(mcAutoAddType(o, MC_ADV_REPEATER));
  TEST_ASSERT_TRUE(mcAutoAddType(o, MC_ADV_ROOM));
  TEST_ASSERT_TRUE(mcAutoAddType(o, MC_ADV_SENSOR));
  TEST_ASSERT_FALSE(mcAutoAddType(o, MC_ADV_CHAT));
}

static void test_telem_permissions() {
  McMeshOpts o;
  mcOptsDefaults(o);
  TEST_ASSERT_EQUAL_HEX8(0, mcTelemPermissions(o, 0xFF, 0));
  o.telem_base = MC_TELEM_ALL;
  TEST_ASSERT_EQUAL_HEX8(MC_TELEM_PERM_BASE, mcTelemPermissions(o, 0, 0));
  o.telem_base = MC_TELEM_FLAGS;
  TEST_ASSERT_EQUAL_HEX8(MC_TELEM_PERM_BASE, mcTelemPermissions(o, 0x02, 0));
  TEST_ASSERT_EQUAL_HEX8(0, mcTelemPermissions(o, 0x01, 0));
  o.telem_loc = MC_TELEM_FLAGS;
  TEST_ASSERT_EQUAL_HEX8(MC_TELEM_PERM_BASE | MC_TELEM_PERM_LOC, mcTelemPermissions(o, 0x06, 0));
  TEST_ASSERT_EQUAL_HEX8(MC_TELEM_PERM_LOC, mcTelemPermissions(o, 0x06, MC_TELEM_PERM_BASE));
}

static void test_telem_no_base_no_reply() {
  McMeshOpts o;
  mcOptsDefaults(o);
  o.telem_loc = MC_TELEM_ALL;
  TEST_ASSERT_EQUAL_HEX8(0, mcTelemPermissions(o, 0, 0) & MC_TELEM_PERM_BASE);
}

static void test_rx_delay() {
  TEST_ASSERT_EQUAL(0, mcRxDelayMs(0.0f, 0.5f, 100));
  TEST_ASSERT_EQUAL(0, mcRxDelayMs(10.0f, 0.85f, 100));
  TEST_ASSERT_TRUE(mcRxDelayMs(10.0f, 0.0f, 100) > 0);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_valid);
  RUN_TEST(test_ranges);
  RUN_TEST(test_repeat_freq_allowed);
  RUN_TEST(test_scope_key_matches_stock);
  RUN_TEST(test_autoadd_type);
  RUN_TEST(test_telem_permissions);
  RUN_TEST(test_telem_no_base_no_reply);
  RUN_TEST(test_rx_delay);
  return UNITY_END();
}
