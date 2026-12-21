// SPDX-License-Identifier: GPL-3.0-or-later
// Hashtag normalization adapted from wadamesh src/ui-touch/UITask.cpp
// deriveHashtagChannelKey (GPL-3.0, ALLFATHER-BV/wadamesh).
#include "mc/mc_channel_util.h"

#include "mc/mc_sha256.h"
#include <stdio.h>
#include <string.h>

bool mcIsConfiguredSlot(const uint8_t secret[32], const char* name) {
  if (name && name[0]) return true;
  for (int i = 0; i < 32; i++) {
    if (secret[i]) return true;
  }
  return false;
}

bool mcHashtagSecret(const char* tag, uint8_t out[16], char* hashed, size_t hashed_cap) {
  if (!tag || !out) return false;
  char norm[40];
  int n = 0;
  const char* p = tag;
  while (*p == '#') p++;
  while (*p && n < (int)sizeof norm - 1) {
    char c = *p++;
    if (c == ' ' || c == '\t' || c == '\n') continue;
    if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    norm[n++] = c;
  }
  norm[n] = '\0';
  if (n == 0) strcpy(norm, "public");

  char full[42];
  int len = snprintf(full, sizeof full, "#%s", norm);
  if (len < 0 || (size_t)len >= sizeof full) return false;
  if (hashed && hashed_cap > (size_t)len) memcpy(hashed, full, (size_t)len + 1);

  uint8_t digest[32];
  mcSha256(full, (size_t)len, digest);
  memcpy(out, digest, 16);
  return true;
}

// Adapted from wadamesh src/ui-touch/ChannelSenderSplit.h (GPL-3.0). Our sender
// field holds a whole 31-byte name, so no truncation is needed.
const char* mcSplitSender(const char* text, char* sender_out, size_t sender_cap) {
  if (sender_out && sender_cap) sender_out[0] = '\0';
  if (!text) return "";
  if (!sender_out || sender_cap < 2) return text;
  const char* colon = strstr(text, ": ");
  if (!colon || colon == text) return text;
  size_t len = (size_t)(colon - text);
  if (len > 31 || len >= sender_cap) return text;
  memcpy(sender_out, text, len);
  sender_out[len] = '\0';
  return colon + 2;
}

static int b64Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

int mcBase64Decode(const char* in, uint8_t* out, size_t out_cap) {
  uint32_t acc = 0;
  int bits = 0;
  size_t n = 0;
  for (const char* p = in; *p && *p != '='; p++) {
    int v = b64Value(*p);
    if (v < 0) return -1;
    acc = (acc << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (n >= out_cap) return -1;
      out[n++] = (uint8_t)(acc >> bits);
    }
  }
  return (int)n;
}
