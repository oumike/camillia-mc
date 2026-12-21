// SPDX-License-Identifier: GPL-3.0-or-later
// OTA version rules: ordering, the signed version marker, and what an install
// may move to.
#include <unity.h>
#include <string.h>
#include "ota_version.h"

void setUp() {}
void tearDown() {}

static void feedAll(OtaVersionScan &s, const char *data, size_t len, size_t chunk) {
    for (size_t i = 0; i < len; i += chunk) {
        size_t n = (len - i < chunk) ? len - i : chunk;
        s.feed((const uint8_t *)data + i, n);
    }
}

static void test_finds_marker_across_chunk_boundaries() {
    static const char img[] = "\x00\x01junk CMC-APP-VERSION:v1.2.3\n more junk";
    for (size_t chunk = 1; chunk <= sizeof(img); chunk++) {
        OtaVersionScan s;
        feedAll(s, img, sizeof(img) - 1, chunk);
        TEST_ASSERT_TRUE(s.found());
        TEST_ASSERT_EQUAL_STRING("v1.2.3", s.version());
    }
}

static void test_skips_bare_needle_literal() {
    // The search needle itself is in every image, followed by a NUL.
    static const char img[] = "CMC-APP-VERSION:\0pad CMC-APP-VERSION:v0.2.0-alpha.1\n";
    OtaVersionScan s;
    feedAll(s, img, sizeof(img) - 1, 7);
    TEST_ASSERT_TRUE(s.found());
    TEST_ASSERT_EQUAL_STRING("v0.2.0-alpha.1", s.version());
}

static void test_restarts_after_partial_match() {
    static const char img[] = "CMC-APP-CMC-APP-VERSION:v9\n";
    OtaVersionScan s;
    feedAll(s, img, sizeof(img) - 1, 3);
    TEST_ASSERT_TRUE(s.found());
    TEST_ASSERT_EQUAL_STRING("v9", s.version());
}

static void test_no_marker_or_unterminated() {
    OtaVersionScan a;
    feedAll(a, "nothing here", 12, 4);
    TEST_ASSERT_FALSE(a.found());

    // A version that never ends within the cap is rejected, not truncated.
    char img[128] = "CMC-APP-VERSION:";
    memset(img + 16, 'v', 100);
    OtaVersionScan b;
    feedAll(b, img, 116, 16);
    TEST_ASSERT_FALSE(b.found());
}

static void test_first_marker_wins() {
    static const char img[] = "CMC-APP-VERSION:v1\nCMC-APP-VERSION:v2\n";
    OtaVersionScan s;
    feedAll(s, img, sizeof(img) - 1, 5);
    TEST_ASSERT_EQUAL_STRING("v1", s.version());
}

static void test_version_ordering() {
    TEST_ASSERT_TRUE(compareVersionTags("v0.1.0", "v0.1.1") < 0);
    TEST_ASSERT_TRUE(compareVersionTags("v0.2.0-alpha.3", "v0.2.0") < 0);
    TEST_ASSERT_TRUE(compareVersionTags("v0.2.0-alpha.3", "v0.2.0-alpha.10") < 0);
    TEST_ASSERT_TRUE(compareVersionTags("v0.2.0-alpha.1", "v0.1.9") > 0);
    TEST_ASSERT_EQUAL(0, compareVersionTags("v1.0.0", "v1.0.0"));
}

static void test_stable_install_policy() {
    TEST_ASSERT_TRUE(otaInstallVersionAllowed("v0.1.0", "v0.1.1", false, false));
    // The replay this guards against: an older signed release.
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.2.0", "v0.1.0", false, false));
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.2.0", "v0.2.0", false, false));
    TEST_ASSERT_TRUE(otaInstallVersionAllowed("v0.2.0", "v0.2.0", false, true));
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.1.0", "v0.2.0-alpha.1", false, false));
    // Leaving the alpha track for stable is a deliberate step down.
    TEST_ASSERT_TRUE(otaInstallVersionAllowed("v0.2.0-alpha.1", "v0.1.9", false, false));
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.2.0", "", false, true));
}

static void test_alpha_install_policy() {
    TEST_ASSERT_TRUE(otaInstallVersionAllowed("v0.2.0-alpha.1", "v0.2.0-alpha.2", true, false));
    TEST_ASSERT_TRUE(otaInstallVersionAllowed("v0.2.0-alpha.3", "v0.2.0", true, false));
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.2.0-alpha.3", "v0.2.0-alpha.2", true, false));
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.2.0-alpha.1", "v0.1.9", true, false));
    // Joining the track from stable: an alpha of this version, not an old one.
    TEST_ASSERT_TRUE(otaInstallVersionAllowed("v0.2.0", "v0.2.0-alpha.3", true, false));
    TEST_ASSERT_FALSE(otaInstallVersionAllowed("v0.2.0", "v0.1.0-alpha.1", true, false));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_version_ordering);
    RUN_TEST(test_stable_install_policy);
    RUN_TEST(test_alpha_install_policy);
    RUN_TEST(test_finds_marker_across_chunk_boundaries);
    RUN_TEST(test_skips_bare_needle_literal);
    RUN_TEST(test_restarts_after_partial_match);
    RUN_TEST(test_no_marker_or_unterminated);
    RUN_TEST(test_first_marker_wins);
    return UNITY_END();
}
