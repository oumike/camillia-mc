// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <stdio.h>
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

static void test_tx_stage() {
  McTxStage none = mcTxStage(false, false, 8);
  TEST_ASSERT_EQUAL(0, none.gain_db);
  TEST_ASSERT_EQUAL(22, none.chip_max);
  McTxStage full = mcTxStage(true, true, 8);   // 30 dBm at the antenna
  TEST_ASSERT_EQUAL(30, full.chip_max + full.gain_db);
  McTxStage held = mcTxStage(true, false, 8);  // held to the bare chip's 22
  TEST_ASSERT_EQUAL(22, held.chip_max + held.gain_db);
  TEST_ASSERT_EQUAL(14, mcTxChipDbm(held, 22));
  TEST_ASSERT_EQUAL(-9, mcTxChipDbm(held, -9));
  TEST_ASSERT_EQUAL(22, mcTxChipDbm(full, 22));
}

static void test_pager_and_vibration_round_trip() {
  McCfgSnapshot s{};
  s.has = MC_CFG_PAGER | MC_CFG_PAGER_HP | MC_CFG_VIBRATION;
  s.pager_1w = true;
  s.vibration = 4;
  char buf[512];
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_NOT_NULL(strstr(buf, "pager_module: pager1w\n"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "vibration: heartbeat\n"));
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX32(s.has, r.has);
  TEST_ASSERT_TRUE(r.pager_1w);
  TEST_ASSERT_FALSE(r.pager_high_power);
  TEST_ASSERT_EQUAL(4, r.vibration);
  const char* bad = "format: \"camillia-mc 1\"\npager_module: pager2w\nvibration: buzz\n"
                    "pager_high_power: maybe\n# end of Camillia settings\n";
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
}

static void test_global_round_trip() {
  McCfgSnapshot s{};
  s.has = MC_CFG_GLOBAL;
  s.global_on = true;
  char buf[256];
  McCfgSnapshot r;
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX32(MC_CFG_GLOBAL, r.has);
  TEST_ASSERT_TRUE(r.global_on);
  s.global_on = false;
  n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_FALSE(r.global_on);
}

static void test_keyboard_blink_round_trip() {
  for (int i = 0; i < 2; i++) {
    const bool on = i == 0;
    McCfgSnapshot s{}, r;
    s.has = MC_CFG_KB_BLINK;
    s.kb_blink = on;
    char buf[256];
    const size_t n = mcCfgWrite(s, false, buf, sizeof buf);
    TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
    TEST_ASSERT_EQUAL_HEX32(MC_CFG_KB_BLINK, r.has);
    TEST_ASSERT_EQUAL(on, r.kb_blink);
  }
}

static void test_orientation_round_trip() {
  for (uint8_t o = 0; o < 4; o++) {
    McCfgSnapshot s;
    memset(&s, 0, sizeof s);
    s.has = MC_CFG_ORIENT;
    s.orientation = o;
    char buf[512];
    const size_t n = mcCfgWrite(s, false, buf, sizeof buf);
    McCfgSnapshot r;
    TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
    TEST_ASSERT_EQUAL_HEX32(MC_CFG_ORIENT, r.has);
    TEST_ASSERT_EQUAL(o, r.orientation);
  }
  const char* bad = "format: \"camillia-mc 1\"\norientation: sideways\n# end of Camillia settings\n";
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
}

