// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
#include "global/gc_proto.h"

#include <stdio.h>
#include <string.h>

#include "mc/mc_sha256.h"
#include "mc/mc_store.h"

namespace {

constexpr const char* kRoot = "msh/US/Camillia";

// camillia-mt's Global key, published in its source: it keeps other traffic
// out of the channel, not readers.
constexpr uint8_t kKey[32] = {
    0x14, 0xc0, 0xe9, 0xde, 0xd5, 0xaf, 0x9e, 0x13, 0xb6, 0xbc, 0xda, 0xd1, 0x48, 0x8c, 0x8d, 0xe2,
    0xa1, 0x76, 0x22, 0x3b, 0xa1, 0x25, 0x76, 0x30, 0xa2, 0x2e, 0xee, 0x7e, 0x1c, 0x30, 0xfc, 0x15,
};

constexpr uint32_t kBroadcast = 0xFFFFFFFFu;
constexpr uint32_t kPortText = 1;
constexpr uint32_t kPortNodeInfo = 4;
constexpr uint32_t kHwPrivate = 255;  // HardwareModel PRIVATE_HW
constexpr size_t kDataMax = 240;      // an encrypted Data, as camillia-mt holds it

// MeshPacket fields.
enum : uint32_t {
  MP_FROM = 1, MP_TO = 2, MP_CHANNEL = 3, MP_ENCRYPTED = 5, MP_ID = 6, MP_RX_SNR = 8,
  MP_HOP_LIMIT = 9, MP_HOP_START = 15, MP_RELAY_NODE = 19,
};

uint8_t channelHash() {
  uint8_t h = 0;
  for (const char* p = kGcChannel; *p; p++) h ^= (uint8_t)*p;
  for (uint8_t b : kKey) h ^= b;
  return h;
}

// ── AES-256 (FIPS 197), encryption only ──────────────────────────────────────
constexpr uint8_t kSbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};
constexpr int kRounds = 14;

void expandKey(const uint8_t key[32], uint8_t rk[16 * (kRounds + 1)]) {
  memcpy(rk, key, 32);
  uint8_t rcon = 1;
  for (int i = 32; i < 16 * (kRounds + 1); i += 4) {
    uint8_t t[4];
    memcpy(t, rk + i - 4, 4);
    if (i % 32 == 0) {
      const uint8_t first = t[0];
      t[0] = (uint8_t)(kSbox[t[1]] ^ rcon);
      t[1] = kSbox[t[2]];
      t[2] = kSbox[t[3]];
      t[3] = kSbox[first];
      rcon = (uint8_t)(rcon << 1);
    } else if (i % 32 == 16) {
      for (uint8_t& b : t) b = kSbox[b];
    }
    for (int j = 0; j < 4; j++) rk[i + j] = (uint8_t)(rk[i + j - 32] ^ t[j]);
  }
}

uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }

void encryptBlock(const uint8_t* rk, const uint8_t in[16], uint8_t out[16]) {
  uint8_t s[16];
  for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ rk[i]);
  for (int r = 1; r <= kRounds; r++) {
    uint8_t t[16];
    // SubBytes and ShiftRows together: row n of the column-major state moves n.
    for (int i = 0; i < 16; i++) t[i] = kSbox[s[(i + 4 * (i % 4)) % 16]];
    if (r < kRounds) {
      for (int c = 0; c < 16; c += 4) {
        const uint8_t a = t[c], b = t[c + 1], d = t[c + 2], e = t[c + 3];
        const uint8_t all = (uint8_t)(a ^ b ^ d ^ e);
        t[c] = (uint8_t)(a ^ all ^ xtime((uint8_t)(a ^ b)));
        t[c + 1] = (uint8_t)(b ^ all ^ xtime((uint8_t)(b ^ d)));
        t[c + 2] = (uint8_t)(d ^ all ^ xtime((uint8_t)(d ^ e)));
        t[c + 3] = (uint8_t)(e ^ all ^ xtime((uint8_t)(e ^ a)));
      }
    }
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(t[i] ^ rk[16 * r + i]);
  }
  memcpy(out, s, 16);
}

