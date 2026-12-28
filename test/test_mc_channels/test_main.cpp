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

static void test_base64_encode() {
  static const uint8_t pub[16] = {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a,
                                  0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};
  char out[48];
  TEST_ASSERT_EQUAL(24, mcBase64Encode(pub, 16, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("izOH6cXN6mrJ5e26oRXNcg==", out);
  TEST_ASSERT_EQUAL(4, mcBase64Encode((const uint8_t*)"hi", 2, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("aGk=", out);
  TEST_ASSERT_EQUAL(4, mcBase64Encode((const uint8_t*)"abc", 3, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("YWJj", out);
  // No room for the terminator: nothing written.
  TEST_ASSERT_EQUAL(-1, mcBase64Encode(pub, 16, out, 24));

  uint8_t key32[32];
  for (int i = 0; i < 32; i++) key32[i] = (uint8_t)(i * 7 + 1);
  uint8_t back[32];
  TEST_ASSERT_EQUAL(44, mcBase64Encode(key32, 32, out, sizeof out));
  TEST_ASSERT_EQUAL(32, mcBase64Decode(out, back, sizeof back));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(key32, back, 32);
}

static void test_channel_key_len() {
  uint8_t secret[32] = {0};
  secret[0] = 1;
  TEST_ASSERT_EQUAL(16, mcChannelKeyLen(secret));
  secret[31] = 1;
  TEST_ASSERT_EQUAL(32, mcChannelKeyLen(secret));
}

static void test_channel_kind() {
  uint8_t secret[32] = {0};
  TEST_ASSERT_EQUAL(16, mcBase64Decode(MC_PUBLIC_PSK, secret, sizeof secret));
  TEST_ASSERT_EQUAL(McChanKind::Public, mcChannelKind(secret, "Public"));
  // The public key under another name is still the public channel.
  TEST_ASSERT_EQUAL(McChanKind::Public, mcChannelKind(secret, "Everyone"));

  uint8_t tag[32] = {0};
  TEST_ASSERT_TRUE(mcHashtagSecret("#test", tag));
  TEST_ASSERT_EQUAL(McChanKind::Hashtag, mcChannelKind(tag, "#test"));
  // A '#' name whose key is not the derived one is a private channel.
  TEST_ASSERT_EQUAL(McChanKind::Private, mcChannelKind(tag, "#other"));
  // The derived key under a plain name is private too: nobody can join it by name.
  TEST_ASSERT_EQUAL(McChanKind::Private, mcChannelKind(tag, "test"));

  uint8_t priv[32] = {0};
  for (int i = 0; i < 16; i++) priv[i] = (uint8_t)(0xA0 + i);
  TEST_ASSERT_EQUAL(McChanKind::Private, mcChannelKind(priv, "Friends"));
  // The public key's first half with more bytes after it is a 32-byte key.
  memcpy(priv, secret, 16);
  priv[20] = 9;
  TEST_ASSERT_EQUAL(McChanKind::Private, mcChannelKind(priv, "Public"));
}

static void test_channel_key_decode() {
  uint8_t k[32];
  TEST_ASSERT_EQUAL(16, mcChannelKeyDecode("000102030405060708090A0B0C0D0E0f", k));
  for (int i = 0; i < 32; i++) TEST_ASSERT_EQUAL_UINT8(i < 16 ? i : 0, k[i]);
  TEST_ASSERT_EQUAL(32, mcChannelKeyDecode("000102030405060708090a0b0c0d0e0f"
                                           "101112131415161718191a1b1c1d1e1f", k));
  for (int i = 0; i < 32; i++) TEST_ASSERT_EQUAL_UINT8(i, k[i]);
  TEST_ASSERT_EQUAL(16, mcChannelKeyDecode(MC_PUBLIC_PSK, k));
  TEST_ASSERT_EQUAL(-1, mcChannelKeyDecode("000102030405060708090a0b0c0d0e", k));    // 15 bytes
  TEST_ASSERT_EQUAL(-1, mcChannelKeyDecode("000102030405060708090a0b0c0d0e0g", k));  // not hex
  TEST_ASSERT_EQUAL(-1, mcChannelKeyDecode("", k));
  // The editor stores a hex key as base64.
  McChannelEdit e;
  TEST_ASSERT_NULL(mcChannelResolve(McChanKind::Private, "club", "000102030405060708090a0b0c0d0e0f",
                                    nullptr, nullptr, e));
  TEST_ASSERT_EQUAL_STRING("AAECAwQFBgcICQoLDA0ODw==", e.psk);
}

static void test_channel_matches() {
  uint8_t pub[32] = {};
  mcBase64Decode(MC_PUBLIC_PSK, pub, sizeof pub);
  TEST_ASSERT_TRUE(mcChannelMatches("Public", pub, "Public", MC_PUBLIC_PSK));
  TEST_ASSERT_FALSE(mcChannelMatches("Public", pub, "Other", MC_PUBLIC_PSK));
  TEST_ASSERT_FALSE(mcChannelMatches("", pub, "Public", MC_PUBLIC_PSK));
  uint8_t tag[32] = {};
  mcHashtagSecret("#test", tag);
  TEST_ASSERT_TRUE(mcChannelMatches("#test", tag, "#Test", ""));   // stored lowercased
  TEST_ASSERT_FALSE(mcChannelMatches("#test", tag, "#test2", ""));
  TEST_ASSERT_FALSE(mcChannelMatches("#test", tag, "#test", MC_PUBLIC_PSK));
}

static void test_channel_resolve_public_and_hashtag() {
  McChannelEdit e;
  TEST_ASSERT_NULL(mcChannelResolve(McChanKind::Public, "", "", nullptr, nullptr, e));
  TEST_ASSERT_EQUAL_STRING("Public", e.name);
  TEST_ASSERT_EQUAL_STRING(MC_PUBLIC_PSK, e.psk);
  TEST_ASSERT_NULL(mcChannelResolve(McChanKind::Hashtag, "local", "ignored", nullptr, nullptr, e));
  TEST_ASSERT_EQUAL_STRING("#local", e.name);
  TEST_ASSERT_EQUAL_STRING("", e.psk);
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Hashtag, "#", "", nullptr, nullptr, e));
  // 31 bytes fit; the added '#' counts.
  const char* n31 = "abcdefghijabcdefghijabcdefghija";
  TEST_ASSERT_NULL(mcChannelResolve(McChanKind::Public, n31, "", nullptr, nullptr, e));
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Hashtag, n31, "", nullptr, nullptr, e));
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Public, "a\nb", "", nullptr, nullptr, e));
}