static void test_chat_style_round_trip() {
  for (uint8_t style = 0; style < 4; style++) {
    McCfgSnapshot s{}, r;
    s.has = MC_CFG_CHAT_STYLE;
    s.chat_style = style;
    char buf[256];
    size_t n = mcCfgWrite(s, false, buf, sizeof buf);
    TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
    TEST_ASSERT_EQUAL_HEX32(MC_CFG_CHAT_STYLE, r.has);
    TEST_ASSERT_EQUAL(style, r.chat_style);
  }
  McCfgSnapshot r;
  const char* bad = "format: \"camillia-mc 1\"\nchat_style: fancy\n# end of Camillia settings\n";
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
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

static McCfgSnapshot optsSnapshot() {
  McCfgSnapshot s;
  memset(&s, 0, sizeof s);
  mcOptsDefaults(s.opts);
  McMeshOpts& m = s.opts;
  m.manual_add = 1;
  m.autoadd_config = MC_AUTOADD_CHAT | MC_AUTOADD_ROOM;   // overwrite off
  m.autoadd_max_hops = 3;
  m.telem_base = MC_TELEM_ALL;
  m.telem_loc = MC_TELEM_FLAGS;
  m.telem_env = MC_TELEM_DENY;
  m.multi_acks = 1;
  m.airtime_factor = 2.5f;
  m.rx_delay_base = 4.0f;
  m.rx_boost = false;
  m.client_repeat = true;
  m.path_hash_mode = 2;
  strcpy(m.scope_name, "#home");
  m.manual_lat = -33123456;
  m.manual_lon = 151654321;
  s.opts_has = 0x7FFF;
  s.has = MC_CFG_BLE | MC_CFG_BLE_PIN | MC_CFG_USB_COMP;
  s.ble_on = true;
  s.ble_pin = 123456;
  s.usb_companion = true;
  return s;
}

static void test_opts_roundtrip() {
  McCfgSnapshot s = optsSnapshot();
  char buf[2048];
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_TRUE(n > 0);
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX32(0x7FFF, r.opts_has);
  TEST_ASSERT_EQUAL_HEX32(s.has, r.has);
  TEST_ASSERT_EQUAL(1, r.opts.manual_add);
  TEST_ASSERT_EQUAL_HEX8(MC_AUTOADD_CHAT | MC_AUTOADD_ROOM, r.opts.autoadd_config);
  TEST_ASSERT_EQUAL(3, r.opts.autoadd_max_hops);
  TEST_ASSERT_EQUAL(MC_TELEM_ALL, r.opts.telem_base);
  TEST_ASSERT_EQUAL(MC_TELEM_FLAGS, r.opts.telem_loc);
  TEST_ASSERT_EQUAL(MC_TELEM_DENY, r.opts.telem_env);
  TEST_ASSERT_EQUAL(1, r.opts.multi_acks);
  TEST_ASSERT_EQUAL_FLOAT(2.5f, r.opts.airtime_factor);
  TEST_ASSERT_EQUAL_FLOAT(4.0f, r.opts.rx_delay_base);
  TEST_ASSERT_FALSE(r.opts.rx_boost);
  TEST_ASSERT_TRUE(r.opts.client_repeat);
  TEST_ASSERT_EQUAL(2, r.opts.path_hash_mode);
  TEST_ASSERT_EQUAL_STRING("#home", r.opts.scope_name);
  TEST_ASSERT_EQUAL_INT32(-33123456, r.opts.manual_lat);
  TEST_ASSERT_EQUAL_INT32(151654321, r.opts.manual_lon);
  TEST_ASSERT_TRUE(r.ble_on);
  TEST_ASSERT_EQUAL_UINT32(123456, r.ble_pin);
  TEST_ASSERT_TRUE(r.usb_companion);
}

static void test_partial_opts_keep_has_bits() {
  const char* text = "format: \"camillia-mc 1\"\nextra_acks: 2\nmanual_lat: 10.5\n# end of Camillia settings\n";
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(text, strlen(text), r));
  TEST_ASSERT_EQUAL_HEX32(MC_OPT_MULTI_ACKS, r.opts_has);   // lat without lon is dropped
  McMeshOpts dev;
  mcOptsDefaults(dev);
  dev.airtime_factor = 3.0f;
  dev.autoadd_config = MC_AUTOADD_OVERWRITE | MC_AUTOADD_SENSOR;
  mcOptsMerge(dev, r.opts, r.opts_has);
  TEST_ASSERT_EQUAL(2, dev.multi_acks);
  TEST_ASSERT_EQUAL_FLOAT(3.0f, dev.airtime_factor);
  TEST_ASSERT_EQUAL_HEX8(MC_AUTOADD_OVERWRITE | MC_AUTOADD_SENSOR, dev.autoadd_config);
  TEST_ASSERT_EQUAL_INT32(0, dev.manual_lat);
}

static void test_opts_out_of_range_dropped() {
  const char* text =
      "format: \"camillia-mc 1\"\nairtime_factor: 12\nextra_acks: 3\npath_hash_bytes: 4\n"
      "telemetry_base: maybe\ncontacts_auto_add_types: \"chat,toaster\"\nmanual_lat: 91\nmanual_lon: 0\n"
      "bluetooth_pin: 12345\n# end of Camillia settings\n";
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(text, strlen(text), r));
  TEST_ASSERT_EQUAL_HEX32(0, r.opts_has);
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
}

