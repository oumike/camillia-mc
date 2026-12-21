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
