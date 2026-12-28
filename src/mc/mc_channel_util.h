// SPDX-License-Identifier: GPL-3.0-or-later
// Channel-slot helpers with no Arduino or meshcomod dependency (host-tested).
#pragma once

#include <stddef.h>
#include <stdint.h>

// True when a channel slot holds a channel: a non-zero secret or a name.
bool mcIsConfiguredSlot(const uint8_t secret[32], const char* name);

// A hashtag channel's 128-bit key: the first 16 bytes of SHA-256("#tag"), the
// tag lowercased with spaces and leading '#'s removed ("public" if empty).
// Writes the normalized "#tag" to hashed when it fits. False on bad input.
bool mcHashtagSecret(const char* tag, uint8_t out[16], char* hashed = nullptr, size_t hashed_cap = 0);

// A channel post arrives as "<sender>: <text>". Copies the sender (empty when
// there is no plausible prefix) and returns the start of the text. A prefix
// wider than a MeshCore name (31 bytes) is part of the text, not a sender.
const char* mcSplitSender(const char* text, char* sender_out, size_t sender_cap);

// Standard base64 (padding optional). Returns the decoded length, or -1 on a
// bad character or when out_cap is too small.
int mcBase64Decode(const char* in, uint8_t* out, size_t out_cap);

// A channel key as people pass it on: hex (the MeshCore apps) or base64, of 16
// or 32 bytes. Hex read as base64 is never one of those lengths, so neither can
// be taken for the other. out is zeroed past the key. Returns 16, 32 or -1.
int mcChannelKeyDecode(const char* in, uint8_t out[32]);

// Standard base64 with padding. Returns the encoded length, or -1 when out_cap
// cannot hold it and its terminator.
int mcBase64Encode(const uint8_t* in, size_t len, char* out, size_t out_cap);

// MeshCore's default Public channel key (base64 of 16 bytes).
#define MC_PUBLIC_PSK "izOH6cXN6mrJ5e26oRXNcg=="

// A slot's key length: 32 when anything is set past the first 16 bytes.
int mcChannelKeyLen(const uint8_t secret[32]);

// What a channel is, for the settings screen: the default Public key, a
// hashtag channel whose key is derived from its "#name", or a private key.
enum class McChanKind : uint8_t { Public, Hashtag, Private };
McChanKind mcChannelKind(const uint8_t secret[32], const char* name);

// True when a slot holding cur_name and cur_secret already is the channel that
// McMesh::setChannel(name, psk_base64) would store. setChannel() forgets the
// slot's messages, so an unchanged save must not reach it.
bool mcChannelMatches(const char* cur_name, const uint8_t cur_secret[32], const char* name,
                      const char* psk_base64);

// A channel edit, checked and turned into setChannel()'s arguments. cur_secret
// is the slot's present key, or null for an empty slot; key_text is hex or base64: a Private edit with no
// key keeps it, if it is a private one. Returns null, or why it was refused.
struct McChannelEdit {
  char name[32];
  char psk[48];   // base64; empty for a hashtag channel
};
const char* mcChannelResolve(McChanKind kind, const char* name, const char* key_text,
                             const char* cur_name, const uint8_t* cur_secret, McChannelEdit& out);
