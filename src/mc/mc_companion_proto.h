// SPDX-License-Identifier: GPL-3.0-or-later
// MeshCore companion protocol: the frame layouts the phone app speaks, the
// offline message queue and the table that maps a phone send to its ACK.
// Pure (no Arduino, no meshcomod) so it builds in the native tests.
//
// Codes and layouts follow meshcomod examples/companion_radio/MyMesh.cpp
// (MIT, MeshCore / ripplebiz), as wadamesh (GPL-3.0, ALLFATHER-BV) uses them.
#pragma once

#include <stddef.h>
#include <stdint.h>

// meshcomod BaseSerialInterface MAX_FRAME_SIZE.
static constexpr size_t MCC_MAX_FRAME = 176;
static constexpr size_t MCC_PUB_KEY = 32;
static constexpr size_t MCC_MAX_PATH = 64;   // meshcomod MAX_PATH_SIZE

enum : uint8_t {
  MCC_CMD_APP_START = 1,
  MCC_CMD_SEND_TXT_MSG = 2,
  MCC_CMD_SEND_CHANNEL_TXT_MSG = 3,
  MCC_CMD_GET_CONTACTS = 4,
  MCC_CMD_GET_DEVICE_TIME = 5,
  MCC_CMD_SET_DEVICE_TIME = 6,
  MCC_CMD_SEND_SELF_ADVERT = 7,
  MCC_CMD_SET_ADVERT_NAME = 8,
  MCC_CMD_ADD_UPDATE_CONTACT = 9,
  MCC_CMD_SYNC_NEXT_MESSAGE = 10,
  MCC_CMD_SET_RADIO_PARAMS = 11,
  MCC_CMD_SET_RADIO_TX_POWER = 12,
  MCC_CMD_RESET_PATH = 13,
  MCC_CMD_SET_ADVERT_LATLON = 14,
  MCC_CMD_REMOVE_CONTACT = 15,
  MCC_CMD_SHARE_CONTACT = 16,
  MCC_CMD_EXPORT_CONTACT = 17,
  MCC_CMD_IMPORT_CONTACT = 18,
  MCC_CMD_REBOOT = 19,
  MCC_CMD_GET_BATT_AND_STORAGE = 20,
  MCC_CMD_SET_TUNING_PARAMS = 21,
  MCC_CMD_DEVICE_QUERY = 22,
  MCC_CMD_EXPORT_PRIVATE_KEY = 23,
  MCC_CMD_IMPORT_PRIVATE_KEY = 24,
  MCC_CMD_SEND_LOGIN = 26,
  MCC_CMD_HAS_CONNECTION = 28,
  MCC_CMD_LOGOUT = 29,
  MCC_CMD_GET_CONTACT_BY_KEY = 30,
  MCC_CMD_GET_CHANNEL = 31,
  MCC_CMD_SET_CHANNEL = 32,
  MCC_CMD_SET_DEVICE_PIN = 37,
  MCC_CMD_SET_OTHER_PARAMS = 38,
  MCC_CMD_GET_CUSTOM_VARS = 40,
  MCC_CMD_SET_CUSTOM_VAR = 41,
  MCC_CMD_GET_TUNING_PARAMS = 43,
  MCC_CMD_SET_FLOOD_SCOPE = 54,
  MCC_CMD_SET_AUTOADD_CONFIG = 58,
  MCC_CMD_GET_AUTOADD_CONFIG = 59,
  MCC_CMD_GET_ALLOWED_REPEAT_FREQ = 60,
  MCC_CMD_SET_PATH_HASH_MODE = 61,
  MCC_CMD_SET_DEFAULT_FLOOD_SCOPE = 63,
  MCC_CMD_GET_DEFAULT_FLOOD_SCOPE = 64,
};

