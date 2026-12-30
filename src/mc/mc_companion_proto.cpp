// SPDX-License-Identifier: GPL-3.0-or-later
// MeshCore companion protocol frames (see mc_companion_proto.h).
// Layouts adapted from meshcomod examples/companion_radio/MyMesh.cpp (MIT).
#include "mc_companion_proto.h"

#include <string.h>

namespace {

void putU32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

uint32_t getU32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Copies a C string into a fixed field, zero padded, always leaving a NUL.
void putStrField(uint8_t* p, size_t field, const char* s) {
  memset(p, 0, field);
  if (!s) return;
  size_t n = strnlen(s, field - 1);
  memcpy(p, s, n);
}

size_t putText(uint8_t* out, size_t i, const char* text) {
  if (!text) return i;
  size_t n = strlen(text);
  if (n > MCC_MAX_FRAME - i) n = MCC_MAX_FRAME - i;
  memcpy(out + i, text, n);
  return i + n;
}

}  // namespace

size_t mccEncodeContact(uint8_t code, const MccContact& c, uint8_t* out) {
  size_t i = 0;
  out[i++] = code;
  memcpy(out + i, c.pub_key, MCC_PUB_KEY);
  i += MCC_PUB_KEY;
  out[i++] = c.type;
  out[i++] = c.flags;
  out[i++] = c.out_path_len;
  memcpy(out + i, c.out_path, MCC_MAX_PATH);
  i += MCC_MAX_PATH;
  putStrField(out + i, 32, c.name);
  i += 32;
  putU32(out + i, c.last_advert);
  i += 4;
  putU32(out + i, (uint32_t)c.lat);
  i += 4;
  putU32(out + i, (uint32_t)c.lon);
  i += 4;
  putU32(out + i, c.lastmod);
  i += 4;
  return i;
}

bool mccDecodeContact(const uint8_t* frame, size_t len, uint32_t now, MccContact& out) {
  // code + key + type + flags + path_len + path + name + last_advert
  constexpr size_t kMin = 1 + MCC_PUB_KEY + 3 + MCC_MAX_PATH + 32 + 4;
  if (!frame || len < kMin) return false;
  memset(&out, 0, sizeof out);
  size_t i = 1;
  memcpy(out.pub_key, frame + i, MCC_PUB_KEY);
  i += MCC_PUB_KEY;
  out.type = frame[i++];
  out.flags = frame[i++];
  out.out_path_len = frame[i++];
  memcpy(out.out_path, frame + i, MCC_MAX_PATH);
  i += MCC_MAX_PATH;
  memcpy(out.name, frame + i, 32);
  out.name[31] = '\0';
  i += 32;
  out.last_advert = getU32(frame + i);
  i += 4;
  if (len >= i + 8) {
    out.lat = (int32_t)getU32(frame + i);
    out.lon = (int32_t)getU32(frame + i + 4);
    i += 8;
  }
  out.lastmod = len >= i + 4 ? getU32(frame + i) : now;
  return true;
}

size_t mccEncodeContactMsg(bool v3, int8_t snr_q4, const uint8_t* prefix6, uint8_t path_len,
                           uint8_t txt_type, uint32_t ts, const uint8_t* extra, size_t extra_len,
                           const char* text, uint8_t* out) {
  size_t i = 0;
  if (v3) {
    out[i++] = MCC_RESP_CONTACT_MSG_RECV_V3;
    out[i++] = (uint8_t)snr_q4;
    out[i++] = 0;
    out[i++] = 0;
  } else {
    out[i++] = MCC_RESP_CONTACT_MSG_RECV;
  }
  memcpy(out + i, prefix6, 6);
  i += 6;
  out[i++] = path_len;
  out[i++] = txt_type;
  putU32(out + i, ts);
  i += 4;
  if (extra && extra_len) {
    if (extra_len > 8) extra_len = 8;
    memcpy(out + i, extra, extra_len);
    i += extra_len;
  }
  return putText(out, i, text);
}

size_t mccEncodeChannelMsg(bool v3, int8_t snr_q4, uint8_t idx, uint8_t path_len, uint8_t txt_type,
                           uint32_t ts, const char* text, uint8_t* out) {
  size_t i = 0;
  if (v3) {
    out[i++] = MCC_RESP_CHANNEL_MSG_RECV_V3;
    out[i++] = (uint8_t)snr_q4;
    out[i++] = 0;
    out[i++] = 0;
  } else {
    out[i++] = MCC_RESP_CHANNEL_MSG_RECV;
  }
  out[i++] = idx;
  out[i++] = path_len;
  out[i++] = txt_type;
  putU32(out + i, ts);
  i += 4;
  return putText(out, i, text);
}

size_t mccEncodeSelfInfo(const MccSelfInfo& s, uint8_t* out) {
  size_t i = 0;
  out[i++] = MCC_RESP_SELF_INFO;
  out[i++] = s.adv_type;
  out[i++] = (uint8_t)s.tx_power;
  out[i++] = (uint8_t)s.max_tx_power;
  memcpy(out + i, s.pub_key, MCC_PUB_KEY);
  i += MCC_PUB_KEY;
  putU32(out + i, (uint32_t)s.lat);
  i += 4;
  putU32(out + i, (uint32_t)s.lon);
  i += 4;
  out[i++] = s.multi_acks;
  out[i++] = s.advert_loc_policy;
  out[i++] = s.telemetry;
  out[i++] = s.manual_add;
  putU32(out + i, s.freq_khz);
  i += 4;
  putU32(out + i, s.bw_hz);
  i += 4;
  out[i++] = s.sf;
  out[i++] = s.cr;
  return putText(out, i, s.name);
}

