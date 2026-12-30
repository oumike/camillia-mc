// SPDX-License-Identifier: GPL-3.0-or-later
// Companion link (see mc_companion.h).
//
// Adapted from meshcomod examples/companion_radio/MyMesh.cpp (MIT, MeshCore):
// command set, reply/push layouts, offline queue and contact streaming; and
// from wadamesh helpers/esp32/MultiTransportCompanionInterface.cpp (GPL-3.0,
// ALLFATHER-BV): the NimBLE MTU fix and the low-heap BLE start guard.
#include "mc_companion.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <new>
#include <string.h>

#include <helpers/ArduinoSerialInterface.h>
// MC_BLE_COMPANION=0 builds (the ESP32-P4 boards, whose Bluetooth is on the
// ESP32-C6) have no NimBLE: the phone link is USB only and BLE reports off.
#ifndef MC_BLE_COMPANION
#define MC_BLE_COMPANION 1
#endif
#if MC_BLE_COMPANION
#include <helpers/esp32/SerialBLEInterface.h>
#endif

#include "battery_util.h"
#include "config.h"   // HAS_GPS, HAS_SYSTEM_SETTINGS
#include "gps.h"
#include "mc/mc_companion_proto.h"
#include "mc/mc_mesh.h"

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

#ifndef HAS_GPS
#error "HAS_GPS comes from the board header (config.h)"
#endif

namespace {

constexpr uint8_t kPhoneChannels = kMcPhoneChannels;
// Below this much free internal heap a cold NimBLE start could starve Wi-Fi,
// LVGL or TLS (wadamesh's guard).
constexpr size_t kBleMinFreeHeap = 50 * 1024;
constexpr size_t kBleMinBlock = 20 * 1024;
// Stock companion firmware's reply to DEVICE_QUERY says which frames it
// understands; 10 (upstream 1.14) adds client repeat, path hash mode, flood
// scope and auto-add config.
constexpr uint8_t kFirmwareVerCode = 10;

void putU32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
uint32_t getU32(const uint8_t* p) {
  uint32_t v;
  memcpy(&v, p, 4);
  return v;
}

// The pairing PIN can change while the stack is up; NimBLE asks the server
// callbacks only when its static passkey is 123456, so this answers then too.
#if MC_BLE_COMPANION
class McBleInterface : public SerialBLEInterface {
 public:
  uint32_t pin = 0;

 protected:
  uint32_t onPassKeyRequest() override { return pin; }
};
#else
// Never instantiated: startBle() refuses, so ble_ stays null.
class McBleInterface : public BaseSerialInterface {
 public:
  uint32_t pin = 0;
  void begin(const char*, const char*, uint32_t) {}
  void enable() override {}
  void disable() override {}
  bool isEnabled() const override { return false; }
  bool isConnected() const override { return false; }
  bool isWriteBusy() const override { return false; }
  size_t writeFrame(const uint8_t*, size_t) override { return 0; }
  size_t checkRecvFrame(uint8_t*) override { return 0; }
};
#endif

void toMcc(const ContactInfo& c, MccContact& o) {
  memset(&o, 0, sizeof o);
  memcpy(o.pub_key, c.id.pub_key, MCC_PUB_KEY);
  o.type = c.type;
  o.flags = c.flags;
  o.out_path_len = c.out_path_len;
  memcpy(o.out_path, c.out_path, MCC_MAX_PATH);
  memcpy(o.name, c.name, sizeof o.name);
  o.name[sizeof o.name - 1] = '\0';
  o.last_advert = c.last_advert_timestamp;
  o.lat = c.gps_lat;
  o.lon = c.gps_lon;
  o.lastmod = c.lastmod;
}

class Companion : public McCompanionSink {
 public:
  void begin(McMesh& mesh);
  void loop();

  bool setBle(bool on);
  void setUsb(bool on);
  bool setPin(uint32_t pin);
  bool bleConnected() const { return ble_ && ble_->isEnabled() && ble_->isConnected(); }
  bool usbConnected() const { return usb_on_ && usb_.isConnected(); }
  bool usbOn() const { return usb_on_; }
  bool bleOn() const { return ble_ && ble_->isEnabled(); }
  uint32_t pin() const { return pin_; }

  void onContactMsg(const ContactInfo& from, uint8_t txt_type, const mesh::Packet* pkt, uint32_t ts,
                    const uint8_t* extra, uint8_t extra_len, const char* text) override;
  void onChannelMsg(uint8_t idx, const mesh::Packet* pkt, uint32_t ts, const char* text) override;
  void onAcked(uint32_t seq) override;
  void onAdvert(const ContactInfo& c, bool is_new, bool stored) override;
  void onPathUpdated(const ContactInfo& c) override;
  void onContactDeleted(const uint8_t* pub_key) override;
  void onLoginResult(const uint8_t* pub_key, bool ok, const uint8_t* resp, uint8_t len) override;
  void onRxRaw(float snr, float rssi, const uint8_t* raw, int len) override;

