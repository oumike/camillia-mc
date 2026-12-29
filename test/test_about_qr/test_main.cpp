// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include <stdio.h>
#include "about_qr.h"

void setUp() {}
void tearDown() {}

static void checkFinders(const AboutQrCode &q) {
    const int s = q.size;
    TEST_ASSERT_TRUE(s >= 21 && (s - 17) % 4 == 0);
    // Outer ring corners and centres of all three finder patterns.
    TEST_ASSERT_TRUE(aboutQrModule(q, 0, 0));
    TEST_ASSERT_TRUE(aboutQrModule(q, 6, 6));
    TEST_ASSERT_TRUE(aboutQrModule(q, 3, 3));
    TEST_ASSERT_TRUE(aboutQrModule(q, s - 1, 0));
    TEST_ASSERT_TRUE(aboutQrModule(q, s - 4, 3));
    TEST_ASSERT_TRUE(aboutQrModule(q, 0, s - 1));
    TEST_ASSERT_TRUE(aboutQrModule(q, 3, s - 4));
    // Separators and the ring's light band.
    TEST_ASSERT_FALSE(aboutQrModule(q, 7, 7));
    TEST_ASSERT_FALSE(aboutQrModule(q, 1, 1));
    TEST_ASSERT_FALSE(aboutQrModule(q, s - 8, 0));
    // Timing pattern alternates along row 6.
    for (int x = 8; x < s - 8; x++) TEST_ASSERT_EQUAL(x % 2 == 0, aboutQrModule(q, x, 6));
    TEST_ASSERT_FALSE(aboutQrModule(q, -1, 0));
    TEST_ASSERT_FALSE(aboutQrModule(q, s, 0));
}

static void test_finders() {
    checkFinders(kAboutQrSite);
    checkFinders(kAboutQrGithub);
    checkFinders(kAboutQrWadamesh);
}

static void test_urls_match_header() {
    TEST_ASSERT_EQUAL_STRING(kAboutUrlSite, kAboutQrSite.url);
    TEST_ASSERT_EQUAL_STRING(kAboutUrlGithub, kAboutQrGithub.url);
    TEST_ASSERT_EQUAL_STRING(kAboutUrlWadamesh, kAboutQrWadamesh.url);
}

static void test_svg_quiet_zone() {
    static char buf[16384];
    const size_t n = aboutQrSvg(kAboutQrSite, buf, sizeof buf);
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL(strlen(buf), n);
    char vb[48];
    const int full = kAboutQrSite.size + 2 * kAboutQrQuiet;
    snprintf(vb, sizeof vb, "viewBox='0 0 %d %d'", full, full);
    TEST_ASSERT_NOT_NULL(strstr(buf, vb));
    TEST_ASSERT_NOT_NULL(strstr(buf, "fill='#fff'"));
    // Top-left module sits inside the quiet zone, not on the edge.
    TEST_ASSERT_NOT_NULL(strstr(buf, "d='M4 4h1v1h-1z"));
    TEST_ASSERT_EQUAL_STRING("'/></svg>", buf + n - 9);
}

static void test_svg_small_cap_returns_0() {
    char buf[64];
    memset(buf, 'x', sizeof buf);
    TEST_ASSERT_EQUAL(0, aboutQrSvg(kAboutQrGithub, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING("", buf);
    TEST_ASSERT_EQUAL(0, aboutQrSvg(kAboutQrGithub, buf, 0));
}

static void test_side_by_side() {
    TEST_ASSERT_TRUE(aboutQrSideBySide(320, 99));
    TEST_ASSERT_FALSE(aboutQrSideBySide(170, 99));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_finders);
    RUN_TEST(test_urls_match_header);
    RUN_TEST(test_svg_quiet_zone);
    RUN_TEST(test_svg_small_cap_returns_0);
    RUN_TEST(test_side_by_side);
    return UNITY_END();
}