size_t mccEncodeDeviceInfo(const MccDeviceInfo& d, uint8_t* out) {
  size_t i = 0;
  out[i++] = MCC_RESP_DEVICE_INFO;
  out[i++] = d.ver_code;
  out[i++] = (uint8_t)(d.max_contacts / 2);
  out[i++] = d.max_channels;
  putU32(out + i, d.ble_pin);
  i += 4;
  putStrField(out + i, 12, d.build_date);
  i += 12;
  putStrField(out + i, 40, d.manufacturer);
  i += 40;
  putStrField(out + i, 20, d.version);
  i += 20;
  out[i++] = d.client_repeat;
  out[i++] = d.path_hash_mode;
  return i;
}

bool mccParseTxtCmd(const uint8_t* frame, size_t len, MccTxtCmd& out) {
  if (!frame || len < 14 || frame[0] != MCC_CMD_SEND_TXT_MSG) return false;
  out.txt_type = frame[1];
  out.attempt = frame[2];
  out.ts = getU32(frame + 3);
  out.prefix6 = frame + 7;
  out.text = (const char*)frame + 13;
  out.text_len = len - 13;
  return true;
}

bool mccParseChanCmd(const uint8_t* frame, size_t len, MccChanCmd& out) {
  if (!frame || len < 7 || frame[0] != MCC_CMD_SEND_CHANNEL_TXT_MSG) return false;
  out.txt_type = frame[1];
  out.idx = frame[2];
  out.ts = getU32(frame + 3);
  out.text = (const char*)frame + 7;
  out.text_len = len - 7;
  return true;
}

bool mccPinValid(uint32_t pin) { return pin == 0 || (pin >= 100000 && pin <= 999999); }

uint32_t mccPinFromRandom(uint32_t r) { return 100000 + r % 900000; }

uint32_t mccTextHash(const char* text, size_t len) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (size_t i = 0; i < len && text[i]; i++) {
    h ^= (uint8_t)text[i];
    h *= 16777619u;
  }
  return h;
}

// --- MccOfflineQueue ----------------------------------------------------------

bool MccOfflineQueue::isChannel(const Frame& f) {
  return f.len && (f.buf[0] == MCC_RESP_CHANNEL_MSG_RECV || f.buf[0] == MCC_RESP_CHANNEL_MSG_RECV_V3);
}

void MccOfflineQueue::removeAt(int i) {
  for (int j = i; j + 1 < count_; j++) q_[j] = q_[j + 1];
  count_--;
}

void MccOfflineQueue::push(const uint8_t* frame, size_t len) {
  if (!frame || len == 0) return;
  if (len > MCC_MAX_FRAME) len = MCC_MAX_FRAME;
  if (count_ >= kSize) {
    int victim = 0;
    for (int i = 0; i < count_; i++) {
      if (isChannel(q_[i])) {
        victim = i;
        break;
      }
    }
    removeAt(victim);
  }
  q_[count_].len = (uint8_t)len;
  memcpy(q_[count_].buf, frame, len);
  count_++;
}

size_t MccOfflineQueue::pop(uint8_t* out) {
  if (count_ == 0) return 0;
  const size_t n = q_[0].len;
  memcpy(out, q_[0].buf, n);
  removeAt(0);
  return n;
}

// --- MccSendTable -------------------------------------------------------------

void MccSendTable::clear() {
  memset(e_, 0, sizeof e_);
  next_ = 0;
}

void MccSendTable::add(const uint8_t* prefix6, uint32_t phone_ts, uint32_t text_hash,
                       uint32_t store_seq, uint32_t phone_ack, uint32_t timeout_ms, bool flood,
                       uint32_t now_ms) {
  Entry& e = e_[next_];
  next_ = (next_ + 1) % kSize;
  e.used = true;
  memcpy(e.prefix, prefix6, 6);
  e.phone_ts = phone_ts;
  e.text_hash = text_hash;
  e.store_seq = store_seq;
  e.phone_ack = phone_ack;
  e.timeout_ms = timeout_ms;
  e.flood = flood;
  e.acked = false;
  e.sent_ms = now_ms;
}

const MccSendTable::Entry* MccSendTable::findRetry(const uint8_t* prefix6, uint32_t phone_ts,
                                                   uint32_t text_hash, uint32_t now_ms) const {
  for (const Entry& e : e_) {
    if (e.used && e.phone_ts == phone_ts && e.text_hash == text_hash &&
        memcmp(e.prefix, prefix6, 6) == 0 && now_ms - e.sent_ms < kRetryWindowMs)
      return &e;
  }
  return nullptr;
}

bool MccSendTable::onAcked(uint32_t store_seq, uint32_t& phone_ack, uint32_t& sent_ms) {
  for (Entry& e : e_) {
    if (e.used && !e.acked && e.store_seq == store_seq) {
      e.acked = true;
      phone_ack = e.phone_ack;
      sent_ms = e.sent_ms;
      return true;
    }
  }
  return false;
}

int mccGpsVar(const uint8_t* s, size_t n) {
  if (n > 5 && s[5] == 0) n = 5;   // some apps send the terminator
  if (n != 5 || memcmp(s, "gps:", 4) != 0) return -1;
  return s[4] == '0' ? 0 : s[4] == '1' ? 1 : -1;
}