 private:
  bool startBle();
  bool anyEnabled() const { return bleOn() || usb_on_; }
  void handle(BaseSerialInterface* from, const uint8_t* f, size_t len);
  void reply(const uint8_t* buf, size_t len) { if (cur_) cur_->writeFrame(buf, len); }
  void replyOk() { const uint8_t b = MCC_RESP_OK; reply(&b, 1); }
  void replyErr(uint8_t err) { const uint8_t b[2] = {MCC_RESP_ERR, err}; reply(b, 2); }
  void pushAll(const uint8_t* buf, size_t len);
  void pushKey(uint8_t code, const uint8_t* pub_key);
  void queueMsg(const uint8_t* frame, size_t len);
  void streamContacts();
  void sendSelfInfo();
  void cmdSendTxt(const uint8_t* f, size_t len);
  void cmdSendChannelTxt(const uint8_t* f, size_t len);
  void cmdAddUpdateContact(const uint8_t* f, size_t len);
  void cmdSetChannel(const uint8_t* f, size_t len);

  McMesh* mesh_ = nullptr;
  McBleInterface* ble_ = nullptr;
  ArduinoSerialInterface usb_;
  bool usb_on_ = false;
  uint32_t pin_ = 0;
  BaseSerialInterface* cur_ = nullptr;
  uint8_t app_ver_ = 0;
  MccOfflineQueue* queue_ = nullptr;
  MccSendTable sends_;

  BaseSerialInterface* stream_to_ = nullptr;
  int stream_idx_ = 0;
  uint32_t stream_since_ = 0;
  uint32_t stream_newest_ = 0;

