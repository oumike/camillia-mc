// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_companion_proto.h"

void setUp() {}
void tearDown() {}

static void test_contact_roundtrip() {
  MccContact c{};
  for (int i = 0; i < 32; i++) c.pub_key[i] = (uint8_t)(i + 1);
  c.type = 2;
  c.flags = 1;
  c.out_path_len = 3;
  c.out_path[0] = 0xAA;
  c.out_path[2] = 0xCC;
  strcpy(c.name, "Repeater Ost");
  c.last_advert = 1700000000;
  c.lat = -33123456;
  c.lon = 151987654;
  c.lastmod = 1700000123;
  uint8_t buf[MCC_MAX_FRAME];
  const size_t n = mccEncodeContact(MCC_CMD_ADD_UPDATE_CONTACT, c, buf);
  TEST_ASSERT_EQUAL(148, n);
  TEST_ASSERT_EQUAL(MCC_CMD_ADD_UPDATE_CONTACT, buf[0]);

  MccContact d{};
  TEST_ASSERT_TRUE(mccDecodeContact(buf, n, 5, d));
  TEST_ASSERT_EQUAL_MEMORY(c.pub_key, d.pub_key, 32);
  TEST_ASSERT_EQUAL(2, d.type);
  TEST_ASSERT_EQUAL(3, d.out_path_len);
  TEST_ASSERT_EQUAL_HEX8(0xCC, d.out_path[2]);
  TEST_ASSERT_EQUAL_STRING("Repeater Ost", d.name);
  TEST_ASSERT_EQUAL_INT32(-33123456, d.lat);
  TEST_ASSERT_EQUAL_INT32(151987654, d.lon);
  TEST_ASSERT_EQUAL_UINT32(1700000123, d.lastmod);
}

static void test_contact_decode_optional_tail() {
  MccContact c{};
  strcpy(c.name, "x");
  c.lat = 7;
  uint8_t buf[MCC_MAX_FRAME];
  mccEncodeContact(MCC_CMD_ADD_UPDATE_CONTACT, c, buf);
  MccContact d{};
  // No lat/lon/lastmod: lastmod falls back to now.
  TEST_ASSERT_TRUE(mccDecodeContact(buf, 136, 42, d));
  TEST_ASSERT_EQUAL_INT32(0, d.lat);
  TEST_ASSERT_EQUAL_UINT32(42, d.lastmod);
  // lat/lon but no lastmod.
  TEST_ASSERT_TRUE(mccDecodeContact(buf, 144, 43, d));
  TEST_ASSERT_EQUAL_INT32(7, d.lat);
  TEST_ASSERT_EQUAL_UINT32(43, d.lastmod);
  TEST_ASSERT_FALSE(mccDecodeContact(buf, 135, 0, d));
}

static void test_contact_name_always_terminated() {
  MccContact c{};
  memset(c.name, 'A', sizeof c.name);  // no NUL
  uint8_t buf[MCC_MAX_FRAME];
  mccEncodeContact(MCC_RESP_CONTACT, c, buf);
  TEST_ASSERT_EQUAL(0, buf[1 + 32 + 3 + 64 + 31]);
}

static void test_contact_msg_v3_and_legacy() {
  const uint8_t prefix[6] = {1, 2, 3, 4, 5, 6};
  uint8_t buf[MCC_MAX_FRAME];
  size_t n = mccEncodeContactMsg(true, -12, prefix, 0xFF, 0, 0x01020304, nullptr, 0, "hi", buf);
  TEST_ASSERT_EQUAL(18, n);
  TEST_ASSERT_EQUAL(MCC_RESP_CONTACT_MSG_RECV_V3, buf[0]);
  TEST_ASSERT_EQUAL_INT8(-12, (int8_t)buf[1]);
  TEST_ASSERT_EQUAL_MEMORY(prefix, buf + 4, 6);
  TEST_ASSERT_EQUAL(0xFF, buf[10]);
  TEST_ASSERT_EQUAL(0x04, buf[12]);
  TEST_ASSERT_EQUAL_MEMORY("hi", buf + 16, 2);

  const uint8_t extra[4] = {9, 9, 9, 9};
  n = mccEncodeContactMsg(false, 0, prefix, 2, 2, 5, extra, 4, "yo", buf);
  TEST_ASSERT_EQUAL(1 + 6 + 2 + 4 + 4 + 2, n);
  TEST_ASSERT_EQUAL(MCC_RESP_CONTACT_MSG_RECV, buf[0]);
  TEST_ASSERT_EQUAL(9, buf[13]);
}

