// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Slot rules and the settings-file names of the Quick settings tiles.
#include <string.h>
#include <unity.h>

#include "quick_toggles.h"

void setUp() {}
void tearDown() {}

static bool allSupported(uint8_t id) { return id < qtog::COUNT; }
static bool noBluetooth(uint8_t id) { return id < qtog::COUNT && id != qtog::BLUETOOTH; }

static void test_sanitize_keeps_valid_slots() {
    uint8_t s[5] = {qtog::GPS, qtog::WIFI, qtog::GLOBAL, qtog::SEND_ADVERT, qtog::NAV_BAR};
    const uint8_t want[5] = {qtog::GPS, qtog::WIFI, qtog::GLOBAL, qtog::SEND_ADVERT, qtog::NAV_BAR};
    qtog::sanitizeSlots(s, allSupported);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, s, 5);
}

static void test_sanitize_unknown_id_takes_slot_default() {
    uint8_t s[5] = {0xFF, qtog::BLUETOOTH, qtog::GPS, 200, qtog::GLOBAL};
    qtog::sanitizeSlots(s, allSupported);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(qtog::kDefaultSlots, s, 5);
}

static void test_sanitize_duplicate_later_slot_replaced() {
    uint8_t s[5] = {qtog::WIFI, qtog::WIFI, qtog::GPS, qtog::WEB_CONFIG, qtog::GLOBAL};
    qtog::sanitizeSlots(s, allSupported);
    TEST_ASSERT_EQUAL_UINT8(qtog::WIFI, s[0]);
    TEST_ASSERT_EQUAL_UINT8(qtog::BLUETOOTH, s[1]);
}

static void test_sanitize_unsupported_default_takes_first_unused_supported() {
    uint8_t s[5];
    memcpy(s, qtog::kDefaultSlots, sizeof s);
    qtog::sanitizeSlots(s, noBluetooth);
    TEST_ASSERT_EQUAL_UINT8(qtog::SHARE_LOCATION, s[1]);
}

static void test_picker_excludes_current_and_unsupported() {
    const uint8_t s[5] = {qtog::WIFI, qtog::GPS, qtog::WEB_CONFIG, qtog::GLOBAL, qtog::SHARE_LOCATION};
    uint8_t out[qtog::COUNT];
    const int n = qtog::pickerCandidates(s, noBluetooth, out, qtog::COUNT);
    TEST_ASSERT_EQUAL_INT(qtog::COUNT - 6, n);   // five on the panel, and Bluetooth
    TEST_ASSERT_EQUAL_UINT8(qtog::MUTE_ALERTS, out[0]);
}

static void test_format_parse_round_trip() {
    char buf[128];
    qtog::formatSlots(qtog::kDefaultSlots, buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING("wifi,bluetooth,gps,web_config,global", buf);
    uint8_t s[5];
    TEST_ASSERT_TRUE(qtog::parseSlots(" send_advert, gps ,bogus", s));
    TEST_ASSERT_EQUAL_UINT8(qtog::SEND_ADVERT, s[0]);
    TEST_ASSERT_EQUAL_UINT8(qtog::GPS, s[1]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, s[2]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, s[4]);
    TEST_ASSERT_FALSE(qtog::parseSlots("", s));
}

// The settings file's buffer (mc_cfg_text.cpp) takes any five names.
static void test_longest_names_fit_the_settings_file() {
    size_t len[qtog::COUNT], total = 0;
    for (int i = 0; i < qtog::COUNT; i++) len[i] = strlen(qtog::key(i));
    for (int n = 0; n < 5; n++) {
        int best = 0;
        for (int i = 1; i < qtog::COUNT; i++) if (len[i] > len[best]) best = i;
        total += len[best] + 1;
        len[best] = 0;
    }
    TEST_ASSERT_LESS_OR_EQUAL(128, total);
}

static void test_every_id_has_unique_key() {
    for (int i = 0; i < qtog::COUNT; i++) {
        TEST_ASSERT_NOT_NULL(qtog::key(i));
        TEST_ASSERT_EQUAL_INT(i, qtog::fromKey(qtog::key(i)));
    }
    TEST_ASSERT_NULL(qtog::key(qtog::COUNT));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_sanitize_keeps_valid_slots);
    RUN_TEST(test_sanitize_unknown_id_takes_slot_default);
    RUN_TEST(test_sanitize_duplicate_later_slot_replaced);
    RUN_TEST(test_sanitize_unsupported_default_takes_first_unused_supported);
    RUN_TEST(test_picker_excludes_current_and_unsupported);
    RUN_TEST(test_format_parse_round_trip);
    RUN_TEST(test_longest_names_fit_the_settings_file);
    RUN_TEST(test_every_id_has_unique_key);
    return UNITY_END();
}
