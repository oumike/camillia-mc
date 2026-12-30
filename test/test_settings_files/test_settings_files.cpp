// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdlib.h>
#include <time.h>
#include <unity.h>

#include "settings_files.h"

void setUp() {
  setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
  tzset();
}
void tearDown() {}

struct Item {
  char label[48];
  time_t when;
};

static Item item(const char* name, time_t modified) {
  Item i;
  snprintf(i.label, sizeof i.label, "%s", name);
  i.when = settingsFileTime(name, modified);
  return i;
}

static const time_t kStamp = 1798571710;   // 29 Dec 2026 14:15:10 EST

void test_name_time() {
  TEST_ASSERT_EQUAL(kStamp, settingsNameTime("mc-config-20261229-141510.yaml"));
  TEST_ASSERT_EQUAL(kStamp, settingsNameTime("meshcore-backup-20261229-141510.json"));
  TEST_ASSERT_EQUAL(0, settingsNameTime("mc-config.yaml"));
  TEST_ASSERT_EQUAL(0, settingsNameTime("mc-config-12.yaml"));
  TEST_ASSERT_EQUAL(0, settingsNameTime("mc-config-20261329-141510.yaml"));
  TEST_ASSERT_EQUAL(0, settingsNameTime("mc-config-20261229-1415.yaml"));
  TEST_ASSERT_EQUAL(0, settingsNameTime("20261229"));
  TEST_ASSERT_EQUAL(0, settingsNameTime(""));
  TEST_ASSERT_EQUAL(0, settingsNameTime(nullptr));
}

void test_file_time() {
  TEST_ASSERT_EQUAL(kStamp, settingsFileTime("a-20261229-141510.yaml", kStamp + 999));
  TEST_ASSERT_EQUAL(kStamp + 5, settingsFileTime("mc-config.yaml", kStamp + 5));
  TEST_ASSERT_EQUAL(0, settingsFileTime("mc-config.yaml", 315532800));   // FAT's 1980
}

void test_newest_first() {
  Item list[8];
  int n = 0;
  n = settingsFileInsert(list, n, 8, item("undated-b.yaml", 0));
  n = settingsFileInsert(list, n, 8, item("mc-config-20261227-080000.yaml", 0));
  n = settingsFileInsert(list, n, 8, item("undated-a.yaml", 0));
  n = settingsFileInsert(list, n, 8, item("mc-config.yaml", kStamp - 3600));
  n = settingsFileInsert(list, n, 8, item("meshcore-backup-20261229-141510.json", 0));
  TEST_ASSERT_EQUAL(5, n);
  TEST_ASSERT_EQUAL_STRING("meshcore-backup-20261229-141510.json", list[0].label);
  TEST_ASSERT_EQUAL_STRING("mc-config.yaml", list[1].label);
  TEST_ASSERT_EQUAL_STRING("mc-config-20261227-080000.yaml", list[2].label);
  TEST_ASSERT_EQUAL_STRING("undated-a.yaml", list[3].label);
  TEST_ASSERT_EQUAL_STRING("undated-b.yaml", list[4].label);
}

void test_full_list_keeps_newest() {
  Item list[3];
  int n = 0;
  for (int i = 1; i <= 6; i++) {
    char name[16];
    snprintf(name, sizeof name, "f%d", i);
    n = settingsFileInsert(list, n, 3, item(name, kStamp + i));
  }
  n = settingsFileInsert(list, n, 3, item("old", kStamp));
  TEST_ASSERT_EQUAL(3, n);
  TEST_ASSERT_EQUAL_STRING("f6", list[0].label);
  TEST_ASSERT_EQUAL_STRING("f5", list[1].label);
  TEST_ASSERT_EQUAL_STRING("f4", list[2].label);
}

void test_date_text() {
  char t[32];
  settingsFileDateText(t, sizeof t, kStamp, false);
  TEST_ASSERT_EQUAL_STRING("2026-12-29 14:15", t);
  settingsFileDateText(t, sizeof t, kStamp, true);
  TEST_ASSERT_EQUAL_STRING("2026-12-29 2:15 PM", t);
  settingsFileDateText(t, sizeof t, kStamp - 14 * 3600, true);
  TEST_ASSERT_EQUAL_STRING("2026-12-29 12:15 AM", t);
  settingsFileDateText(t, sizeof t, 0, false);
  TEST_ASSERT_EQUAL_STRING("", t);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_name_time);
  RUN_TEST(test_file_time);
  RUN_TEST(test_newest_first);
  RUN_TEST(test_full_list_keeps_newest);
  RUN_TEST(test_date_text);
  return UNITY_END();
}