static void test_sound_roundtrip_and_bounds() {
  McCfgSnapshot s;
  memset(&s, 0, sizeof s);
  s.has = MC_CFG_ALERT_SOUND | MC_CFG_ALERT_MUTE | MC_CFG_STARTUP_SOUND | MC_CFG_VOLUME;
  s.alert_sound = MC_ALERT_BASS;
  s.alert_muted = true;
  s.startup_sound = true;
  s.volume_pct = 30;
  char buf[512];
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_TRUE(n > 0);
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX32(s.has, r.has);
  TEST_ASSERT_EQUAL(MC_ALERT_BASS, r.alert_sound);
  TEST_ASSERT_TRUE(r.alert_muted);
  TEST_ASSERT_TRUE(r.startup_sound);
  TEST_ASSERT_EQUAL(30, r.volume_pct);

  const char* bad = "format: \"camillia-mc 1\"\nalert_sound: off\nvolume: 101\n"
                    "alerts_muted: perhaps\nstartup_sound: maybe\n# end of Camillia settings\n";
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
}

// A field with a bit but no line in the file, or a line nobody reads, fails here.
static void test_every_field_round_trips() {
  static McCfgSnapshot s, r;
  static char buf[12 * 1024];
  s = McCfgSnapshot{};
  s.has = MC_CFG_ALL;
  s.opts_has = MC_OPT_ALL;
  snprintf(s.node_name, sizeof s.node_name, "Node");
  s.radio = eu();
  s.share_loc = s.gps_on = s.wifi_on = s.ble_on = s.usb_companion = s.alert_muted = true;
  s.startup_sound = s.pager_1w = s.pager_high_power = s.global_on = s.kb_blink = true;
  s.wifi_ap = s.nav_bar = s.chan_panel_locked = s.ota_boot_check = true;
  snprintf(s.wifi_ssid, sizeof s.wifi_ssid, "home net");
  snprintf(s.wifi_pass, sizeof s.wifi_pass, "p\"w # 1");
  s.wifi_saved_count = 2;
  snprintf(s.wifi_saved[0].ssid, sizeof s.wifi_saved[0].ssid, "open");
  snprintf(s.wifi_saved[1].ssid, sizeof s.wifi_saved[1].ssid, "work: 5G");
  snprintf(s.wifi_saved[1].pass, sizeof s.wifi_saved[1].pass, " spaced ");
  s.brightness = 70;
  s.screen_on_secs = 120;
  s.ui_theme = 3;
  s.ui_mode = s.clock_format = s.display_units = s.alert_sound = s.nav_align = s.ota_channel = 1;
  s.volume_pct = 40;
  s.kb_level = 160;
  for (int i = 0; i < 5; i++) s.quick_tiles[i] = (uint8_t)(9 - i);
  s.kb_light_on = s.ext_antenna = true;
  s.kb_timeout_secs = 30;
  s.blink_timeout_secs = 300;
  s.text_size = s.chat_style = s.orientation = s.vibration = 2;
  s.ble_pin = 123456;
  snprintf(s.tz, sizeof s.tz, "EST5EDT");
  snprintf(s.ntp, sizeof s.ntp, "pool.ntp.org");
  for (int i = 0; i < 64; i++) s.identity[i] = (uint8_t)(i + 1);
  s.identity_len = 64;
  s.opts.manual_add = 1;
  s.opts.autoadd_config = 0x1F;
  s.opts.autoadd_max_hops = 3;
  s.opts.telem_base = s.opts.telem_loc = s.opts.telem_env = 1;
  s.opts.multi_acks = 1;
  s.opts.airtime_factor = 2.0f;
  s.opts.rx_delay_base = 1.5f;
  s.opts.rx_boost = s.opts.client_repeat = true;
  s.opts.path_hash_mode = 1;
  snprintf(s.opts.scope_name, sizeof s.opts.scope_name, "#on");
  s.opts.manual_lat = 43700000;
  s.opts.manual_lon = -79400000;
  const size_t n = mcCfgWrite(s, true, buf, sizeof buf);
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX64(s.has, r.has);
  TEST_ASSERT_EQUAL_HEX32(s.opts_has, r.opts_has);
  // Written again, the file is the same: every value came back too.
  static char again[12 * 1024];
  TEST_ASSERT_EQUAL(n, mcCfgWrite(r, true, again, sizeof again));
  TEST_ASSERT_EQUAL_STRING(buf, again);
  TEST_ASSERT_EQUAL(2, r.wifi_saved_count);
  TEST_ASSERT_EQUAL_STRING("", r.wifi_saved[0].pass);
  TEST_ASSERT_EQUAL_STRING(" spaced ", r.wifi_saved[1].pass);
  TEST_ASSERT_EQUAL(1, r.nav_align);
  TEST_ASSERT_EQUAL(160, r.kb_level);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(s.quick_tiles, r.quick_tiles, 5);
  TEST_ASSERT_TRUE(r.kb_light_on);
  TEST_ASSERT_TRUE(r.ext_antenna);
  TEST_ASSERT_EQUAL(30, r.kb_timeout_secs);
  TEST_ASSERT_EQUAL(300, r.blink_timeout_secs);
}

