// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_admin_proto.h"

void setUp() {}
void tearDown() {}

static void put16(uint8_t* p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static void fillCommon(uint8_t* d) {
  memset(d, 0, 56);
  put16(d + 0, 4120);
  put16(d + 2, 3);
  put16(d + 4, (uint16_t)-112);
  put16(d + 6, (uint16_t)-87);
  put32(d + 8, 1234);
  put32(d + 12, 567);
  put32(d + 16, 3720);
  put32(d + 20, 3 * 86400 + 4 * 3600);
  put32(d + 24, 400);
  put32(d + 28, 167);
  put32(d + 32, 1000);
  put32(d + 36, 234);
  put16(d + 42, (uint16_t)-30);
  put16(d + 44, 5);
  put16(d + 46, 9);
}

static void test_status_repeater_room_and_short() {
  uint8_t d[56];
  fillCommon(d);
  put32(d + 48, 7200);
  put32(d + 52, 11);
  McServerStatus s;
  TEST_ASSERT_TRUE(mcParseServerStatus(d, 56, false, s));
  TEST_ASSERT_EQUAL_UINT16(4120, s.batt_mv);
  TEST_ASSERT_EQUAL_INT16(-112, s.noise_floor);
  TEST_ASSERT_EQUAL_INT16(-30, s.last_snr_q4);
  TEST_ASSERT_TRUE(s.has_rx);
  TEST_ASSERT_FALSE(s.has_posts);
  TEST_ASSERT_EQUAL_UINT32(11, s.recv_errors);

  // A room server's extras sit where a repeater's rx airtime would.
  put16(d + 48, 12);
  put16(d + 50, 30);
  TEST_ASSERT_TRUE(mcParseServerStatus(d, 52, true, s));
  TEST_ASSERT_TRUE(s.has_posts);
  TEST_ASSERT_FALSE(s.has_rx);
  TEST_ASSERT_EQUAL_UINT16(12, s.posted);
  TEST_ASSERT_EQUAL_UINT16(30, s.post_push);

  // An older repeater's 48-byte reply has no extras; anything shorter is no reply.
  TEST_ASSERT_TRUE(mcParseServerStatus(d, 48, false, s));
  TEST_ASSERT_FALSE(s.has_rx);
  TEST_ASSERT_FALSE(mcParseServerStatus(d, 47, false, s));
  TEST_ASSERT_EQUAL_UINT16(0, s.batt_mv);
}

static void test_status_text() {
  uint8_t d[56];
  fillCommon(d);
  put32(d + 48, 7200);
  put32(d + 52, 11);
  McServerStatus s;
  mcParseServerStatus(d, 56, false, s);
  char out[320];
  mcFormatServerStatus(s, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING(
      "Battery 4.12 V\n"
      "Uptime 3d 4h\n"
      "Noise floor -112 dBm\n"
      "Last RSSI -87 dBm, SNR -7.5 dB\n"
      "Received 1234 (flood 1000, direct 234)\n"
      "Sent 567 (flood 400, direct 167)\n"
      "Airtime tx 1h 2m, rx 2h 0m\n"
      "Queue 3, dups 5/9\n"
      "Rx errors 11",
      out);
}

static void test_neighbours_request_and_reply() {
  uint8_t req[11];
  TEST_ASSERT_EQUAL_UINT8(11, mcBuildNeighboursReq(req, 10, 0x0102, 6, 0xAABBCCDD));
  const uint8_t want[7] = {MC_REQ_GET_NEIGHBOURS, 0, 10, 0x02, 0x01, 0, 6};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, req, 7);

  // Total 5, two entries here, the second cut short by the packet end.
  uint8_t d[4 + 11 + 7];
  put16(d, 5);
  put16(d + 2, 2);
  const uint8_t k1[6] = {1, 2, 3, 4, 5, 6};
  memcpy(d + 4, k1, 6);
  put32(d + 10, 300);
  d[14] = (uint8_t)(int8_t)-26;
  memset(d + 15, 0x77, 7);
  McNeighbour nb[4];
  uint16_t total = 0;
  TEST_ASSERT_EQUAL_INT(1, mcParseNeighbours(d, sizeof d, 6, nb, 4, &total));
  TEST_ASSERT_EQUAL_UINT16(5, total);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(k1, nb[0].prefix, 6);
  TEST_ASSERT_EQUAL_UINT32(300, nb[0].heard_ago);
  TEST_ASSERT_EQUAL_INT8(-26, nb[0].snr_q4);

  TEST_ASSERT_EQUAL_INT(-1, mcParseNeighbours(d, 3, 6, nb, 4, &total));
  TEST_ASSERT_EQUAL_INT(-1, mcParseNeighbours(d, sizeof d, 9, nb, 4, &total));
  TEST_ASSERT_EQUAL_INT(0, mcParseNeighbours(d, sizeof d, 6, nb, 0, &total));
}

static void test_duration_and_snr() {
  char b[16];
  mcFormatDuration(42, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("42s", b);
  mcFormatDuration(420, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("7m", b);
  mcFormatDuration(5 * 3600 + 12 * 60, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("5h 12m", b);
  mcFormatSnrQ4(25, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("6.25", b);
  mcFormatSnrQ4(-3, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("-0.75", b);
  mcFormatSnrQ4(0, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("0", b);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_status_repeater_room_and_short);
  RUN_TEST(test_status_text);
  RUN_TEST(test_neighbours_request_and_reply);
  RUN_TEST(test_duration_and_snr);
  return UNITY_END();
}
