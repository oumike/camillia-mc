// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "mc/mc_backup_json.h"

void setUp() {}
void tearDown() {}

static const char* kKey64 =
    "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
    "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
static const char* kPub =
    "a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0";

static McBackup g_b;

static bool parse(const char* text) { return mcBackupJsonParse(text, strlen(text), g_b); }

// The shape wadamesh's MyMesh::uiExportBackup writes.
static void test_wadamesh_backup() {
  char text[4096];
  snprintf(text, sizeof text,
           "{\n  \"name\": \"Mike \\\"T\\\"\",\n  \"public_key\": \"%s\",\n  \"private_key\": \"%s\",\n"
           "  \"radio_settings\": {\"frequency\": 869.6180, \"bandwidth\": 62.5, \"spreading_factor\": 8, "
           "\"coding_rate\": 8, \"tx_power\": 22},\n"
           "  \"position_settings\": {\"latitude\": 42.331400, \"longitude\": -83.045800},\n"
           "  \"other_settings\": null,\n  \"auto_add_settings\": null,\n"
           "  \"wadamesh_settings\": {\"version\": 1, \"airtime_factor\": 1.500, \"rx_boosted_gain\": 1, "
           "\"multi_acks\": 1, \"manual_add_contacts\": 1, \"autoadd_config\": 6, \"autoadd_max_hops\": 3, "
           "\"advert_loc_policy\": 1, \"telemetry_mode_base\": 2, \"telemetry_mode_loc\": 0, "
           "\"telemetry_mode_env\": 1, \"gps_enabled\": 1, \"gps_interval\": 900, \"path_hash_mode\": 1, "
           "\"rx_delay_base\": 0.000, \"buzzer_quiet\": 0, \"client_repeat\": 0, \"ble_pin\": 123456, "
           "\"gps_fuzz_m\": 0, \"region_scope\": \"#mi\"},\n"
           "  \"app_settings\": {\"version\": 1,\n"
           "    \"wifi\": {\"ssid\": \"home\", \"password\": \"pw\", \"radio\": 1, \"ble\": 0, \"chosen\": 1},\n"
           "    \"prefs\": {\"theme\": 3, \"quick_replies\": [\"a\", \"b\"], \"deep\": {\"x\": [1, 2, 3]}}\n  },\n"
           "  \"channels\": [\n"
           "    {\"name\": \"Public\", \"secret\": \"8b3387e9c5cdea6ac9e5edbaa115cd72\"},\n"
           "    {\"name\": \"Wide\", \"secret\": \"%s\"},\n"
           "    {\"name\": \"Odd\", \"secret\": \"8b33\"}\n  ],\n"
           "  \"contacts\": [\n"
           "    {\"type\": 2, \"name\": \"Hill\", \"custom_name\": null, \"public_key\": \"%s\", \"flags\": 1, "
           "\"latitude\": \"42.500000\", \"longitude\": \"-83.250000\", \"last_advert\": 1766000000, "
           "\"last_modified\": 1766000100, \"out_path\": null},\n"
           "    {\"type\": 1, \"name\": \"NoKey\", \"public_key\": \"abcd\"}\n  ]\n}\n",
           kPub, kKey64, kPub, kPub);
  TEST_ASSERT_TRUE(parse(text));
  const McCfgSnapshot& s = g_b.cfg;
  TEST_ASSERT_EQUAL_STRING("Mike \"T\"", s.node_name);
  TEST_ASSERT_TRUE(s.has & MC_CFG_RADIO);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 869.618f, s.radio.freq);
  TEST_ASSERT_EQUAL(8, s.radio.sf);
  TEST_ASSERT_EQUAL(22, s.radio.tx_power);
  TEST_ASSERT_TRUE(s.has & MC_CFG_IDENTITY);
  TEST_ASSERT_EQUAL(96, s.identity_len);
  TEST_ASSERT_EQUAL_HEX8(0xa1, s.identity[64]);
  TEST_ASSERT_TRUE(s.opts_has & MC_OPT_POSITION);
  TEST_ASSERT_EQUAL(42331400, s.opts.manual_lat);
  TEST_ASSERT_EQUAL(-83045800, s.opts.manual_lon);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.5f, s.opts.airtime_factor);
  TEST_ASSERT_EQUAL(6, s.opts.autoadd_config);
  TEST_ASSERT_EQUAL(3, s.opts.autoadd_max_hops);
  TEST_ASSERT_EQUAL(MC_TELEM_ALL, s.opts.telem_base);
  TEST_ASSERT_EQUAL(1, s.opts.path_hash_mode);
  TEST_ASSERT_EQUAL_STRING("#mi", s.opts.scope_name);
  TEST_ASSERT_TRUE(s.share_loc && s.gps_on);
  TEST_ASSERT_EQUAL(123456, s.ble_pin);
  TEST_ASSERT_EQUAL_STRING("home", s.wifi_ssid);
  TEST_ASSERT_EQUAL_STRING("pw", s.wifi_pass);

  TEST_ASSERT_EQUAL(2, g_b.cfg.channel_count);
  TEST_ASSERT_EQUAL_STRING("Public", g_b.cfg.channels[0].name);
  TEST_ASSERT_EQUAL(16, g_b.cfg.channels[0].secret_len);
  TEST_ASSERT_EQUAL_HEX8(0x8b, g_b.cfg.channels[0].secret[0]);
  TEST_ASSERT_EQUAL(32, g_b.cfg.channels[1].secret_len);
  TEST_ASSERT_EQUAL(1, g_b.cfg.contact_count);
  TEST_ASSERT_EQUAL_STRING("Hill", g_b.cfg.contacts[0].name);
  TEST_ASSERT_EQUAL(2, g_b.cfg.contacts[0].type);
  TEST_ASSERT_EQUAL(1, g_b.cfg.contacts[0].flags);
  TEST_ASSERT_EQUAL(42500000, g_b.cfg.contacts[0].lat);
  TEST_ASSERT_EQUAL(1766000100u, g_b.cfg.contacts[0].lastmod);
  TEST_ASSERT_EQUAL(2, g_b.skipped);   // the short channel secret and the short contact key
}