void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}
uint32_t get32(const uint8_t* p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// Meshtastic's nonce: packet id (64-bit), sender, zero counter.
void cryptPacket(uint32_t id, uint32_t from, const uint8_t* in, uint8_t* out, size_t len) {
  uint8_t iv[16] = {0};
  put32(iv, id);
  put32(iv + 8, from);
  gcAes256Ctr(kKey, iv, in, out, len);
}

// ── Protobuf ─────────────────────────────────────────────────────────────────
struct Writer {
  uint8_t* buf;
  size_t cap;
  size_t n = 0;
  bool ok = true;

  void byte(uint8_t b) {
    if (n < cap) buf[n++] = b;
    else ok = false;
  }
  void varint(uint64_t v) {
    while (v > 0x7F) {
      byte((uint8_t)(v | 0x80));
      v >>= 7;
    }
    byte((uint8_t)v);
  }
  void uint(uint32_t field, uint64_t v) {
    varint(field << 3);
    varint(v);
  }
  void fixed32(uint32_t field, uint32_t v) {
    varint((field << 3) | 5);
    for (int i = 0; i < 4; i++) byte((uint8_t)(v >> (8 * i)));
  }
  void bytes(uint32_t field, const void* p, size_t len) {
    varint((field << 3) | 2);
    varint(len);
    for (size_t i = 0; i < len; i++) byte(((const uint8_t*)p)[i]);
  }
};

// One field at a time; next() is false at the end and on malformed input,
// which bad() tells apart.
struct Reader {
  const uint8_t* p;
  size_t len;
  size_t i = 0;
  bool err = false;
  uint32_t field = 0;
  uint32_t wire = 0;
  uint64_t num = 0;               // varint and fixed32
  const uint8_t* data = nullptr;  // length-delimited
  size_t data_len = 0;

  bool varint(uint64_t& v) {
    v = 0;
    for (int shift = 0; i < len && shift < 64; shift += 7) {
      const uint8_t b = p[i++];
      v |= (uint64_t)(b & 0x7F) << shift;
      if (!(b & 0x80)) return true;
    }
    return false;
  }
  bool next() {
    if (err || i >= len) return false;
    uint64_t tag;
    err = true;
    if (!varint(tag)) return false;
    field = (uint32_t)(tag >> 3);
    wire = (uint32_t)(tag & 7);
    if (wire == 0) {
      if (!varint(num)) return false;
    } else if (wire == 2) {
      uint64_t sz;
      if (!varint(sz) || sz > len - i) return false;
      data = p + i;
      data_len = (size_t)sz;
      i += data_len;
    } else if (wire == 5 || wire == 1) {
      const size_t sz = wire == 5 ? 4 : 8;
      if (sz > len - i) return false;
      num = get32(p + i);
      i += sz;
    } else {
      return false;
    }
    err = false;
    return true;
  }
};

size_t encodeEnvelope(uint32_t from, uint32_t id, uint32_t port, const void* payload, size_t len,
                      uint8_t* out, size_t cap, uint32_t react_to = 0) {
  uint8_t data[kDataMax];
  Writer d{data, sizeof data};
  d.uint(1, port);
  d.bytes(2, payload, len);
  if (react_to) {
    d.fixed32(7, react_to);  // Data.reply_id
    d.fixed32(8, 1);         // Data.emoji: a reaction, not a reply
  }
  // Data.bitfield, OK_TO_MQTT set: receivers may drop a packet without it.
  d.uint(9, 1);
  if (!d.ok) return 0;
  cryptPacket(id, from, data, data, d.n);

  uint8_t packet[kDataMax + 64];
  Writer m{packet, sizeof packet};
  m.fixed32(MP_FROM, from);
  m.fixed32(MP_TO, kBroadcast);
  m.uint(MP_CHANNEL, channelHash());
  m.bytes(MP_ENCRYPTED, data, d.n);
  m.fixed32(MP_ID, id);
  m.fixed32(MP_RX_SNR, 0);
  m.uint(MP_HOP_LIMIT, 0);
  m.uint(MP_HOP_START, 0);
  if (from & 0xFF) m.uint(MP_RELAY_NODE, from & 0xFF);
  if (!m.ok) return 0;

  char gateway[12];
  snprintf(gateway, sizeof gateway, "!%08lx", (unsigned long)from);
  Writer e{out, cap};
  e.bytes(1, packet, m.n);
  e.bytes(2, kGcChannel, strlen(kGcChannel));
  e.bytes(3, gateway, strlen(gateway));
  return e.ok ? e.n : 0;
}

// Copies at most max_bytes of text, whole UTF-8 sequences only, control
// characters (but newline) as spaces. Stops at a NUL.
void copyText(char* out, size_t max_bytes, const uint8_t* in, size_t len) {
  char tmp[kGcTextMax + 5];
  size_t n = 0;
  for (; n < len && n < sizeof tmp - 1 && in[n]; n++) {
    const uint8_t c = in[n];
    tmp[n] = (c < 0x20 && c != '\n') || c == 0x7F ? ' ' : (char)c;
  }
  tmp[n] = '\0';
  const size_t keep = mcUtf8Cap(tmp, max_bytes);
  memcpy(out, tmp, keep);
  out[keep] = '\0';
}

}  // namespace