static void test_message_text_capped_to_frame() {
  char text[400];
  memset(text, 'z', sizeof text - 1);
  text[sizeof text - 1] = '\0';
  uint8_t buf[MCC_MAX_FRAME];
  TEST_ASSERT_EQUAL(MCC_MAX_FRAME, mccEncodeChannelMsg(true, 0, 1, 0, 0, 1, text, buf));
}

static void test_channel_msg_layout() {
  uint8_t buf[MCC_MAX_FRAME];
  size_t n = mccEncodeChannelMsg(true, 8, 3, 1, 0, 77, "a: b", buf);
  TEST_ASSERT_EQUAL(4 + 3 + 4 + 4, n);
  TEST_ASSERT_EQUAL(MCC_RESP_CHANNEL_MSG_RECV_V3, buf[0]);
  TEST_ASSERT_EQUAL(3, buf[4]);
  TEST_ASSERT_EQUAL(77, buf[7]);
  n = mccEncodeChannelMsg(false, 8, 3, 1, 0, 77, "a: b", buf);
  TEST_ASSERT_EQUAL(MCC_RESP_CHANNEL_MSG_RECV, buf[0]);
  TEST_ASSERT_EQUAL(3, buf[1]);
  TEST_ASSERT_EQUAL(1 + 3 + 4 + 4, n);
}

static void test_parse_send_commands() {
  uint8_t f[32] = {MCC_CMD_SEND_TXT_MSG, 0, 1, 0x10, 0, 0, 0, 1, 2, 3, 4, 5, 6, 'o', 'k'};
  MccTxtCmd t;
  TEST_ASSERT_TRUE(mccParseTxtCmd(f, 15, t));
  TEST_ASSERT_EQUAL(1, t.attempt);
  TEST_ASSERT_EQUAL_UINT32(0x10, t.ts);
  TEST_ASSERT_EQUAL(6, t.prefix6[5]);
  TEST_ASSERT_EQUAL(2, t.text_len);
  TEST_ASSERT_FALSE(mccParseTxtCmd(f, 13, t));

  uint8_t c[16] = {MCC_CMD_SEND_CHANNEL_TXT_MSG, 0, 4, 1, 0, 0, 0, 'h', 'e', 'y'};
  MccChanCmd ch;
  TEST_ASSERT_TRUE(mccParseChanCmd(c, 10, ch));
  TEST_ASSERT_EQUAL(4, ch.idx);
  TEST_ASSERT_EQUAL(3, ch.text_len);
  TEST_ASSERT_FALSE(mccParseChanCmd(c, 6, ch));
}

static void test_pin_rules() {
  TEST_ASSERT_TRUE(mccPinValid(0));
  TEST_ASSERT_TRUE(mccPinValid(123456));
  TEST_ASSERT_FALSE(mccPinValid(99999));
  TEST_ASSERT_FALSE(mccPinValid(1000000));
  TEST_ASSERT_TRUE(mccPinValid(mccPinFromRandom(0)));
  TEST_ASSERT_TRUE(mccPinValid(mccPinFromRandom(0xFFFFFFFF)));
}

static void test_offline_queue_evicts_channel_first() {
  MccOfflineQueue* q = new MccOfflineQueue();
  uint8_t dm[2] = {MCC_RESP_CONTACT_MSG_RECV_V3, 0};
  uint8_t ch[2] = {MCC_RESP_CHANNEL_MSG_RECV_V3, 0};
  dm[1] = 100;
  q->push(dm, 2);
  ch[1] = 200;
  q->push(ch, 2);
  for (int i = 2; i < MccOfflineQueue::kSize; i++) {
    dm[1] = (uint8_t)i;
    q->push(dm, 2);
  }
  TEST_ASSERT_EQUAL(MccOfflineQueue::kSize, q->count());
  dm[1] = 250;
  q->push(dm, 2);  // drops the channel message, keeps the oldest DM
  TEST_ASSERT_EQUAL(MccOfflineQueue::kSize, q->count());
  uint8_t out[MCC_MAX_FRAME];
  TEST_ASSERT_EQUAL(2, q->pop(out));
  TEST_ASSERT_EQUAL(100, out[1]);
  TEST_ASSERT_EQUAL(2, q->pop(out));
  TEST_ASSERT_EQUAL(2, out[1]);

  // All DMs: the oldest goes.
  q->clear();
  for (int i = 0; i <= MccOfflineQueue::kSize; i++) {
    dm[1] = (uint8_t)i;
    q->push(dm, 2);
  }
  q->pop(out);
  TEST_ASSERT_EQUAL(1, out[1]);
  delete q;
}