enum : uint8_t {
  MCC_RESP_OK = 0,
  MCC_RESP_ERR = 1,
  MCC_RESP_CONTACTS_START = 2,
  MCC_RESP_CONTACT = 3,
  MCC_RESP_END_OF_CONTACTS = 4,
  MCC_RESP_SELF_INFO = 5,
  MCC_RESP_SENT = 6,
  MCC_RESP_CONTACT_MSG_RECV = 7,
  MCC_RESP_CHANNEL_MSG_RECV = 8,
  MCC_RESP_CURR_TIME = 9,
  MCC_RESP_NO_MORE_MESSAGES = 10,
  MCC_RESP_EXPORT_CONTACT = 11,
  MCC_RESP_BATT_AND_STORAGE = 12,
  MCC_RESP_DEVICE_INFO = 13,
  MCC_RESP_DISABLED = 15,
  MCC_RESP_CONTACT_MSG_RECV_V3 = 16,
  MCC_RESP_CHANNEL_MSG_RECV_V3 = 17,
  MCC_RESP_CHANNEL_INFO = 18,
  MCC_RESP_CUSTOM_VARS = 21,
  MCC_RESP_TUNING_PARAMS = 23,
  MCC_RESP_AUTOADD_CONFIG = 25,
  MCC_RESP_ALLOWED_REPEAT_FREQ = 26,
  MCC_RESP_DEFAULT_FLOOD_SCOPE = 28,

  MCC_PUSH_ADVERT = 0x80,
  MCC_PUSH_PATH_UPDATED = 0x81,
  MCC_PUSH_SEND_CONFIRMED = 0x82,
  MCC_PUSH_MSG_WAITING = 0x83,
  MCC_PUSH_LOGIN_SUCCESS = 0x85,
  MCC_PUSH_LOGIN_FAIL = 0x86,
  MCC_PUSH_LOG_RX_DATA = 0x88,
  MCC_PUSH_NEW_ADVERT = 0x8A,
  MCC_PUSH_CONTACT_DELETED = 0x8F,
};

enum : uint8_t {
  MCC_ERR_UNSUPPORTED = 1,
  MCC_ERR_NOT_FOUND = 2,
  MCC_ERR_TABLE_FULL = 3,
  MCC_ERR_BAD_STATE = 4,
  MCC_ERR_FILE_IO = 5,
  MCC_ERR_ILLEGAL_ARG = 6,
};

// What the protocol carries of a contact (meshcomod ContactInfo, minus the
// runtime fields).
struct MccContact {
  uint8_t pub_key[MCC_PUB_KEY];
  uint8_t type;
  uint8_t flags;
  uint8_t out_path_len;
  uint8_t out_path[MCC_MAX_PATH];
  char name[32];
  uint32_t last_advert;
  int32_t lat;
  int32_t lon;
  uint32_t lastmod;
};

// [code, pubkey32, type, flags, out_path_len, out_path64, name32, last_advert,
//  lat, lon, lastmod]; out needs MCC_MAX_FRAME bytes. Returns the length.
size_t mccEncodeContact(uint8_t code, const MccContact& c, uint8_t* out);
// CMD_ADD_UPDATE_CONTACT. lat/lon and lastmod are optional; a missing
// lastmod is left as `now`. False when the frame is too short.
bool mccDecodeContact(const uint8_t* frame, size_t len, uint32_t now, MccContact& out);

// A received direct message. v3 = [16, snr*4, 0, 0, prefix6, path_len,
// txt_type, ts, extra, text]; older apps get [7, prefix6, path_len, txt_type,
// ts, extra, text]. Text is cut to fit. Returns the length.
size_t mccEncodeContactMsg(bool v3, int8_t snr_q4, const uint8_t* prefix6, uint8_t path_len,
                           uint8_t txt_type, uint32_t ts, const uint8_t* extra, size_t extra_len,
                           const char* text, uint8_t* out);
// v3 = [17, snr*4, 0, 0, idx, path_len, txt_type, ts, text]; older apps get
// [8, idx, path_len, txt_type, ts, text].
size_t mccEncodeChannelMsg(bool v3, int8_t snr_q4, uint8_t idx, uint8_t path_len, uint8_t txt_type,
                           uint32_t ts, const char* text, uint8_t* out);