void gcAes256Ctr(const uint8_t key[32], const uint8_t iv[16], const uint8_t* in, uint8_t* out,
                 size_t len) {
  uint8_t rk[16 * (kRounds + 1)];
  expandKey(key, rk);
  uint8_t ctr[16], ks[16];
  memcpy(ctr, iv, 16);
  for (size_t i = 0; i < len; i++) {
    if (i % 16 == 0) {
      encryptBlock(rk, ctr, ks);
      for (int j = 15; j >= 0 && ++ctr[j] == 0; j--) {}
    }
    out[i] = (uint8_t)(in[i] ^ ks[i % 16]);
  }
}

uint32_t gcNodeId(const uint8_t* pub_key, size_t len) {
  static const char kLabel[] = "camillia-mc global node";
  uint8_t buf[sizeof kLabel - 1 + 64], hash[32];
  if (len > 64) len = 64;
  memcpy(buf, kLabel, sizeof kLabel - 1);
  memcpy(buf + sizeof kLabel - 1, pub_key, len);
  mcSha256(buf, sizeof kLabel - 1 + len, hash);
  // 0..3 and the broadcast address are reserved.
  for (int i = 0; i + 4 <= 32; i += 4) {
    const uint32_t id = get32(hash + i);
    if (id > 3 && id != kBroadcast) return id;
  }
  return 4;
}

bool gcPublishTopic(char* out, size_t cap, uint32_t node) {
  const int n = snprintf(out, cap, "%s/2/e/%s/!%08lx", kRoot, kGcChannel, (unsigned long)node);
  return n > 0 && (size_t)n < cap;
}

bool gcSubscribeTopic(char* out, size_t cap) {
  const int n = snprintf(out, cap, "%s/2/e/%s/#", kRoot, kGcChannel);
  return n > 0 && (size_t)n < cap;
}

size_t gcEncodeText(uint32_t from, uint32_t id, const char* text, uint8_t* out, size_t cap,
                    uint32_t react_to) {
  const size_t len = text ? strlen(text) : 0;
  if (len == 0 || len > kGcSendCap) return 0;
  return encodeEnvelope(from, id, kPortText, text, len, out, cap, react_to);
}