static void test_send_table_retry_and_ack() {
  MccSendTable t;
  const uint8_t p[6] = {1, 2, 3, 4, 5, 6};
  const uint32_t h = mccTextHash("hello", 5);
  t.add(p, 1000, h, 7, 0xABCD, 5000, true, 100);
  const MccSendTable::Entry* e = t.findRetry(p, 1000, h, 2000);
  TEST_ASSERT_NOT_NULL(e);
  TEST_ASSERT_EQUAL_HEX32(0xABCD, e->phone_ack);
  TEST_ASSERT_NULL(t.findRetry(p, 1001, h, 2000));
  TEST_ASSERT_NULL(t.findRetry(p, 1000, mccTextHash("hellp", 5), 2000));
  TEST_ASSERT_NULL(t.findRetry(p, 1000, h, 100 + MccSendTable::kRetryWindowMs));

  uint32_t ack = 0, sent = 0;
  TEST_ASSERT_FALSE(t.onAcked(8, ack, sent));
  TEST_ASSERT_TRUE(t.onAcked(7, ack, sent));
  TEST_ASSERT_EQUAL_HEX32(0xABCD, ack);
  TEST_ASSERT_EQUAL_UINT32(100, sent);
  TEST_ASSERT_FALSE(t.onAcked(7, ack, sent));  // only once
  TEST_ASSERT_TRUE(t.findRetry(p, 1000, h, 2000)->acked);
}

static void test_device_info_v10_tail() {
  MccDeviceInfo d = {};
  d.ver_code = 10;
  d.max_contacts = 100;
  d.max_channels = 8;
  d.build_date = "1 Jan 2027";
  d.manufacturer = "LilyGo";
  d.version = "v1";
  d.client_repeat = 1;
  d.path_hash_mode = 2;
  uint8_t out[MCC_MAX_FRAME];
  const size_t n = mccEncodeDeviceInfo(d, out);
  TEST_ASSERT_EQUAL(1 + 1 + 1 + 1 + 4 + 12 + 40 + 20 + 2, n);
  TEST_ASSERT_EQUAL_UINT8(10, out[1]);
  TEST_ASSERT_EQUAL_UINT8(1, out[n - 2]);
  TEST_ASSERT_EQUAL_UINT8(2, out[n - 1]);
}

void test_gps_var() {
  auto v = [](const char* t, size_t n) { return mccGpsVar((const uint8_t*)t, n); };
  TEST_ASSERT_EQUAL(1, v("gps:1", 5));
  TEST_ASSERT_EQUAL(0, v("gps:0", 5));
  TEST_ASSERT_EQUAL(1, v("gps:1\0", 6));
  TEST_ASSERT_EQUAL(-1, v("gps:2", 5));
  TEST_ASSERT_EQUAL(-1, v("gps:", 4));
  TEST_ASSERT_EQUAL(-1, v("gps:10", 6));
  TEST_ASSERT_EQUAL(-1, v("gps_interval:1", 14));
  TEST_ASSERT_EQUAL(-1, v("", 0));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_contact_roundtrip);
  RUN_TEST(test_contact_decode_optional_tail);
  RUN_TEST(test_contact_name_always_terminated);
  RUN_TEST(test_contact_msg_v3_and_legacy);
  RUN_TEST(test_message_text_capped_to_frame);
  RUN_TEST(test_channel_msg_layout);
  RUN_TEST(test_parse_send_commands);
  RUN_TEST(test_pin_rules);
  RUN_TEST(test_offline_queue_evicts_channel_first);
  RUN_TEST(test_send_table_retry_and_ack);
  RUN_TEST(test_device_info_v10_tail);
  RUN_TEST(test_gps_var);
  return UNITY_END();
}