  uint8_t in_[MAX_FRAME_SIZE + 1];
  uint8_t out_[MAX_FRAME_SIZE];
};

Companion s_comp;
bool s_begun = false;

void Companion::begin(McMesh& mesh) {
  mesh_ = &mesh;
  void* q = heap_caps_malloc(sizeof(MccOfflineQueue), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (q) queue_ = new (q) MccOfflineQueue();

  pin_ = mesh.blePin();
  if (!mccPinValid(pin_) || pin_ == 0) {
    pin_ = mccPinFromRandom(esp_random());
    mesh.setBlePin(pin_);
  }
  usb_.begin(Serial);
  if (mesh.usbCompanionOn()) {
    usb_.enable();
    usb_on_ = true;
  }
  if (mesh.bleOn() && !startBle()) Serial.println("MC: companion BLE not started (low heap)");
  mesh.setCompanionSink(this);
  Serial.printf("MC: companion ble=%d usb=%d\n", bleOn() ? 1 : 0, usb_on_ ? 1 : 0);
}

bool Companion::startBle() {
#if !MC_BLE_COMPANION
  Serial.println("MC: BLE companion not built for this board");
  return false;
#else
  if (!ble_) {
    const size_t free_int = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (free_int < kBleMinFreeHeap || block < kBleMinBlock) {
      Serial.printf("MC: BLE refused, internal heap %u free, %u block\n", (unsigned)free_int,
                    (unsigned)block);
      return false;
    }
    // The frame queues (~4 KB) go to PSRAM; the NimBLE host itself is internal.
    void* mem = heap_caps_malloc(sizeof(McBleInterface), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) return false;
    // Wi-Fi and Bluetooth share the radio: if Wi-Fi is up with modem sleep
    // off (the web config turns it off), the coexistence layer aborts as the
    // BT controller starts.
    if (WiFi.getMode() != WIFI_OFF) WiFi.setSleep(true);
    ble_ = new (mem) McBleInterface();
    ble_->pin = pin_;
    char name[32];
    mesh_->nodeName(name, sizeof name);
    ble_->begin("MeshCore-", name, pin_);
    // Room for a full frame plus the ATT header (wadamesh: the stock value
    // truncated the larger frames).
    NimBLEDevice::setMTU(MAX_FRAME_SIZE + 3);
    Serial.printf("MC: BLE up, internal heap %u -> %u\n", (unsigned)free_int,
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  }
  ble_->enable();
  return true;
#endif
}

bool Companion::setBle(bool on) {
  if (!mesh_) return false;
  bool ok = true;
  if (on) {
    ok = startBle();
  } else if (ble_) {
    // The stack stays resident: NimBLE deinit/init cycles leak and fragment.
    ble_->disable();
    if (stream_to_ == ble_) stream_to_ = nullptr;
  }
  mesh_->setBleOn(on && ok);
  return ok;
}

void Companion::setUsb(bool on) {
  if (!mesh_) return;
  if (on) {
    usb_.enable();
  } else {
    usb_.disable();
    if (stream_to_ == &usb_) stream_to_ = nullptr;
  }
  usb_on_ = on;
  mesh_->setUsbCompanionOn(on);
}

bool Companion::setPin(uint32_t pin) {
  if (!mesh_ || !mccPinValid(pin)) return false;
  // No-PIN pairing would let anyone in range drive the node, so 0 (stock:
  // "pick one at boot") becomes a fresh random PIN, kept.
  if (pin == 0) pin = mccPinFromRandom(esp_random());
  if (!mesh_->setBlePin(pin)) return false;
  pin_ = pin;
  if (ble_) {
    ble_->pin = pin;
#if MC_BLE_COMPANION
    NimBLEDevice::setSecurityPasskey(pin);
#endif
  }
  return true;
}

void Companion::loop() {
  if (!mesh_) return;
  if (ble_ && ble_->isEnabled()) {
    const size_t n = ble_->checkRecvFrame(in_);
    if (n > 0) handle(ble_, in_, n);
  }
  if (usb_on_) {
    const size_t n = usb_.checkRecvFrame(in_);
    if (n > 0) handle(&usb_, in_, n);
  }
  streamContacts();
}

void Companion::pushAll(const uint8_t* buf, size_t len) {
  if (bleConnected()) ble_->writeFrame(buf, len);
  if (usbConnected()) usb_.writeFrame(buf, len);
}

void Companion::pushKey(uint8_t code, const uint8_t* pub_key) {
  uint8_t b[1 + MCC_PUB_KEY];
  b[0] = code;
  memcpy(b + 1, pub_key, MCC_PUB_KEY);
  pushAll(b, sizeof b);
}

void Companion::queueMsg(const uint8_t* frame, size_t len) {
  if (!queue_ || !anyEnabled()) return;
  queue_->push(frame, len);
  const uint8_t b = MCC_PUSH_MSG_WAITING;
  pushAll(&b, 1);
}

// --- McCompanionSink (called from McMesh::loop() with its lock held) ---------

void Companion::onContactMsg(const ContactInfo& from, uint8_t txt_type, const mesh::Packet* pkt,
                             uint32_t ts, const uint8_t* extra, uint8_t extra_len, const char* text) {
  const uint8_t path_len = pkt && pkt->isRouteFlood() ? (uint8_t)pkt->path_len : 0xFF;
  const int8_t snr = pkt ? (int8_t)(pkt->getSNR() * 4) : 0;
  uint8_t f[MCC_MAX_FRAME];
  const size_t n = mccEncodeContactMsg(app_ver_ >= 3, snr, from.id.pub_key, path_len, txt_type, ts,
                                       extra, extra_len, text, f);
  queueMsg(f, n);
}

void Companion::onChannelMsg(uint8_t idx, const mesh::Packet* pkt, uint32_t ts, const char* text) {
  const uint8_t path_len = pkt && pkt->isRouteFlood() ? (uint8_t)pkt->path_len : 0xFF;
  const int8_t snr = pkt ? (int8_t)(pkt->getSNR() * 4) : 0;
  uint8_t f[MCC_MAX_FRAME];
  const size_t n = mccEncodeChannelMsg(app_ver_ >= 3, snr, idx, path_len, TXT_TYPE_PLAIN, ts, text, f);
  queueMsg(f, n);
}

void Companion::onAcked(uint32_t seq) {
  uint32_t ack = 0, sent_ms = 0;
  if (!sends_.onAcked(seq, ack, sent_ms)) return;
  uint8_t b[9];
  b[0] = MCC_PUSH_SEND_CONFIRMED;
  putU32(b + 1, ack);
  putU32(b + 5, millis() - sent_ms);
  pushAll(b, sizeof b);
}

// As stock: a node not added to contacts goes to the app in full, so it can
// offer to add it; a known one is pushed by key.
void Companion::onAdvert(const ContactInfo& c, bool, bool stored) {
  if (stored) return pushKey(MCC_PUSH_ADVERT, c.id.pub_key);
  MccContact m;
  toMcc(c, m);
  uint8_t b[MCC_MAX_FRAME];
  pushAll(b, mccEncodeContact(MCC_PUSH_NEW_ADVERT, m, b));
}

// As stock: pushed live to connected apps only (they count repeats from it),
// never queued, so it cannot push messages out of the sync queue.
void Companion::onRxRaw(float snr, float rssi, const uint8_t* raw, int len) {
  if (len <= 0 || (size_t)len + 3 > MCC_MAX_FRAME || !(bleConnected() || usbConnected())) return;
  uint8_t b[MCC_MAX_FRAME];
  b[0] = MCC_PUSH_LOG_RX_DATA;
  b[1] = (uint8_t)(int8_t)(snr * 4);
  b[2] = (uint8_t)(int8_t)rssi;
  memcpy(b + 3, raw, (size_t)len);
  pushAll(b, (size_t)len + 3);
}

void Companion::onPathUpdated(const ContactInfo& c) { pushKey(MCC_PUSH_PATH_UPDATED, c.id.pub_key); }

void Companion::onContactDeleted(const uint8_t* pub_key) { pushKey(MCC_PUSH_CONTACT_DELETED, pub_key); }

void Companion::onLoginResult(const uint8_t* pub_key, bool ok, const uint8_t* resp, uint8_t len) {
  uint8_t b[16];
  size_t i = 0;
  if (ok && resp && len >= 13 && resp[4] == 0 /* RESP_SERVER_LOGIN_OK */) {
    b[i++] = MCC_PUSH_LOGIN_SUCCESS;
    b[i++] = resp[6];  // is_admin / permissions
    memcpy(b + i, pub_key, 6);
    i += 6;
    memcpy(b + i, resp, 4);  // server timestamp as the tag
    i += 4;
    b[i++] = resp[7];   // ACL permissions
    b[i++] = resp[12];  // firmware version level
  } else if (ok) {
    b[i++] = MCC_PUSH_LOGIN_SUCCESS;
    b[i++] = 0;
    memcpy(b + i, pub_key, 6);
    i += 6;
  } else {
    b[i++] = MCC_PUSH_LOGIN_FAIL;
    b[i++] = 0;
    memcpy(b + i, pub_key, 6);
    i += 6;
  }
  pushAll(b, i);
}

// --- Commands -------------------------------------------------------------------

void Companion::sendSelfInfo() {
  McRadioParams rp;
  mesh_->radioParams(rp);
  int32_t lat = 0, lon = 0;
  mesh_->selfPosition(lat, lon);
  char name[32];
  mesh_->nodeName(name, sizeof name);
  MccSelfInfo s{};
  s.adv_type = ADV_TYPE_CHAT;
  s.tx_power = rp.tx_power;
  s.max_tx_power = mesh_->txStage().chip_max;
  s.pub_key = mesh_->identity().pub_key;
  s.lat = lat;
  s.lon = lon;
  s.advert_loc_policy = mesh_->shareLocation() ? 1 : 0;
  McMeshOpts mo;
  mesh_->meshOpts(mo);
  s.multi_acks = mo.multi_acks;
  s.telemetry = (uint8_t)((mo.telem_env << 4) | (mo.telem_loc << 2) | mo.telem_base);
  s.manual_add = mo.manual_add;
  s.freq_khz = (uint32_t)(rp.freq * 1000.0f + 0.5f);
  s.bw_hz = (uint32_t)(rp.bw * 1000.0f + 0.5f);
  s.sf = rp.sf;
  s.cr = rp.cr;
  s.name = name;
  reply(out_, mccEncodeSelfInfo(s, out_));
}

void Companion::cmdSendTxt(const uint8_t* f, size_t len) {
  MccTxtCmd c;
  if (!mccParseTxtCmd(f, len, c)) return replyErr(MCC_ERR_ILLEGAL_ARG);
  char text[MAX_TEXT_LEN + 1];
  const size_t n = c.text_len < MAX_TEXT_LEN ? c.text_len : MAX_TEXT_LEN;
  memcpy(text, c.text, n);
  text[n] = '\0';
  ContactInfo contact;
  if (!mesh_->contactByPrefix(c.prefix6, contact)) return replyErr(MCC_ERR_NOT_FOUND);

  uint8_t* o = out_;
  o[0] = MCC_RESP_SENT;
  if (c.txt_type == TXT_TYPE_CLI_DATA) {
    // Servers answer CLI data with a reply, not an ACK.
    if (!mesh_->sendCli(c.prefix6, text)) return replyErr(MCC_ERR_TABLE_FULL);
    o[1] = 0;
    putU32(o + 2, 0);
    putU32(o + 6, 10000);
    return reply(o, 10);
  }
  if (c.txt_type != TXT_TYPE_PLAIN) return replyErr(MCC_ERR_UNSUPPORTED);

  // McStore retries on its own; the phone's retry of the same message gets
  // the first send's answer instead of a second copy on air.
  const uint32_t hash = mccTextHash(text, n);
  const uint32_t now = millis();
  const MccSendTable::Entry* e = sends_.findRetry(c.prefix6, c.ts, hash, now);
  McAck st = McAck::None;
  if (e && mesh_->msgAck(e->store_seq, st) && st != McAck::Failed) {
    o[1] = e->flood ? 1 : 0;
    putU32(o + 2, e->phone_ack);
    putU32(o + 6, e->timeout_ms);
    reply(o, 10);
    if (st == McAck::Acked) {
      uint8_t b[9];
      b[0] = MCC_PUSH_SEND_CONFIRMED;
      putU32(b + 1, e->phone_ack);
      putU32(b + 5, now - e->sent_ms);
      reply(b, sizeof b);
    }
    return;
  }
  McSendInfo info{};
  if (!mesh_->sendDirectText(c.prefix6, text, &info)) return replyErr(MCC_ERR_TABLE_FULL);
  sends_.add(c.prefix6, c.ts, hash, info.seq, info.expected_ack, info.timeout_ms, info.flood, now);
  o[1] = info.flood ? 1 : 0;
  putU32(o + 2, info.expected_ack);
  putU32(o + 6, info.timeout_ms);
  reply(o, 10);
}

void Companion::cmdSendChannelTxt(const uint8_t* f, size_t len) {
  MccChanCmd c;
  if (!mccParseChanCmd(f, len, c)) return replyErr(MCC_ERR_ILLEGAL_ARG);
  if (c.txt_type != TXT_TYPE_PLAIN) return replyErr(MCC_ERR_UNSUPPORTED);
  if (c.idx >= kPhoneChannels) return replyErr(MCC_ERR_NOT_FOUND);
  char text[MCC_MAX_FRAME];
  const size_t n = c.text_len < sizeof text - 1 ? c.text_len : sizeof text - 1;
  memcpy(text, c.text, n);
  text[n] = '\0';
  if (!mesh_->sendChannelText(c.idx, text)) return replyErr(MCC_ERR_NOT_FOUND);
  replyOk();
}

void Companion::cmdAddUpdateContact(const uint8_t* f, size_t len) {
  MccContact m;
  if (!mccDecodeContact(f, len, mesh_->rtcNow(), m)) return replyErr(MCC_ERR_ILLEGAL_ARG);
  ContactInfo c;
  c.id = mesh::Identity(m.pub_key);
  memcpy(c.name, m.name, sizeof c.name);
  c.type = m.type;
  c.flags = m.flags;
  c.out_path_len = m.out_path_len;
  c.shared_secret_valid = false;
  memcpy(c.out_path, m.out_path, sizeof c.out_path);
  c.last_advert_timestamp = m.last_advert;
  c.lastmod = m.lastmod;
  c.gps_lat = m.lat;
  c.gps_lon = m.lon;
  c.sync_since = 0;
  if (!mesh_->addOrUpdateContact(c)) return replyErr(MCC_ERR_TABLE_FULL);
  replyOk();
}

void Companion::cmdSetChannel(const uint8_t* f, size_t len) {
  if (len >= 2 + 32 + 32) return replyErr(MCC_ERR_UNSUPPORTED);  // 256-bit secret
  if (len < 2 + 32 + 16) return replyErr(MCC_ERR_ILLEGAL_ARG);
  const uint8_t idx = f[1];
  if (idx >= kPhoneChannels) return replyErr(MCC_ERR_NOT_FOUND);
  char name[32];
  memcpy(name, f + 2, 32);
  name[31] = '\0';
  if (!mesh_->setChannelSecret(idx, name, f + 34)) return replyErr(MCC_ERR_NOT_FOUND);
  replyOk();
}

void Companion::streamContacts() {
  if (!stream_to_) return;
  if (!stream_to_->isEnabled() || !stream_to_->isConnected()) {
    stream_to_ = nullptr;
    return;
  }
  if (stream_to_->isWriteBusy()) return;
  ContactInfo c;
  const int count = mesh_->contactCount();
  while (stream_idx_ < count) {
    if (!mesh_->contactAt(stream_idx_++, c) || c.lastmod <= stream_since_) continue;
    MccContact m;
    toMcc(c, m);
    stream_to_->writeFrame(out_, mccEncodeContact(MCC_RESP_CONTACT, m, out_));
    if (c.lastmod > stream_newest_) stream_newest_ = c.lastmod;
    return;
  }
  out_[0] = MCC_RESP_END_OF_CONTACTS;
  putU32(out_ + 1, stream_newest_);
  stream_to_->writeFrame(out_, 5);
  stream_to_ = nullptr;
}

void Companion::handle(BaseSerialInterface* from, const uint8_t* f, size_t len) {
  cur_ = from;
  uint8_t* o = out_;
  switch (f[0]) {
    case MCC_CMD_APP_START:
      if (len < 8) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return sendSelfInfo();

    case MCC_CMD_DEVICE_QUERY: {
      if (len < 2) return replyErr(MCC_ERR_ILLEGAL_ARG);
      app_ver_ = f[1];
      MccDeviceInfo d{};
      d.ver_code = kFirmwareVerCode;
      d.max_contacts = MAX_CONTACTS;
      d.max_channels = kPhoneChannels;
      d.ble_pin = pin_;
      d.build_date = __DATE__;
      d.manufacturer = mcBoardName();
      d.version = APP_VERSION;
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      d.client_repeat = mo.client_repeat ? 1 : 0;
      d.path_hash_mode = mo.path_hash_mode;
      return reply(o, mccEncodeDeviceInfo(d, o));
    }

    case MCC_CMD_SEND_TXT_MSG:
      return cmdSendTxt(f, len);

    case MCC_CMD_SEND_CHANNEL_TXT_MSG:
      return cmdSendChannelTxt(f, len);

    case MCC_CMD_GET_CONTACTS:
      if (stream_to_) return replyErr(MCC_ERR_BAD_STATE);
      stream_since_ = len >= 5 ? getU32(f + 1) : 0;
      stream_idx_ = 0;
      stream_newest_ = 0;
      stream_to_ = from;
      o[0] = MCC_RESP_CONTACTS_START;
      putU32(o + 1, (uint32_t)mesh_->contactCount());
      return reply(o, 5);

    case MCC_CMD_GET_DEVICE_TIME:
      o[0] = MCC_RESP_CURR_TIME;
      putU32(o + 1, mesh_->rtcNow());
      return reply(o, 5);

    case MCC_CMD_SET_DEVICE_TIME:
      if (len < 5) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->setRtcTime(getU32(f + 1)) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);

    case MCC_CMD_SEND_SELF_ADVERT:
      return mesh_->sendAdvert(len >= 2 && f[1] == 1) ? replyOk() : replyErr(MCC_ERR_TABLE_FULL);

    case MCC_CMD_SET_ADVERT_NAME: {
      char name[32];
      size_t n = len - 1 < sizeof name - 1 ? len - 1 : sizeof name - 1;
      memcpy(name, f + 1, n);
      name[n] = '\0';
      return mesh_->setNodeName(name) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_ADD_UPDATE_CONTACT:
      return cmdAddUpdateContact(f, len);

    case MCC_CMD_SYNC_NEXT_MESSAGE: {
      const size_t n = queue_ ? queue_->pop(o) : 0;
      if (n) return reply(o, n);
      o[0] = MCC_RESP_NO_MORE_MESSAGES;
      return reply(o, 1);
    }

    case MCC_CMD_SET_RADIO_PARAMS: {
      if (len < 11) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McRadioParams p;
      mesh_->radioParams(p);
      p.freq = getU32(f + 1) / 1000.0f;
      p.bw = getU32(f + 5) / 1000.0f;
      p.sf = f[9];
      p.cr = f[10];
      // As stock: an app that sends no repeat byte turns repeat off.
      const bool repeat = len > 11 && f[11] != 0;
      if (repeat && !mcRepeatFreqAllowed(getU32(f + 1))) return replyErr(MCC_ERR_ILLEGAL_ARG);
      if (!mesh_->setRadio(p)) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      if (mo.client_repeat != repeat) {
        mo.client_repeat = repeat;
        mesh_->setMeshOptsRaw(mo);
      }
      return replyOk();
    }

    case MCC_CMD_SET_RADIO_TX_POWER: {
      if (len < 2) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McRadioParams p;
      mesh_->radioParams(p);
      p.tx_power = (int8_t)f[1];
      if (p.tx_power > mesh_->txStage().chip_max) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->setRadio(p) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_RESET_PATH:
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->resetPath(f + 1) ? replyOk() : replyErr(MCC_ERR_NOT_FOUND);

    case MCC_CMD_SET_ADVERT_LATLON: {
      if (len < 9) return replyErr(MCC_ERR_ILLEGAL_ARG);
      const int32_t lat = (int32_t)getU32(f + 1), lon = (int32_t)getU32(f + 5);
      if (lat < -90000000 || lat > 90000000 || lon < -180000000 || lon > 180000000)
        return replyErr(MCC_ERR_ILLEGAL_ARG);
      // Saved as the manual position; a GPS fix takes precedence over it.
      return mesh_->setManualPosition(lat, lon) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_REMOVE_CONTACT:
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->deleteContact(f + 1) ? replyOk() : replyErr(MCC_ERR_NOT_FOUND);

    case MCC_CMD_SHARE_CONTACT:
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->shareContact(f + 1) ? replyOk() : replyErr(MCC_ERR_NOT_FOUND);

    case MCC_CMD_EXPORT_CONTACT: {
      o[0] = MCC_RESP_EXPORT_CONTACT;
      const size_t n = mesh_->exportContact(len < 1 + MCC_PUB_KEY ? nullptr : f + 1, o + 1);
      return n ? reply(o, n + 1) : replyErr(MCC_ERR_NOT_FOUND);
    }

    case MCC_CMD_IMPORT_CONTACT:
      if (len < 2) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->importContact(f + 1, len - 1) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);

    case MCC_CMD_REBOOT:
      if (len < 7 || memcmp(f + 1, "reboot", 6) != 0) return replyErr(MCC_ERR_ILLEGAL_ARG);
      mesh_->saveNow();
      delay(100);
      ESP.restart();
      return;

    case MCC_CMD_GET_BATT_AND_STORAGE: {
      const float v = batteryReadVoltage();
      const uint16_t mv = v > 0 ? (uint16_t)(v * 1000.0f) : 0;
      o[0] = MCC_RESP_BATT_AND_STORAGE;
      memcpy(o + 1, &mv, 2);
      putU32(o + 3, (uint32_t)(LittleFS.usedBytes() / 1024));
      putU32(o + 7, (uint32_t)(LittleFS.totalBytes() / 1024));
      return reply(o, 11);
    }

    case MCC_CMD_EXPORT_PRIVATE_KEY:
    case MCC_CMD_IMPORT_PRIVATE_KEY:
      o[0] = MCC_RESP_DISABLED;
      return reply(o, 1);

    case MCC_CMD_SEND_LOGIN: {
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      char pw[16];
      size_t n = len - 1 - MCC_PUB_KEY;
      if (n > sizeof pw - 1) n = sizeof pw - 1;
      memcpy(pw, f + 1 + MCC_PUB_KEY, n);
      pw[n] = '\0';
      uint32_t timeout = 0;
      if (!mesh_->login(f + 1, pw, &timeout)) return replyErr(MCC_ERR_NOT_FOUND);
      o[0] = MCC_RESP_SENT;
      o[1] = 0;
      memcpy(o + 2, f + 1, 4);  // stock tags a login with the key's first bytes
      putU32(o + 6, timeout);
      return reply(o, 10);
    }

    case MCC_CMD_HAS_CONNECTION:
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return mesh_->hasConnection(f + 1) ? replyOk() : replyErr(MCC_ERR_NOT_FOUND);

    case MCC_CMD_LOGOUT:
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      mesh_->logout(f + 1);
      return replyOk();

    case MCC_CMD_GET_CONTACT_BY_KEY: {
      if (len < 1 + MCC_PUB_KEY) return replyErr(MCC_ERR_ILLEGAL_ARG);
      ContactInfo c;
      if (!mesh_->contactByKey(f + 1, c)) return replyErr(MCC_ERR_NOT_FOUND);
      MccContact m;
      toMcc(c, m);
      return reply(o, mccEncodeContact(MCC_RESP_CONTACT, m, o));
    }

    case MCC_CMD_GET_CHANNEL: {
      if (len < 2) return replyErr(MCC_ERR_ILLEGAL_ARG);
      const uint8_t idx = f[1];
      if (idx >= kPhoneChannels) return replyErr(MCC_ERR_NOT_FOUND);
      memset(o, 0, 2 + 32 + 16);
      o[0] = MCC_RESP_CHANNEL_INFO;
      o[1] = idx;
      ChannelDetails ch;
      if (mesh_->channelAt(idx, ch)) {
        strncpy((char*)o + 2, ch.name, 31);
        memcpy(o + 34, ch.channel.secret, 16);
      }
      return reply(o, 2 + 32 + 16);
    }

    case MCC_CMD_SET_CHANNEL:
      return cmdSetChannel(f, len);

    case MCC_CMD_SET_DEVICE_PIN:
      if (len < 5) return replyErr(MCC_ERR_ILLEGAL_ARG);
      return setPin(getU32(f + 1)) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);

    case MCC_CMD_SET_OTHER_PARAMS: {
      if (len < 2) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      mo.manual_add = f[1] & 1;
      if (len >= 3) {
        mo.telem_base = f[2] & 0x03;
        mo.telem_loc = (f[2] >> 2) & 0x03;
        mo.telem_env = (f[2] >> 4) & 0x03;
      }
      if (len >= 5) mo.multi_acks = f[4] > kMcMultiAcksMax ? kMcMultiAcksMax : f[4];
      if (!mesh_->setMeshOptsRaw(mo)) return replyErr(MCC_ERR_ILLEGAL_ARG);
      if (len >= 4) mesh_->setShareLocation(f[3] != 0);
      return replyOk();
    }

    case MCC_CMD_SET_TUNING_PARAMS: {
      if (len < 9) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      mo.rx_delay_base = getU32(f + 1) / 1000.0f;
      mo.airtime_factor = getU32(f + 5) / 1000.0f;
      return mesh_->setMeshOptsRaw(mo) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_SET_FLOOD_SCOPE:
      if (len < 2 || f[1] != 0) return replyErr(MCC_ERR_UNSUPPORTED);
      mesh_->setSendScope(len >= 18 ? f + 2 : nullptr);
      return replyOk();

    case MCC_CMD_SET_AUTOADD_CONFIG: {
      if (len < 2) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      mo.autoadd_config = f[1] & 0x1F;
      if (len >= 3) mo.autoadd_max_hops = f[2] > kMcAutoAddHopsMax ? kMcAutoAddHopsMax : f[2];
      return mesh_->setMeshOptsRaw(mo) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_GET_AUTOADD_CONFIG: {
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      o[0] = MCC_RESP_AUTOADD_CONFIG;
      o[1] = mo.autoadd_config;
      o[2] = mo.autoadd_max_hops;
      return reply(o, 3);
    }

    case MCC_CMD_GET_ALLOWED_REPEAT_FREQ: {
      size_t i = 0;
      o[i++] = MCC_RESP_ALLOWED_REPEAT_FREQ;
      for (int k = 0; k < kMcRepeatFreqCount && i + 8 <= MCC_MAX_FRAME; k++) {
        putU32(o + i, kMcRepeatFreqs[k].lo_khz);
        putU32(o + i + 4, kMcRepeatFreqs[k].hi_khz);
        i += 8;
      }
      return reply(o, i);
    }

    case MCC_CMD_SET_PATH_HASH_MODE: {
      if (len < 3 || f[1] != 0 || f[2] > kMcPathHashModeMax) return replyErr(MCC_ERR_ILLEGAL_ARG);
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      mo.path_hash_mode = f[2];
      return mesh_->setMeshOptsRaw(mo) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_SET_DEFAULT_FLOOD_SCOPE: {
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      if (len >= 1 + 31 + 16) {
        const void* nul = memchr(f + 1, 0, 31);
        const size_t n = nul ? (const uint8_t*)nul - (f + 1) : 31;
        if (n == 0 || n > kMcScopeNameMax) return replyErr(MCC_ERR_ILLEGAL_ARG);
        memset(mo.scope_name, 0, sizeof mo.scope_name);
        memcpy(mo.scope_name, f + 1, n);
        memcpy(mo.scope_key, f + 32, 16);
      } else {
        memset(mo.scope_name, 0, sizeof mo.scope_name);
        memset(mo.scope_key, 0, sizeof mo.scope_key);
      }
      return mesh_->setMeshOptsRaw(mo) ? replyOk() : replyErr(MCC_ERR_ILLEGAL_ARG);
    }

    case MCC_CMD_GET_DEFAULT_FLOOD_SCOPE: {
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      o[0] = MCC_RESP_DEFAULT_FLOOD_SCOPE;
      if (!mo.scope_name[0]) return reply(o, 1);
      memcpy(o + 1, mo.scope_name, 31);
      memcpy(o + 32, mo.scope_key, 16);
      return reply(o, 48);
    }

    case MCC_CMD_GET_CUSTOM_VARS:
      // The app takes a "gps" here to mean the device has a receiver.
      o[0] = MCC_RESP_CUSTOM_VARS;
#if HAS_GPS
      memcpy(o + 1, mesh_->gpsEnabled() ? "gps:1" : "gps:0", 5);
      return reply(o, 6);
#else
      return reply(o, 1);
#endif

    case MCC_CMD_SET_CUSTOM_VAR: {
#if HAS_GPS && !HAS_SYSTEM_SETTINGS
      const int on = mccGpsVar(f + 1, len - 1);
      if (on < 0 || !mesh_->setGpsEnabled(on)) return replyErr(MCC_ERR_ILLEGAL_ARG);
      gpsSetEnabled(on);
      if (!on) mesh_->setSelfPosition(0, 0);
      return replyOk();
#else
      return replyErr(MCC_ERR_ILLEGAL_ARG);
#endif
    }

    case MCC_CMD_GET_TUNING_PARAMS:
    {
      McMeshOpts mo;
      mesh_->meshOpts(mo);
      o[0] = MCC_RESP_TUNING_PARAMS;
      putU32(o + 1, (uint32_t)(mo.rx_delay_base * 1000.0f + 0.5f));
      putU32(o + 5, (uint32_t)(mo.airtime_factor * 1000.0f + 0.5f));
      return reply(o, 9);
    }

    default:
      return replyErr(MCC_ERR_UNSUPPORTED);
  }
}

}  // namespace

void mcCompanionBegin(McMesh& mesh) {
  if (s_begun) return;
  s_begun = true;
  s_comp.begin(mesh);
}

void mcCompanionLoop() {
  if (s_begun) s_comp.loop();
}

bool mcCompanionBleOn() { return s_begun && s_comp.bleOn(); }
bool mcCompanionSetBle(bool on) { return s_begun && s_comp.setBle(on); }
bool mcCompanionUsbOn() { return s_begun && s_comp.usbOn(); }
void mcCompanionSetUsb(bool on) {
  if (s_begun) s_comp.setUsb(on);
}
uint32_t mcCompanionPin() { return s_begun ? s_comp.pin() : 0; }
bool mcCompanionSetPin(uint32_t pin) { return s_begun && s_comp.setPin(pin); }
bool mcCompanionBleConnected() { return s_begun && s_comp.bleConnected(); }
bool mcCompanionUsbConnected() { return s_begun && s_comp.usbConnected(); }
bool mcCompanionUsbActive() { return s_begun && s_comp.usbOn(); }
