// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdlib.h>
#include <time.h>
#include <unity.h>

#include "tz_options.h"

void setUp() {}
void tearDown() {}

// Local minus UTC in minutes, in a zone at a moment.
static int offsetMin(const char* tz, time_t at) {
  setenv("TZ", tz, 1);
  tzset();
  struct tm l, g;
  localtime_r(&at, &l);
  gmtime_r(&at, &g);
  int days = l.tm_yday - g.tm_yday;
  if (l.tm_year != g.tm_year) days = l.tm_year > g.tm_year ? 1 : -1;
  return days * 1440 + (l.tm_hour - g.tm_hour) * 60 + (l.tm_min - g.tm_min);
}

static const time_t kJan = 1768478400;   // 15 Jan 2026 12:00 UTC
static const time_t kJul = 1784116800;   // 15 Jul 2026 12:00 UTC

void test_index() {
  TEST_ASSERT_EQUAL(0, tzOptionIndex(""));
  TEST_ASSERT_EQUAL(0, tzOptionIndex(nullptr));
  TEST_ASSERT_EQUAL(-1, tzOptionIndex("NST3:30NDT,M3.2.0,M11.1.0"));
  for (int i = 0; i < kTzOptionCount; i++) TEST_ASSERT_EQUAL(i, tzOptionIndex(kTzOptions[i].posix));
}

void test_fit_the_config() {
  for (const TzOption& o : kTzOptions) TEST_ASSERT_LESS_THAN(48, strlen(o.posix));   // McConfig::tzDef
}

// Each label's offsets are the ones its zone gives, in summer and winter.
void test_labels_match_zones() {
  for (const TzOption& o : kTzOptions) {
    int a = 0, b = 0;
    if (const char* p = strstr(o.label, "(UTC")) {
      char* end = nullptr;
      const long h = strtol(p + 4, &end, 10);
      a = b = (int)h * 60;
      if (*end == ':') a = b = (int)(h * 60 + strtol(end + 1, &end, 10));
      if (*end == '/') b = (int)strtol(end + 1, &end, 10) * 60;
    }
    const int jan = offsetMin(o.posix, kJan), jul = offsetMin(o.posix, kJul);
    TEST_ASSERT_EQUAL_MESSAGE(a, jan < jul ? jan : jul, o.label);
    TEST_ASSERT_EQUAL_MESSAGE(b, jan < jul ? jul : jan, o.label);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_index);
  RUN_TEST(test_fit_the_config);
  RUN_TEST(test_labels_match_zones);
  return UNITY_END();
}
