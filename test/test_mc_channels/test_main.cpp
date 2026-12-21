// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <string.h>
#include "mc/mc_channel_util.h"

void setUp() {}
void tearDown() {}

static void test_zero_slot_is_not_a_channel() {
  uint8_t secret[32] = {0};
  TEST_ASSERT_FALSE(mcIsConfiguredSlot(secret, ""));
  TEST_ASSERT_FALSE(mcIsConfiguredSlot(secret, nullptr));
}

static void test_named_slot_is_channel() {
  uint8_t secret[32] = {0};
  secret[5] = 0x42;
  TEST_ASSERT_TRUE(mcIsConfiguredSlot(secret, "Public"));
}

// Expected bytes: SHA-256("#test")[0..16], the derivation in wadamesh
// src/ui-touch/UITask.cpp:27782 (deriveHashtagChannelKey), which hashes the
// normalized "#tag" with meshcomod's mesh::Utils::sha256 truncated to 16 bytes.
static void test_hashtag_secret_matches_meshcore() {
  static const uint8_t expected[16] = {0x9c, 0xd8, 0xfc, 0xf2, 0x2a, 0x47, 0x33, 0x3b,
                                       0x59, 0x1d, 0x96, 0xa2, 0xb8, 0x48, 0xb7, 0x3f};
  uint8_t out[16];
  char hashed[40];
  TEST_ASSERT_TRUE(mcHashtagSecret("#test", out, hashed, sizeof hashed));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, 16);
  TEST_ASSERT_EQUAL_STRING("#test", hashed);
  TEST_ASSERT_TRUE(mcHashtagSecret("##Te st", out));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, 16);
}

static void test_split_sender() {
  char sender[32];
  const char* body = mcSplitSender("alice: hi there", sender, sizeof sender);
  TEST_ASSERT_EQUAL_STRING("alice", sender);
  TEST_ASSERT_EQUAL_STRING("hi there", body);

  body = mcSplitSender("no prefix here", sender, sizeof sender);
  TEST_ASSERT_EQUAL_STRING("", sender);
  TEST_ASSERT_EQUAL_STRING("no prefix here", body);

  // Wider than any MeshCore name (31 bytes): the ": " belongs to the body.
  const char* longer = "the repeater at Ouderkerk aan de Amstel: it works";
  body = mcSplitSender(longer, sender, sizeof sender);
  TEST_ASSERT_EQUAL_STRING("", sender);
  TEST_ASSERT_EQUAL_PTR(longer, body);

  body = mcSplitSender(": leading", sender, sizeof sender);
  TEST_ASSERT_EQUAL_STRING("", sender);
  TEST_ASSERT_EQUAL_STRING(": leading", body);
}

static void test_base64_decode() {
  // MeshCore's Public channel key (wadamesh src/MyMesh.cpp:197).
  static const uint8_t pub[16] = {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a,
                                  0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};
  uint8_t out[32];
  TEST_ASSERT_EQUAL(16, mcBase64Decode("izOH6cXN6mrJ5e26oRXNcg==", out, sizeof out));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(pub, out, 16);
  TEST_ASSERT_EQUAL(-1, mcBase64Decode("izOH6cXN6mrJ5e26oRXNcg==", out, 8));
  TEST_ASSERT_EQUAL(-1, mcBase64Decode("not*base64", out, sizeof out));
  TEST_ASSERT_EQUAL(2, mcBase64Decode("aGk=", out, sizeof out));
  TEST_ASSERT_EQUAL_MEMORY("hi", out, 2);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_zero_slot_is_not_a_channel);
  RUN_TEST(test_named_slot_is_channel);
  RUN_TEST(test_hashtag_secret_matches_meshcore);
  RUN_TEST(test_split_sender);
  RUN_TEST(test_base64_decode);
  return UNITY_END();
}