// The phone app's own backup: no wadamesh block, numbers for positions, and
// a writer that uses kHz and Hz.
static void test_stock_app_backup() {
  char text[1024];
  snprintf(text, sizeof text,
           "{\"name\":\"Base\",\"public_key\":\"%s\",\"private_key\":\"%s\","
           "\"radio_settings\":{\"frequency\":910525,\"bandwidth\":62500,\"spreading_factor\":7,"
           "\"coding_rate\":5,\"tx_power\":20},\"other_settings\":null,"
           "\"channels\":[],\"contacts\":[{\"type\":1,\"name\":\"Ann\",\"public_key\":\"%s\","
           "\"flags\":0,\"latitude\":-33.5,\"longitude\":151.25}]}",
           kPub, kKey64, kPub);
  TEST_ASSERT_TRUE(parse(text));
  TEST_ASSERT_TRUE(g_b.cfg.has & MC_CFG_RADIO);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 910.525f, g_b.cfg.radio.freq);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.5f, g_b.cfg.radio.bw);
  TEST_ASSERT_EQUAL(0u, g_b.cfg.opts_has);
  TEST_ASSERT_FALSE(g_b.cfg.has & (MC_CFG_GPS | MC_CFG_WIFI_SSID | MC_CFG_BLE_PIN));
  TEST_ASSERT_EQUAL(1, g_b.cfg.contact_count);
  TEST_ASSERT_EQUAL(-33500000, g_b.cfg.contacts[0].lat);
  TEST_ASSERT_EQUAL(151250000, g_b.cfg.contacts[0].lon);
}

static void test_bad_values_are_left_out() {
  TEST_ASSERT_TRUE(parse(
      "{\"name\":\"X\",\"private_key\":\"zz\","
      "\"radio_settings\":{\"frequency\":869.618,\"bandwidth\":62.5,\"spreading_factor\":8,"
      "\"coding_rate\":8,\"tx_power\":40},"
      "\"wadamesh_settings\":{\"multi_acks\":9,\"airtime_factor\":-1,\"ble_pin\":0,"
      "\"region_scope\":\"#a-scope-name-much-longer-than-thirty-bytes\"}}"));
  TEST_ASSERT_EQUAL(MC_CFG_NAME, g_b.cfg.has);
  TEST_ASSERT_EQUAL(0u, g_b.cfg.opts_has);
}

static void test_not_a_backup() {
  TEST_ASSERT_FALSE(parse("# Camillia for MeshCore settings\nformat: \"camillia-mc 1\"\n"));
  TEST_ASSERT_FALSE(parse("{\"name\": \"cut sho"));
  TEST_ASSERT_FALSE(parse("{\"unrelated\": 1}"));
  TEST_ASSERT_FALSE(parse("[1, 2]"));
  TEST_ASSERT_TRUE(mcBackupJsonLooksLike("\xEF\xBB\xBF \n{}", 7));
  TEST_ASSERT_FALSE(mcBackupJsonLooksLike("name: x", 7));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_wadamesh_backup);
  RUN_TEST(test_stock_app_backup);
  RUN_TEST(test_bad_values_are_left_out);
  RUN_TEST(test_not_a_backup);
  return UNITY_END();
}