size_t gcEncodeName(uint32_t from, uint32_t id, const char* name, uint8_t* out, size_t cap) {
  if (!name || !name[0]) return 0;
  char id_str[12], short_name[5];
  snprintf(id_str, sizeof id_str, "!%08lx", (unsigned long)from);
  snprintf(short_name, sizeof short_name, "%04lx", (unsigned long)(from & 0xFFFF));
  uint8_t user[96];
  Writer u{user, sizeof user};
  u.bytes(1, id_str, strlen(id_str));
  u.bytes(2, name, mcUtf8Cap(name, kGcNameMax));
  u.bytes(3, short_name, strlen(short_name));
  // No MAC and no public_key: camillia-mt pins the first key it sees for a
  // node, and a MeshCore key is not one it can use.
  u.uint(5, kHwPrivate);
  if (!u.ok) return 0;
  return encodeEnvelope(from, id, kPortNodeInfo, user, u.n, out, cap);
}

bool gcDecode(const uint8_t* buf, size_t len, uint32_t my_node, GcIncoming& out) {
  memset(&out, 0, sizeof out);
  if (!buf || !my_node) return false;

  const uint8_t* packet = nullptr;
  size_t packet_len = 0;
  bool on_global = false;
  Reader e{buf, len};
  while (e.next()) {
    if (e.wire != 2) continue;
    if (e.field == 1) {
      packet = e.data;
      packet_len = e.data_len;
    } else if (e.field == 2) {
      on_global = e.data_len == strlen(kGcChannel) && !memcmp(e.data, kGcChannel, e.data_len);
    }
  }
  if (e.err || !packet || !on_global) return false;

  uint32_t from = 0, to = 0, id = 0, channel = 0;
  const uint8_t* cipher = nullptr;
  size_t cipher_len = 0;
  Reader m{packet, packet_len};
  while (m.next()) {
    if (m.wire == 5 && m.field == MP_FROM) from = (uint32_t)m.num;
    else if (m.wire == 5 && m.field == MP_TO) to = (uint32_t)m.num;
    else if (m.wire == 5 && m.field == MP_ID) id = (uint32_t)m.num;
    else if (m.wire == 0 && m.field == MP_CHANNEL) channel = (uint32_t)m.num;
    else if (m.wire == 2 && m.field == MP_ENCRYPTED) {
      cipher = m.data;
      cipher_len = m.data_len;
    }
  }
  if (m.err || !cipher || cipher_len == 0 || channel != channelHash()) return false;
  if (from == 0 || from == kBroadcast || from == my_node || to != kBroadcast) return false;

  uint8_t data[256];
  if (cipher_len > sizeof data) return false;
  cryptPacket(id, from, cipher, data, cipher_len);

  uint32_t port = 0, reply_to = 0, emoji = 0;
  const uint8_t* payload = nullptr;
  size_t payload_len = 0;
  Reader d{data, cipher_len};
  while (d.next()) {
    if (d.wire == 0 && d.field == 1) port = (uint32_t)d.num;
    else if (d.wire == 5 && d.field == 7) reply_to = (uint32_t)d.num;
    else if (d.wire == 5 && d.field == 8) emoji = (uint32_t)d.num;
    else if (d.wire == 2 && d.field == 2) {
      payload = d.data;
      payload_len = d.data_len;
    }
  }
  if (d.err || !payload) return false;

  out.from = from;
  out.id = id;
  if (port == kPortText) {
    out.kind = GcIncoming::Kind::Text;
    if (emoji) out.react_to = reply_to;
    copyText(out.text, kGcTextMax, payload, payload_len);
  } else if (port == kPortNodeInfo) {
    out.kind = GcIncoming::Kind::Name;
    Reader u{payload, payload_len};
    while (u.next()) {
      if (u.wire == 2 && u.field == 2) copyText(out.text, kGcNameMax, u.data, u.data_len);
    }
    if (u.err) return false;
    for (char* p = out.text; *p; p++) if (*p == '\n') *p = ' ';
  } else {
    return false;
  }
  return out.text[0] != '\0';
}

bool gcAnnounceDue(bool just_connected, bool ever_sent, uint32_t now, uint32_t last) {
  return just_connected || !ever_sent || (uint32_t)(now - last) >= kGcAnnounceMs;
}
