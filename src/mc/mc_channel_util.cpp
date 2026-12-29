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

static int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

int mcChannelKeyDecode(const char* in, uint8_t out[32]) {
  memset(out, 0, 32);
  if (!in) return -1;
  const size_t len = strlen(in);
  if (len == 32 || len == 64) {
    size_t i = 0;
    while (i < len && hexValue(in[i]) >= 0) i++;
    if (i == len) {
      for (i = 0; i < len; i += 2) out[i / 2] = (uint8_t)(hexValue(in[i]) << 4 | hexValue(in[i + 1]));
      return (int)(len / 2);
    }
  }
  const int n = mcBase64Decode(in, out, 32);
  if (n == 16 || n == 32) return n;
  memset(out, 0, 32);
  return -1;
}

int mcBase64Encode(const uint8_t* in, size_t len, char* out, size_t out_cap) {
  static const char kAlpha[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t need = ((len + 2) / 3) * 4;
  if (!out || out_cap <= need || (!in && len)) return -1;
  size_t o = 0;
  for (size_t i = 0; i < len; i += 3) {
    uint32_t v = (uint32_t)in[i] << 16;
    if (i + 1 < len) v |= (uint32_t)in[i + 1] << 8;
    if (i + 2 < len) v |= in[i + 2];
    out[o++] = kAlpha[(v >> 18) & 0x3F];
    out[o++] = kAlpha[(v >> 12) & 0x3F];
    out[o++] = (i + 1 < len) ? kAlpha[(v >> 6) & 0x3F] : '=';
    out[o++] = (i + 2 < len) ? kAlpha[v & 0x3F] : '=';
  }
  out[o] = '\0';
  return (int)o;
}

int mcChannelKeyLen(const uint8_t secret[32]) {
  for (int i = 16; i < 32; i++) {
    if (secret[i]) return 32;
  }
  return 16;
}

McChanKind mcChannelKind(const uint8_t secret[32], const char* name) {
  if (mcChannelKeyLen(secret) == 16) {
    uint8_t pub[16];
    if (mcBase64Decode(MC_PUBLIC_PSK, pub, sizeof pub) == 16 && memcmp(pub, secret, 16) == 0) {
      return McChanKind::Public;
    }
    uint8_t tag[16];
    if (name && name[0] == '#' && mcHashtagSecret(name, tag) && memcmp(tag, secret, 16) == 0) {
      return McChanKind::Hashtag;
    }
  }
  return McChanKind::Private;
}

bool mcChannelMatches(const char* cur_name, const uint8_t cur_secret[32], const char* name,
                      const char* psk_base64) {
  if (!cur_name || !cur_name[0] || !name) return false;
  uint8_t secret[32] = {};
  char expect[32];
  snprintf(expect, sizeof expect, "%s", name);
  if (psk_base64 && psk_base64[0]) {
    const int n = mcBase64Decode(psk_base64, secret, sizeof secret);
    if (n != 16 && n != 32) return false;
  } else if (!mcHashtagSecret(name, secret, expect, sizeof expect)) {
    return false;
  }
  return strcmp(cur_name, expect) == 0 && memcmp(cur_secret, secret, sizeof secret) == 0;
}

const char* mcChannelResolve(McChanKind kind, const char* name, const char* key_text,
                             const char* cur_name, const uint8_t* cur_secret, McChannelEdit& out) {
  memset(&out, 0, sizeof out);
  if (!name) name = "";
  for (const char* p = name; *p; p++) {
    if ((unsigned char)*p < 0x20 || *p == 0x7F) return "The name has characters it cannot use.";
  }
  const bool addHash = kind == McChanKind::Hashtag && name[0] != '#';
  if (strlen(name) + (addHash ? 1 : 0) >= sizeof out.name) return "The name is too long.";
  snprintf(out.name, sizeof out.name, "%s%s", addHash ? "#" : "", name);

  if (kind == McChanKind::Public) {
    if (!out.name[0]) strcpy(out.name, "Public");
    strcpy(out.psk, MC_PUBLIC_PSK);
    return nullptr;
  }
  if (kind == McChanKind::Hashtag) {
    return out.name[1] ? nullptr : "A hashtag channel needs a name.";
  }
  if (!out.name[0]) return "A private channel needs a name.";
  uint8_t key[32] = {};
  int len;
  if (key_text && key_text[0]) {
    len = mcChannelKeyDecode(key_text, key);
    if (len < 0) return "The key must be 16 or 32 bytes, as hex or base64.";
  } else {
    if (!cur_secret || mcChannelKind(cur_secret, cur_name) != McChanKind::Private) {
      return "A private channel needs a key.";
    }
    len = mcChannelKeyLen(cur_secret);
    memcpy(key, cur_secret, (size_t)len);
  }
  mcBase64Encode(key, (size_t)len, out.psk, sizeof out.psk);
  return nullptr;
}