struct MccSelfInfo {
  uint8_t adv_type;
  int8_t tx_power;
  int8_t max_tx_power;
  const uint8_t* pub_key;
  int32_t lat, lon;
  uint8_t multi_acks, advert_loc_policy, telemetry, manual_add;
  uint32_t freq_khz, bw_hz;
  uint8_t sf, cr;
  const char* name;
};
size_t mccEncodeSelfInfo(const MccSelfInfo& s, uint8_t* out);

struct MccDeviceInfo {
  uint8_t ver_code;
  uint16_t max_contacts;
  uint8_t max_channels;
  uint32_t ble_pin;
  const char* build_date;     // up to 11 chars
  const char* manufacturer;   // up to 39
  const char* version;        // up to 19
  uint8_t client_repeat;      // v9+
  uint8_t path_hash_mode;     // v10+
};
size_t mccEncodeDeviceInfo(const MccDeviceInfo& d, uint8_t* out);

// CMD_SEND_TXT_MSG [2, txt_type, attempt, ts, prefix6, text...].
struct MccTxtCmd {
  uint8_t txt_type;
  uint8_t attempt;
  uint32_t ts;
  const uint8_t* prefix6;
  const char* text;   // not NUL-terminated
  size_t text_len;
};
bool mccParseTxtCmd(const uint8_t* frame, size_t len, MccTxtCmd& out);

// CMD_SEND_CHANNEL_TXT_MSG [3, txt_type, idx, ts, text...].
struct MccChanCmd {
  uint8_t txt_type;
  uint8_t idx;
  uint32_t ts;
  const char* text;
  size_t text_len;
};
bool mccParseChanCmd(const uint8_t* frame, size_t len, MccChanCmd& out);

// 0 (no PIN) or six digits, as CMD_SET_DEVICE_PIN accepts.
bool mccPinValid(uint32_t pin);
// Maps any 32-bit random value to a six-digit PIN.
uint32_t mccPinFromRandom(uint32_t r);

uint32_t mccTextHash(const char* text, size_t len);

// Messages waiting for the phone (CMD_SYNC_NEXT_MESSAGE pops them in order).
// When full, the oldest channel message makes room, else the oldest message.
class MccOfflineQueue {
 public:
  static constexpr int kSize = 24;
  void clear() { count_ = 0; }
  int count() const { return count_; }
  void push(const uint8_t* frame, size_t len);
  // Copies the oldest frame out and drops it; 0 when empty.
  size_t pop(uint8_t* out);

 private:
  struct Frame {
    uint8_t len;
    uint8_t buf[MCC_MAX_FRAME];
  };
  static bool isChannel(const Frame& f);
  void removeAt(int i);
  Frame q_[kSize];
  int count_ = 0;
};

// Direct messages the phone sent. McStore owns the retries, and each retry
// carries a new ACK code, so the ACK the phone was told comes from here; a
// phone retry of the same message is answered from here instead of sending
// it again.
class MccSendTable {
 public:
  static constexpr int kSize = 8;
  static constexpr uint32_t kRetryWindowMs = 120000;
  struct Entry {
    bool used;
    uint8_t prefix[6];
    uint32_t phone_ts;
    uint32_t text_hash;
    uint32_t store_seq;
    uint32_t phone_ack;
    uint32_t timeout_ms;
    bool flood;
    bool acked;
    uint32_t sent_ms;
  };
  void clear();
  void add(const uint8_t* prefix6, uint32_t phone_ts, uint32_t text_hash, uint32_t store_seq,
           uint32_t phone_ack, uint32_t timeout_ms, bool flood, uint32_t now_ms);
  // The earlier send of the same message, within kRetryWindowMs; else null.
  const Entry* findRetry(const uint8_t* prefix6, uint32_t phone_ts, uint32_t text_hash,
                         uint32_t now_ms) const;
  // Marks the entry for that store seq ACKed; false if not ours.
  bool onAcked(uint32_t store_seq, uint32_t& phone_ack, uint32_t& sent_ms);

 private:
  Entry e_[kSize] = {};
  int next_ = 0;
};

// The value in a SET_CUSTOM_VAR payload "gps:0" or "gps:1", or -1 for any other.
int mccGpsVar(const uint8_t* s, size_t n);