static void test_channel_resolve_private() {
  McChannelEdit e;
  uint8_t key[32] = {};
  for (int i = 0; i < 32; i++) key[i] = (uint8_t)(i + 1);
  char b64[48];
  mcBase64Encode(key, 32, b64, sizeof b64);
  // A given key, 32 bytes.
  TEST_ASSERT_NULL(mcChannelResolve(McChanKind::Private, "club", b64, nullptr, nullptr, e));
  TEST_ASSERT_EQUAL_STRING(b64, e.psk);
  // No key: a private slot keeps its own, at its own length.
  TEST_ASSERT_NULL(mcChannelResolve(McChanKind::Private, "new", "", "club", key, e));
  TEST_ASSERT_EQUAL_STRING(b64, e.psk);
  TEST_ASSERT_EQUAL_STRING("new", e.name);
  // No key and nothing private to keep.
  uint8_t pub[32] = {};
  mcBase64Decode(MC_PUBLIC_PSK, pub, sizeof pub);
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Private, "club", "", nullptr, nullptr, e));
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Private, "club", "", "Public", pub, e));
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Private, "", b64, nullptr, nullptr, e));
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Private, "club", "c2hvcnQ=", nullptr, nullptr, e));
  TEST_ASSERT_NOT_NULL(mcChannelResolve(McChanKind::Private, "club", "not base64!", nullptr, nullptr, e));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_zero_slot_is_not_a_channel);
  RUN_TEST(test_named_slot_is_channel);
  RUN_TEST(test_hashtag_secret_matches_meshcore);
  RUN_TEST(test_split_sender);
  RUN_TEST(test_base64_decode);
  RUN_TEST(test_base64_encode);
  RUN_TEST(test_channel_key_len);
  RUN_TEST(test_channel_kind);
  RUN_TEST(test_channel_key_decode);
  RUN_TEST(test_channel_matches);
  RUN_TEST(test_channel_resolve_public_and_hashtag);
  RUN_TEST(test_channel_resolve_private);
  return UNITY_END();
}
