// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_cfg_text.h"
#include "mc/mc_radio.h"

void setUp() {}
void tearDown() {}

static McRadioParams eu() { return McRadioParams{869.618f, 62.5f, 8, 8, 22}; }

static void test_radio_ranges() {
  McRadioParams p = eu();
  TEST_ASSERT_TRUE(mcRadioValid(p));
  p.tx_power = 23;
  TEST_ASSERT_FALSE(mcRadioValid(p));
  p = eu();
  p.tx_power = -10;
  TEST_ASSERT_FALSE(mcRadioValid(p));
  p = eu();
  p.bw = 100.0f;   // not a bandwidth the SX1262 has
  TEST_ASSERT_FALSE(mcRadioValid(p));
  p = eu();
  p.freq = 149.9f;
  TEST_ASSERT_FALSE(mcRadioValid(p));
  p = eu();
  p.sf = 13;
  TEST_ASSERT_FALSE(mcRadioValid(p));
  p = eu();
  p.cr = 4;
  TEST_ASSERT_FALSE(mcRadioValid(p));
  TEST_ASSERT_EQUAL(-1, mcRadioBwIndex(0.0f));
  TEST_ASSERT_EQUAL(0, mcRadioBwIndex(7.8f));
}

static void test_every_preset_is_valid() {
  for (int i = 0; i < kMcRadioPresetCount; i++) {
    McRadioParams p = eu();
    mcRadioApplyPreset(i, p);
    TEST_ASSERT_TRUE_MESSAGE(mcRadioValid(p), kMcRadioPresets[i].label);
  }
}

static void test_preset_match_ignores_tx_power() {
  McRadioParams p = eu();
  p.tx_power = 10;
  int idx = mcRadioPresetMatch(p);
  TEST_ASSERT_TRUE(idx >= 0);
  TEST_ASSERT_EQUAL_STRING("EU/UK (Narrow)", kMcRadioPresets[idx].label);
  p.sf = 9;
  TEST_ASSERT_EQUAL(-1, mcRadioPresetMatch(p));
  // Applying a preset keeps the TX power.
  mcRadioApplyPreset(idx, p);
  TEST_ASSERT_EQUAL(8, p.sf);
  TEST_ASSERT_EQUAL(10, p.tx_power);
}

static McCfgSnapshot sample() {
  McCfgSnapshot s{};
  s.has = MC_CFG_NAME | MC_CFG_RADIO | MC_CFG_GPS | MC_CFG_WIFI_SSID | MC_CFG_WIFI_PASS |
          MC_CFG_SCREEN_ON | MC_CFG_TZ | MC_CFG_IDENTITY;
  strcpy(s.node_name, "Ana \"the\" node");
  s.radio = eu();
  s.radio.tx_power = 17;
  s.gps_on = true;
  strcpy(s.wifi_ssid, "home # net");
  strcpy(s.wifi_pass, "p\\ss: word");
  s.screen_on_secs = 120;
  strcpy(s.tz, "CET-1CEST,M3.5.0,M10.5.0/3");
  s.identity_len = 64;
  for (int i = 0; i < 64; i++) s.identity[i] = (uint8_t)(i * 7);
  return s;
}

static void test_round_trip_without_key() {
  McCfgSnapshot s = sample();
  char buf[1024];
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_NULL(strstr(buf, "private_key"));
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX32(s.has & ~MC_CFG_IDENTITY, r.has);
  TEST_ASSERT_EQUAL_STRING(s.node_name, r.node_name);
  TEST_ASSERT_EQUAL_STRING(s.wifi_ssid, r.wifi_ssid);
  TEST_ASSERT_EQUAL_STRING(s.wifi_pass, r.wifi_pass);
  TEST_ASSERT_EQUAL_STRING(s.tz, r.tz);
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 869.618f, r.radio.freq);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 62.5f, r.radio.bw);
  TEST_ASSERT_EQUAL(8, r.radio.sf);
  TEST_ASSERT_EQUAL(17, r.radio.tx_power);
  TEST_ASSERT_EQUAL(120, r.screen_on_secs);
  TEST_ASSERT_TRUE(r.gps_on);
}

static void test_round_trip_with_key() {
  McCfgSnapshot s = sample();
  char buf[1024];
  size_t n = mcCfgWrite(s, true, buf, sizeof buf);
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_TRUE(r.has & MC_CFG_IDENTITY);
  TEST_ASSERT_EQUAL(64, r.identity_len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(s.identity, r.identity, 64);
}

static void test_truncated_or_foreign_file_refused() {
  McCfgSnapshot s = sample();
  char buf[1024];
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  McCfgSnapshot r;
  TEST_ASSERT_FALSE(mcCfgParse(buf, n - 10, r));   // end marker cut off
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
  const char* mt = "# start of Meshtastic configure yaml\nwifi_ssid: x\n# end of Camillia settings\n";
  TEST_ASSERT_FALSE(mcCfgParse(mt, strlen(mt), r));
  TEST_ASSERT_EQUAL(0, mcCfgWrite(s, false, buf, 40));   // does not fit
}

static void test_bad_fields_dropped() {
  const char* text =
      "format: \"camillia-mc 1\"\r\n"
      "radio_freq: 869.618\n"
      "radio_bw: 100\n"           // not a radio bandwidth: radio refused whole
      "radio_sf: 8\nradio_cr: 8\nradio_tx_power: 22\n"
      "brightness: 5\n"           // below 10
      "gps_enabled: maybe\n"
      "node_name: \"\"\n"
      "private_key: abcd\n"       // 2 bytes: not an identity
      "share_location: yes   # comment\n"
      "some_future_key: 1\n"
      "# end of Camillia settings\n";
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(text, strlen(text), r));
  TEST_ASSERT_EQUAL_HEX32(MC_CFG_SHARE_LOC, r.has);
  TEST_ASSERT_TRUE(r.share_loc);
}

static void test_identity_lengths() {
  TEST_ASSERT_TRUE(mcIdentityLenValid(64));
  TEST_ASSERT_TRUE(mcIdentityLenValid(96));
  TEST_ASSERT_FALSE(mcIdentityLenValid(32));
  uint8_t out[4];
  TEST_ASSERT_EQUAL(-1, mcHexDecode("abc", out, sizeof out));
  TEST_ASSERT_EQUAL(-1, mcHexDecode("zz", out, sizeof out));
  TEST_ASSERT_EQUAL(-1, mcHexDecode("0011223344", out, sizeof out));
  TEST_ASSERT_EQUAL(2, mcHexDecode("A0ff", out, sizeof out));
  TEST_ASSERT_EQUAL_HEX8(0xA0, out[0]);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_radio_ranges);
  RUN_TEST(test_every_preset_is_valid);
  RUN_TEST(test_preset_match_ignores_tx_power);
  RUN_TEST(test_round_trip_without_key);
  RUN_TEST(test_round_trip_with_key);
  RUN_TEST(test_truncated_or_foreign_file_refused);
  RUN_TEST(test_bad_fields_dropped);
  RUN_TEST(test_identity_lengths);
  return UNITY_END();
}