static void test_channels_round_trip() {
  static McCfgSnapshot s, r;
  static char buf[12 * 1024];   // the device's export buffer
  s = McCfgSnapshot{};
  auto add = [](const char* name, uint8_t fill, uint8_t len) {
    McCfgChannel& c = s.channels[s.channel_count++];
    snprintf(c.name, sizeof c.name, "%s", name);
    memset(c.secret, fill, len);
    c.secret_len = len;
  };
  add("Public", 0x8b, 16);
  add("#test", 0x12, 16);
  add("two words \"q\" # \\ :", 0x34, 32);
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL(3, r.channel_count);
  for (int i = 0; i < 3; i++) {
    TEST_ASSERT_EQUAL_STRING(s.channels[i].name, r.channels[i].name);
    TEST_ASSERT_EQUAL(s.channels[i].secret_len, r.channels[i].secret_len);
    TEST_ASSERT_EQUAL_MEMORY(s.channels[i].secret, r.channels[i].secret, 32);
  }

  // Every slot in use, with the longest names, all escaped, still fits.
  s.channel_count = 0;
  while (s.channel_count < kMcCfgMaxChannels) add("\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"", 0xfe, 32);
  n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_LESS_THAN(sizeof buf - 3000, n);   // the settings need under 3000
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL(kMcCfgMaxChannels, r.channel_count);

  // Bad keys and missing names are left out; the rest of the file still loads.
  const char* bad =
      "format: \"camillia-mc 1\"\n"
      "channel: \"zz Bad\"\n"
      "channel: \"8b8b Short\"\n"
      "channel: \"8b8b8b8b8b8b8b8b8b8b8b8b8b8b8b8b\"\n"
      "channel: \"8b8b8b8b8b8b8b8b8b8b8b8b8b8b8b8b \"\n"
      "channel: \"8b8b8b8b8b8b8b8b8b8b8b8b8b8b8b8b Good\"\n"
      "# end of Camillia settings\n";
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL(1, r.channel_count);
  TEST_ASSERT_EQUAL_STRING("Good", r.channels[0].name);
}

static void test_contacts_round_trip() {
  static McCfgSnapshot s, r;
  static char buf[kMcCfgTextCap];
  s = McCfgSnapshot{};
  auto add = [](const char* name, uint8_t fill, uint8_t type, uint8_t flags, int32_t lat, int32_t lon) {
    McCfgContact& c = s.contacts[s.contact_count++];
    memset(c.pub_key, fill, sizeof c.pub_key);
    snprintf(c.name, sizeof c.name, "%s", name);
    c.type = type;
    c.flags = flags;
    c.lat = lat;
    c.lon = lon;
    c.last_advert = 4000000000u;   // past a 32-bit long
    c.lastmod = 1766000100u;
  };
  add("Hill", 0x01, 2, 1, 43700001, -79400001);
  add(" two  words \"q\" # \\ : ", 0xab, 1, 0x0E, -90000000, 180000000);
  add("", 0xff, 3, 0xff, 0, 0);
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL(3, r.contact_count);
  TEST_ASSERT_EQUAL_MEMORY(s.contacts, r.contacts, 3 * sizeof(McCfgContact));

  // Every contact and channel, with the longest names, all escaped, still fits.
  s.contact_count = 0;
  while (s.contact_count < kMcCfgMaxContacts)
    add("\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"", 0xfe, 15, 255, -89999999, -179999999);
  while (s.channel_count < kMcCfgMaxChannels) {
    McCfgChannel& c = s.channels[s.channel_count++];
    memset(c.name, '"', sizeof c.name - 1);
    memset(c.secret, 0xfe, sizeof c.secret);
    c.secret_len = 32;
  }
  n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_LESS_THAN(sizeof buf - 3000, n);   // the settings need under 3000
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL(kMcCfgMaxContacts, r.contact_count);
  TEST_ASSERT_EQUAL(kMcCfgMaxChannels, r.channel_count);
  TEST_ASSERT_EQUAL_MEMORY(s.contacts, r.contacts, sizeof s.contacts);

  // Each bad one is left out; the rest of the file still loads.
#define KEY "0101010101010101010101010101010101010101010101010101010101010101"
  const char* bad =
      "format: \"camillia-mc 1\"\n"
      "contact: \"0101 1 0 0 0 1 1 Short key\"\n"
      "contact: \"0000000000000000000000000000000000000000000000000000000000000000 1 0 0 0 1 1 Zero\"\n"
      "contact: \"" KEY " 0 0 0 0 1 1 Type\"\n"
      "contact: \"" KEY " 1 256 0 0 1 1 Flags\"\n"
      "contact: \"" KEY " 1 0 91 0 1 1 Lat\"\n"
      "contact: \"" KEY " 1 0 0 0 -1 1 Time\"\n"
      "contact: \"" KEY " 1 0 0 0 1 4294967296 Time\"\n"
      "contact: \"" KEY " 1 0 0 0 1\"\n"
      "contact: \"" KEY " 1 0 0 0 1 1 A name that is too long to be stored\"\n"
      "contact: \"" KEY " 1 0 0 0 1 1 Good\"\n"
      "# end of Camillia settings\n";
#undef KEY
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL(1, r.contact_count);
  TEST_ASSERT_EQUAL_STRING("Good", r.contacts[0].name);
}

static void test_text_size_roundtrip_and_bounds() {
  McCfgSnapshot s;
  memset(&s, 0, sizeof s);
  s.has = MC_CFG_TEXT_SIZE;
  s.text_size = 3;
  char buf[256];
  size_t n = mcCfgWrite(s, false, buf, sizeof buf);
  TEST_ASSERT_TRUE(n > 0);
  McCfgSnapshot r;
  TEST_ASSERT_TRUE(mcCfgParse(buf, n, r));
  TEST_ASSERT_EQUAL_HEX32(MC_CFG_TEXT_SIZE, r.has);
  TEST_ASSERT_EQUAL(3, r.text_size);

  const char* bad = "format: \"camillia-mc 1\"\ntext_size: 4\n# end of Camillia settings\n";
  TEST_ASSERT_TRUE(mcCfgParse(bad, strlen(bad), r));
  TEST_ASSERT_EQUAL_HEX32(0, r.has);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_radio_ranges);
  RUN_TEST(test_every_preset_is_valid);
  RUN_TEST(test_preset_match_ignores_tx_power);
  RUN_TEST(test_tx_stage);
  RUN_TEST(test_pager_and_vibration_round_trip);
  RUN_TEST(test_global_round_trip);
  RUN_TEST(test_keyboard_blink_round_trip);
  RUN_TEST(test_chat_style_round_trip);
  RUN_TEST(test_orientation_round_trip);
  RUN_TEST(test_round_trip_without_key);
  RUN_TEST(test_round_trip_with_key);
  RUN_TEST(test_truncated_or_foreign_file_refused);
  RUN_TEST(test_bad_fields_dropped);
  RUN_TEST(test_identity_lengths);
  RUN_TEST(test_opts_roundtrip);
  RUN_TEST(test_partial_opts_keep_has_bits);
  RUN_TEST(test_opts_out_of_range_dropped);
  RUN_TEST(test_sound_roundtrip_and_bounds);
  RUN_TEST(test_text_size_roundtrip_and_bounds);
  RUN_TEST(test_channels_round_trip);
  RUN_TEST(test_contacts_round_trip);
  RUN_TEST(test_every_field_round_trips);
  return UNITY_END();
}
