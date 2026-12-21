// SPDX-License-Identifier: GPL-3.0-or-later
// Timeout formulas, begin() order and the login handling follow wadamesh
// src/MyMesh.cpp (GPL-3.0, ALLFATHER-BV/wadamesh).
#include "mc_mesh.h"

#include <esp_heap_caps.h>
#include <new>
#include <string.h>

#include "mc/mc_channel_util.h"
#include "mc/mc_contact_util.h"
#include "mc/mc_events.h"
#include "mc_target.h"

static constexpr uint32_t kSendTimeoutBaseMs = 500;
static constexpr float kFloodSendTimeoutFactor = 16.0f;
static constexpr float kDirectSendPerHopFactor = 6.0f;
static constexpr uint32_t kDirectSendPerHopExtraMs = 250;
static constexpr uint32_t kContactsSaveDelayMs = 5000;   // wadamesh LAZY_CONTACTS_WRITE_DELAY
// A busy history is tens of KB; writing it more often blocks the loop and wears flash.
static constexpr uint32_t kHistorySaveEveryMs = 60000;
static constexpr uint16_t kRoomKeepAliveSecs = 128;      // wadamesh ROOM_KEEPALIVE_SECS
static constexpr uint32_t kResendAfterFailMs = 1000;
// How long a login or server request waits for its answer: the send's own
// estimate plus slack, within these bounds.
static constexpr uint32_t kServerReplySlackMs = 3000;
static constexpr uint32_t kServerReplyMinMs = 10000;
static constexpr uint32_t kServerReplyMaxMs = 60000;
static_assert(MC_TYPE_CHAT == ADV_TYPE_CHAT && MC_TYPE_REPEATER == ADV_TYPE_REPEATER &&
                  MC_TYPE_ROOM == ADV_TYPE_ROOM && MC_TYPE_SENSOR == ADV_TYPE_SENSOR,
              "mc_contact_util types drifted from meshcomod");
static_assert(MC_OUT_PATH_UNKNOWN == OUT_PATH_UNKNOWN, "OUT_PATH_UNKNOWN drifted");
static const char* kHistoryFile = "/cmc/history.bin";

static uint32_t nowMs() { return millis(); }

McThreadKey McMesh::dmKey(const uint8_t* pub_key) {
  McThreadKey k{};
  k.is_channel = false;
  memcpy(k.pub_prefix, pub_key, 6);
  return k;
}

McThreadKey McMesh::channelKey(uint8_t idx) {
  McThreadKey k{};
  k.is_channel = true;
  k.channel_idx = idx;
  return k;
}

static void post(McEvt type, const McThreadKey& key, uint32_t seq = 0, int32_t arg = 0) {
  McEvent ev{type, key, seq, arg};
  mcPostEvent(ev);
}

static void post(McEvt type, int32_t arg = 0) { post(type, McThreadKey{}, 0, arg); }

static uint32_t serverReplyWaitMs(uint32_t est_timeout) {
  uint32_t w = est_timeout + kServerReplySlackMs;
  if (w < kServerReplyMinMs) w = kServerReplyMinMs;
  if (w > kServerReplyMaxMs) w = kServerReplyMaxMs;
  return w;
}

McMesh::McMesh(mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng,
               mesh::RTCClock& rtc, mesh::PacketManager& mgr, mesh::MeshTables& tables)
    : BaseChatMesh(radio, ms, rng, rtc, mgr, tables) {
  mu_ = xSemaphoreCreateRecursiveMutex();
}

void McMesh::begin() {
  Lock lock(mu_);
  ds_.begin();
  BaseChatMesh::begin();

  if (!ds_.loadIdentity(self_id)) {
    self_id = mcNewIdentity();
    // 0x00 and 0xFF are reserved path hashes.
    for (int i = 0; i < 10 && (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF); i++)
      self_id = mcNewIdentity();
    ds_.saveIdentity(self_id);
  }

  char default_name[12];
  snprintf(default_name, sizeof default_name, "%02X%02X%02X%02X", self_id.pub_key[0],
           self_id.pub_key[1], self_id.pub_key[2], self_id.pub_key[3]);
  mcPrefsLoad(prefs_, default_name);
  prefs_loaded_ = true;

  resetContacts();
  ds_.loadContacts(*this);
  if (!ds_.loadChannels(*this)) {
    addChannel("Public", MC_PUBLIC_PSK);
    ds_.saveChannels(*this);
  }

  if (!blobs_) {
    blobs_ = (AdvertBlob*)heap_caps_calloc(kAdvertBlobs, sizeof(AdvertBlob), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  history_buf_ = (uint8_t*)heap_caps_malloc(McStore::kMaxBlob, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (history_buf_) {
    size_t n = ds_.readFile(kHistoryFile, history_buf_, McStore::kMaxBlob);
    if (n > 0 && !store_.deserialize(history_buf_, n)) Serial.println("MC: history unreadable, starting empty");
  }

  applyRadio();
}

void McMesh::applyRadio() {
  radio_driver.radioAcquire();
  radio_driver.setParams(prefs_.freq, prefs_.bw, prefs_.sf, prefs_.cr);
  radio_driver.radioRelease();
  radio_driver.setTxPower(prefs_.tx_power);
#ifdef SX126X_RX_BOOSTED_GAIN
  radio_driver.setRxBoostedGainMode(SX126X_RX_BOOSTED_GAIN != 0);
#endif
}

void McMesh::loop() {
  Lock lock(mu_);
  BaseChatMesh::loop();
  resendDue();
  expireServerWaits();

  uint32_t now = nowMs();
  if (contacts_save_at_ && (int32_t)(now - contacts_save_at_) >= 0) {
    contacts_save_at_ = 0;
    ds_.saveContacts(*this);
  }
  if (now - history_saved_at_ >= kHistorySaveEveryMs) saveHistory(false);
}

void McMesh::saveHistory(bool force) {
  history_saved_at_ = nowMs();
  if (!history_buf_ || !ds_.mounted() || (!force && !store_.dirty())) return;
  size_t n = store_.serialize(history_buf_, McStore::kMaxBlob);
  if (n) ds_.writeFileAtomic(kHistoryFile, history_buf_, n);
}

void McMesh::saveNow() {
  Lock lock(mu_);
  if (contacts_save_at_) {
    contacts_save_at_ = 0;
    ds_.saveContacts(*this);
  }
  saveHistory(false);
}

// --- DM retries ---------------------------------------------------------

void McMesh::resendDue() {
  McDue due[8];
  int failed = 0;
  int n = store_.tick(nowMs(), due, 8, &failed);
  for (int i = 0; i < n; i++) {
    const McThreadKey& key = due[i].key;
    McMsg m{};
    bool found = false;
    for (int j = store_.count(key) - 1; j >= 0 && !found; j--) {
      const McMsg* p = store_.at(key, j);
      if (p && p->seq == due[i].seq) {
        m = *p;
        found = true;
      }
    }
    if (!found) continue;
    ContactInfo* c = lookupContactByPubKey(key.pub_prefix, 6);
    if (!c) {
      // Contact gone: the next tick marks it Failed.
      store_.rearm(m.seq, McStore::kMaxAttempts - 1, m.expected_ack, nowMs());
      continue;
    }
    uint8_t next = due[i].attempt + 1;
    if (next == McStore::kMaxAttempts - 1 && c->out_path_len != OUT_PATH_UNKNOWN) {
      // Last try floods, in case the direct path broke.
      resetPathTo(*c);
      contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
      post(McEvt::PathChanged, key);
    }
    uint32_t ack = 0, timeout = 0;
    int r = sendMessage(*c, m.ts, next, m.text, ack, timeout);
    if (r == MSG_SEND_FAILED) {
      store_.rearm(m.seq, next, m.expected_ack, nowMs() + kResendAfterFailMs);
    } else {
      store_.rearm(m.seq, next, ack, nowMs() + timeout);
    }
    post(McEvt::AckChanged, key, m.seq, 0);
  }
  if (failed) post(McEvt::AckChanged, McThreadKey{}, 0, 0);
}

// --- Sending --------------------------------------------------------------

size_t McMesh::channelTextCap() {
  Lock lock(mu_);
  return mcChannelTextCap(strlen(prefs_.node_name));
}

void McMesh::nodeName(char* out, size_t cap) {
  Lock lock(mu_);
  snprintf(out, cap, "%s", prefs_.node_name);
}

bool McMesh::sendChannelText(uint8_t ch_idx, const char* text) {
  Lock lock(mu_);
  ChannelDetails ch;
  if (!channelAt(ch_idx, ch) || !text || !*text) return false;
  size_t len = mcUtf8Cap(text, mcChannelTextCap(strlen(prefs_.node_name)));
  uint32_t ts = getRTCClock()->getCurrentTimeUnique();
  if (!sendGroupMessage(ts, ch.channel, prefs_.node_name, text, (int)len)) return false;

  McMsg m{};
  m.ts = ts;
  m.outgoing = true;
  m.ack = McAck::None;
  snprintf(m.sender, sizeof m.sender, "%s", prefs_.node_name);
  memcpy(m.text, text, len);
  m.text[len] = '\0';
  McThreadKey key = channelKey(ch_idx);
  uint32_t seq = store_.add(key, m);
  store_.markRead(key);
  post(McEvt::MsgAdded, key, seq);
  return true;
}

bool McMesh::sendDirectText(const uint8_t pub_prefix[6], const char* text, McSendInfo* info) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c || !text || !*text) return false;

  McMsg m{};
  m.ts = getRTCClock()->getCurrentTimeUnique();
  m.outgoing = true;
  snprintf(m.sender, sizeof m.sender, "%s", prefs_.node_name);
  size_t len = mcUtf8Cap(text, MAX_TEXT_LEN);
  memcpy(m.text, text, len);
  m.text[len] = '\0';

  uint32_t ack = 0, timeout = 0;
  const int r = sendMessage(*c, m.ts, 0, m.text, ack, timeout);
  if (r == MSG_SEND_FAILED) return false;
  m.ack = McAck::Pending;
  m.expected_ack = ack;
  McThreadKey key = dmKey(c->id.pub_key);
  uint32_t seq = store_.add(key, m);
  store_.setDeadline(seq, nowMs() + timeout);
  store_.markRead(key);
  post(McEvt::MsgAdded, key, seq);
  if (info) {
    info->seq = seq;
    info->expected_ack = ack;
    info->timeout_ms = timeout;
    info->flood = r == MSG_SEND_SENT_FLOOD;
  }
  return true;
}

bool McMesh::sendAdvert(bool flood) {
  Lock lock(mu_);
  // As companion_radio does with advert_loc_policy: the position only when
  // sharing is on, and only once there is one to share.
  const bool with_loc = prefs_.share_loc && (self_lat_ != 0 || self_lon_ != 0);
  mesh::Packet* pkt = with_loc ? createSelfAdvert(prefs_.node_name, self_lat_ / 1e6, self_lon_ / 1e6)
                               : createSelfAdvert(prefs_.node_name);
  if (!pkt) return false;
  if (flood) {
    sendFlood(pkt);
  } else {
    sendZeroHop(pkt);
  }
  return true;
}

void McMesh::setSelfPosition(int32_t lat_e6, int32_t lon_e6) {
  Lock lock(mu_);
  self_lat_ = lat_e6;
  self_lon_ = lon_e6;
}

bool McMesh::selfPosition(int32_t& lat_e6, int32_t& lon_e6) {
  Lock lock(mu_);
  lat_e6 = self_lat_;
  lon_e6 = self_lon_;
  return self_lat_ != 0 || self_lon_ != 0;
}

bool McMesh::shareLocation() {
  Lock lock(mu_);
  return prefs_.share_loc;
}

bool McMesh::setShareLocation(bool on) {
  Lock lock(mu_);
  prefs_.share_loc = on;
  // Before begin() prefs_ holds no settings, and saving it would wipe them.
  return prefs_loaded_ && mcPrefsSave(prefs_);
}

bool McMesh::gpsEnabled() {
  Lock lock(mu_);
  return prefs_.gps_on;
}

bool McMesh::setGpsEnabled(bool on) {
  Lock lock(mu_);
  prefs_.gps_on = on;
  return prefs_loaded_ && mcPrefsSave(prefs_);
}

void McMesh::radioParams(McRadioParams& out) {
  Lock lock(mu_);
  out.freq = prefs_.freq;
  out.bw = prefs_.bw;
  out.sf = prefs_.sf;
  out.cr = prefs_.cr;
  out.tx_power = prefs_.tx_power;
}

bool McMesh::setRadio(const McRadioParams& p) {
  if (!mcRadioValid(p)) return false;
  Lock lock(mu_);
  if (!prefs_loaded_) return false;
  prefs_.freq = p.freq;
  prefs_.bw = p.bw;
  prefs_.sf = p.sf;
  prefs_.cr = p.cr;
  prefs_.tx_power = p.tx_power;
  bool saved = mcPrefsSave(prefs_);
  applyRadio();
  Serial.printf("MC: radio set %.3f MHz bw %.2f sf %u cr %u %d dBm\n", (double)p.freq,
                (double)p.bw, (unsigned)p.sf, (unsigned)p.cr, (int)p.tx_power);
  post(McEvt::RadioStatus, 1);
  return saved;
}

bool McMesh::setNodeName(const char* name) {
  if (!name) return false;
  while (*name == ' ') name++;
  size_t n = strlen(name);
  while (n && name[n - 1] == ' ') n--;
  if (n == 0 || n >= sizeof prefs_.node_name) return false;
  Lock lock(mu_);
  if (!prefs_loaded_) return false;
  memcpy(prefs_.node_name, name, n);
  prefs_.node_name[n] = '\0';
  return mcPrefsSave(prefs_);
}

size_t McMesh::exportIdentity(uint8_t* out, size_t cap) {
  Lock lock(mu_);
  mesh::LocalIdentity id = self_id;
  return id.writeTo(out, cap);
}

bool McMesh::importIdentity(const uint8_t* key, size_t len) {
  if (!key || (len != PRV_KEY_SIZE && len != PRV_KEY_SIZE + PUB_KEY_SIZE)) return false;
  // The public key is derived from the private one rather than trusted from
  // the file, so a mismatched pair cannot become our identity.
  mesh::LocalIdentity id;
  id.readFrom(key, PRV_KEY_SIZE);
  // 0x00 and 0xFF are reserved path hashes; begin() never picks them either.
  if (id.pub_key[0] == 0x00 || id.pub_key[0] == 0xFF) return false;
  Lock lock(mu_);
  return ds_.saveIdentity(id);
}

void McMesh::factoryErase() {
  Lock lock(mu_);
  prefs_loaded_ = false;
  contacts_save_at_ = 0;
  if (history_buf_) {
    heap_caps_free(history_buf_);
    history_buf_ = nullptr;
  }
  ds_.eraseAll();
}

bool McMesh::resetPath(const uint8_t pub_prefix[6]) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  resetPathTo(*c);
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::PathChanged, dmKey(c->id.pub_key));
  return true;
}

bool McMesh::login(const uint8_t pub_prefix[6], const char* password, uint32_t* timeout_ms) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  uint32_t timeout = 0;
  if (sendLogin(*c, password ? password : "", timeout) == MSG_SEND_FAILED) return false;
  memcpy(&pending_login_, c->id.pub_key, 4);
  memcpy(pending_login_key_, c->id.pub_key, 6);
  login_deadline_ = nowMs() + serverReplyWaitMs(timeout);
  if (timeout_ms) *timeout_ms = timeout;
  return true;
}

bool McMesh::sendCli(const uint8_t pub_prefix[6], const char* cmd) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c || !cmd || !*cmd) return false;

  McMsg m{};
  m.ts = getRTCClock()->getCurrentTimeUnique();
  m.outgoing = true;
  m.ack = McAck::None;  // servers answer CLI data with a reply, not an ACK
  snprintf(m.sender, sizeof m.sender, "%s", prefs_.node_name);
  size_t len = mcUtf8Cap(cmd, MAX_TEXT_LEN);
  memcpy(m.text, cmd, len);
  m.text[len] = '\0';

  uint32_t est = 0;
  if (sendCommandData(*c, m.ts, 0, TXT_TYPE_CLI_DATA, m.text, est) == MSG_SEND_FAILED) return false;
  McThreadKey key = dmKey(c->id.pub_key);
  uint32_t seq = store_.add(key, m);
  store_.markRead(key);
  post(McEvt::MsgAdded, key, seq);
  return true;
}

bool McMesh::sendRoomPost(const uint8_t pub_prefix[6], const char* text) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c || c->type != ADV_TYPE_ROOM) return false;
  // As companion_radio does: a plain text message, ACKed and retried like a DM.
  return sendDirectText(pub_prefix, text);
}

bool McMesh::startServerRequest(const uint8_t pub_prefix[6], McReq kind, const uint8_t* data, uint8_t len) {
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  uint32_t tag = 0, est = 0;
  const int r = len == 1 ? sendRequest(*c, data[0], tag, est) : sendRequest(*c, data, len, tag, est);
  if (r == MSG_SEND_FAILED) return false;
  req_kind_ = kind;
  req_tag_ = tag;
  memcpy(req_key_, c->id.pub_key, 6);
  req_deadline_ = nowMs() + serverReplyWaitMs(est);
  return true;
}

bool McMesh::requestStatus(const uint8_t pub_prefix[6]) {
  Lock lock(mu_);
  const uint8_t req = MC_REQ_GET_STATUS;
  return startServerRequest(pub_prefix, McReq::Status, &req, 1);
}

bool McMesh::requestNeighbours(const uint8_t pub_prefix[6], uint8_t count, uint8_t prefix_len) {
  Lock lock(mu_);
  uint8_t req[11];
  const uint8_t len = mcBuildNeighboursReq(req, count, 0, prefix_len, getRNG()->nextInt(0, 0x7FFFFFFF));
  return startServerRequest(pub_prefix, McReq::Neighbours, req, len);
}

size_t McMesh::serverReply(const uint8_t pub_prefix[6], McReq kind, uint8_t* out, size_t cap) {
  Lock lock(mu_);
  if (kind != reply_kind_ || memcmp(pub_prefix, reply_key_, 6) != 0 || !out) return 0;
  const size_t n = reply_len_ < cap ? reply_len_ : cap;
  memcpy(out, reply_buf_, n);
  return n;
}

// No answer in time: the UI hears so, and a late one is ignored.
void McMesh::expireServerWaits() {
  const uint32_t now = nowMs();
  if (pending_login_ && (int32_t)(now - login_deadline_) >= 0) {
    pending_login_ = 0;
    post(McEvt::LoginResult, dmKey(pending_login_key_), 0, 0);
    if (sink_) {
      uint8_t key[PUB_KEY_SIZE] = {};
      memcpy(key, pending_login_key_, 6);
      sink_->onLoginResult(key, false, nullptr, 0);
    }
  }
  if (req_kind_ != McReq::None && (int32_t)(now - req_deadline_) >= 0) {
    const McReq kind = req_kind_;
    req_kind_ = McReq::None;
    post(McEvt::ServerReply, dmKey(req_key_), (uint32_t)kind, 0);
  }
}

// --- Contacts and channels --------------------------------------------------

int McMesh::contactCount() {
  Lock lock(mu_);
  return getNumContacts();
}

bool McMesh::contactAt(int idx, ContactInfo& out) {
  Lock lock(mu_);
  return idx >= 0 && getContactByIdx((uint32_t)idx, out);
}

bool McMesh::contactByPrefix(const uint8_t pub_prefix[6], ContactInfo& out) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  out = *c;
  return true;
}

bool McMesh::setFavourite(const uint8_t pub_prefix[6], bool fav) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  const uint8_t flags = fav ? (uint8_t)(c->flags | 0x01) : (uint8_t)(c->flags & ~0x01);
  if (flags == c->flags) return true;
  c->flags = flags;
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::ContactChanged, dmKey(c->id.pub_key));
  return true;
}

bool McMesh::deleteContact(const uint8_t pub_prefix[6]) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  const McThreadKey key = dmKey(c->id.pub_key);
  store_.forgetContact(key.pub_prefix);
  if (!removeContact(*c)) return false;
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::ContactRemoved, key);
  return true;
}

int McMesh::dmThreads(McThreadKey* out, int max_out) {
  Lock lock(mu_);
  return store_.dmThreads(out, max_out);
}

int McMesh::dmUnreadTotal() {
  Lock lock(mu_);
  return store_.unreadDmTotal();
}

uint32_t McMesh::rtcNow() {
  Lock lock(mu_);
  return getRTCClock()->getCurrentTime();
}

bool McMesh::channelAt(int idx, ChannelDetails& out) {
  Lock lock(mu_);
  if (idx < 0 || idx >= MAX_GROUP_CHANNELS || !getChannel(idx, out)) return false;
  return mcIsConfiguredSlot(out.channel.secret, out.name);
}

bool McMesh::setChannel(int idx, const char* name, const char* psk_base64) {
  Lock lock(mu_);
  if (idx < 0 || idx >= MAX_GROUP_CHANNELS) return false;
  const char* nm = name ? name : "";
  const char* psk = psk_base64 ? psk_base64 : "";
  ChannelDetails ch;
  memset(&ch, 0, sizeof ch);
  if (!*nm && !*psk) {
    // An empty name marks the slot unused; meshcomod skips it when matching.
    BaseChatMesh::setChannel(idx, ch);
  } else {
    if (!*nm || strlen(nm) >= sizeof ch.name) return false;
    if (!*psk) {
      if (nm[0] != '#') return false;
      if (!mcHashtagSecret(nm, ch.channel.secret, ch.name, sizeof ch.name)) return false;
    } else {
      int n = mcBase64Decode(psk, ch.channel.secret, sizeof ch.channel.secret);
      if (n != 16 && n != 32) return false;
      snprintf(ch.name, sizeof ch.name, "%s", nm);
    }
    if (!BaseChatMesh::setChannel(idx, ch)) return false;
  }
  // Messages kept for the old channel in this slot would show under the new one.
  store_.forgetThread(channelKey((uint8_t)idx));
  ds_.saveChannels(*this);
  post(McEvt::ChannelsChanged);
  return true;
}

int McMesh::configuredChannelIdx(const mesh::GroupChannel& ch) {
  ChannelDetails d;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    if (!getChannel(i, d) || !d.name[0]) continue;
    if (memcmp(d.channel.hash, ch.hash, sizeof ch.hash) == 0 &&
        memcmp(d.channel.secret, ch.secret, sizeof ch.secret) == 0)
      return i;
  }
  return -1;
}

// --- History ------------------------------------------------------------------

int McMesh::msgCount(const McThreadKey& key) {
  Lock lock(mu_);
  return store_.count(key);
}

bool McMesh::msgAt(const McThreadKey& key, int idx, McMsg& out) {
  Lock lock(mu_);
  const McMsg* m = store_.at(key, idx);
  if (!m) return false;
  out = *m;
  return true;
}

int McMesh::unread(const McThreadKey& key) {
  Lock lock(mu_);
  return store_.unread(key);
}

void McMesh::markRead(const McThreadKey& key) {
  Lock lock(mu_);
  store_.markRead(key);
}

void McMesh::addIncoming(const McThreadKey& key, const char* sender, uint32_t ts, uint8_t hops, const char* text) {
  McMsg m{};
  m.ts = ts;
  m.outgoing = false;
  m.ack = McAck::None;
  m.hops = hops;
  snprintf(m.sender, sizeof m.sender, "%s", sender ? sender : "");
  size_t len = mcUtf8Cap(text, sizeof m.text - 1);
  memcpy(m.text, text, len);
  m.text[len] = '\0';
  uint32_t seq = store_.add(key, m);
  post(McEvt::MsgAdded, key, seq);
}

static uint8_t hopsOf(const mesh::Packet* pkt) {
  return pkt && pkt->isRouteFlood() ? pkt->getPathHashCount() : 0;
}

// --- meshcomod callbacks (all run inside loop(), under the mutex) -------------

void McMesh::onContactOverwrite(const uint8_t* pub_key) {
  store_.forgetContact(pub_key);
  post(McEvt::ContactRemoved, dmKey(pub_key));
  if (sink_) sink_->onContactDeleted(pub_key);
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
}

void McMesh::onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t, const uint8_t*) {
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::ContactChanged, dmKey(contact.id.pub_key), 0, is_new ? 1 : 0);
  if (sink_) sink_->onAdvert(contact, is_new);
}

ContactInfo* McMesh::processAck(const uint8_t* data) {
  uint32_t ack;
  memcpy(&ack, data, 4);
  McThreadKey key;
  uint32_t seq = 0;
  if (store_.onAck(ack, &key, &seq)) {
    post(McEvt::AckChanged, key, 0, (int32_t)ack);
    if (sink_) sink_->onAcked(seq);
    // BaseChatMesh uses the contact for the path retry and to stop retransmits.
    return lookupContactByPubKey(key.pub_prefix, 6);
  }
  return checkConnectionsAck(data);
}

void McMesh::onContactPathUpdated(const ContactInfo& contact) {
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::PathChanged, dmKey(contact.id.pub_key));
  if (sink_) sink_->onPathUpdated(contact);
}

void McMesh::onMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char* text) {
  addIncoming(dmKey(contact.id.pub_key), contact.name, sender_timestamp, hopsOf(pkt), text);
  if (sink_) sink_->onContactMsg(contact, TXT_TYPE_PLAIN, pkt, sender_timestamp, nullptr, 0, text);
}

// CLI replies from a repeater or room server, into its thread (the admin
// screen draws that thread as its console).
void McMesh::onCommandDataRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char* text) {
  addIncoming(dmKey(contact.id.pub_key), contact.name, sender_timestamp, hopsOf(pkt), text);
  if (sink_) sink_->onContactMsg(contact, TXT_TYPE_CLI_DATA, pkt, sender_timestamp, nullptr, 0, text);
}

void McMesh::onCLICommandRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, char* reply) {
  reply[0] = '\0';  // we don't accept remote CLI commands
}

// A room server relaying a post: the thread is the room, the sender its author.
void McMesh::onSignedMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp,
                                 const uint8_t* sender_prefix, const char* text) {
  char sender[32];
  ContactInfo* author = lookupContactByPubKey(sender_prefix, 4);
  if (author) {
    snprintf(sender, sizeof sender, "%s", author->name);
  } else {
    snprintf(sender, sizeof sender, "%02X%02X%02X%02X", sender_prefix[0], sender_prefix[1],
             sender_prefix[2], sender_prefix[3]);
  }
  addIncoming(dmKey(contact.id.pub_key), sender, sender_timestamp, hopsOf(pkt), text);
  if (sink_) sink_->onContactMsg(contact, TXT_TYPE_SIGNED_PLAIN, pkt, sender_timestamp, sender_prefix, 4, text);
}

uint32_t McMesh::calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const {
  return kSendTimeoutBaseMs + (kFloodSendTimeoutFactor * pkt_airtime_millis);
}

uint32_t McMesh::calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const {
  // path_len is packed: hash size in the top two bits, hop count in the rest.
  const uint8_t hops = path_len & 0x3F;
  return kSendTimeoutBaseMs +
         ((pkt_airtime_millis * kDirectSendPerHopFactor + kDirectSendPerHopExtraMs) * (hops + 1));
}

// McStore owns DM timeouts (see resendDue), so BaseChatMesh's single text timer has nothing to do.
void McMesh::onSendTimeout() {}

void McMesh::onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp, const char* text) {
  int idx = configuredChannelIdx(channel);
  if (idx < 0) return;
  char sender[32];
  const char* body = mcSplitSender(text, sender, sizeof sender);
  addIncoming(channelKey((uint8_t)idx), sender, timestamp, hopsOf(pkt), body);
  if (sink_) sink_->onChannelMsg((uint8_t)idx, pkt, timestamp, text);
}

uint8_t McMesh::onContactRequest(const ContactInfo&, uint32_t, const uint8_t*, uint8_t, uint8_t*) { return 0; }

void McMesh::onContactResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) {
  if (!data || len < 5) return;
  // A request's answer reflects its tag; a login answer starts with the
  // server's clock instead, so the tag is checked first.
  uint32_t tag;
  memcpy(&tag, data, 4);
  if (req_kind_ != McReq::None && tag == req_tag_ && memcmp(req_key_, contact.id.pub_key, 6) == 0) {
    reply_kind_ = req_kind_;
    req_kind_ = McReq::None;
    memcpy(reply_key_, req_key_, 6);
    reply_len_ = (uint8_t)(len - 4 < (int)sizeof reply_buf_ ? len - 4 : sizeof reply_buf_);
    memcpy(reply_buf_, data + 4, reply_len_);
    post(McEvt::ServerReply, dmKey(contact.id.pub_key), (uint32_t)reply_kind_, 1);
    return;
  }
  if (!pending_login_ || memcmp(&pending_login_, contact.id.pub_key, 4) != 0) return;
  pending_login_ = 0;
  bool ok = false, admin = false;
  if (len >= 6 && memcmp(&data[4], "OK", 2) == 0) {
    ok = admin = true;  // legacy repeater: admin was the only login
  } else if (data[4] == RESP_SERVER_LOGIN_OK) {
    ok = true;
    admin = len >= 7 && data[6] != 0;
    uint16_t keep_alive_secs = len >= 6 ? (uint16_t)data[5] * 16 : 0;
    if (keep_alive_secs > 0) {
      startConnection(contact, keep_alive_secs);
    } else if (contact.type == ADV_TYPE_ROOM) {
      // Modern rooms send 0 here but still drop clients they stop hearing from.
      startConnection(contact, kRoomKeepAliveSecs);
    }
  }
  post(McEvt::LoginResult, dmKey(contact.id.pub_key), 0, (ok ? 1 : 0) | (admin ? 2 : 0));
  if (sink_) sink_->onLoginResult(contact.id.pub_key, ok, data, len);
}

// --- Companion link -------------------------------------------------------------

void McMesh::setCompanionSink(McCompanionSink* sink) {
  Lock lock(mu_);
  sink_ = sink;
}

bool McMesh::contactByKey(const uint8_t pub_key[32], ContactInfo& out) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
  if (!c) return false;
  out = *c;
  return true;
}

bool McMesh::msgAck(uint32_t seq, McAck& out) {
  Lock lock(mu_);
  return store_.ackOf(seq, out);
}

bool McMesh::addOrUpdateContact(const ContactInfo& in) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(in.id.pub_key, PUB_KEY_SIZE);
  bool is_new = false;
  if (c) {
    c->type = in.type;
    c->flags = in.flags;
    c->out_path_len = in.out_path_len;
    memcpy(c->out_path, in.out_path, sizeof c->out_path);
    memcpy(c->name, in.name, sizeof c->name);
    c->name[sizeof c->name - 1] = '\0';
    c->last_advert_timestamp = in.last_advert_timestamp;
    c->gps_lat = in.gps_lat;
    c->gps_lon = in.gps_lon;
    c->lastmod = in.lastmod;
  } else {
    ContactInfo n = in;
    n.sync_since = 0;
    n.shared_secret_valid = false;
    if (!addContact(n)) return false;
    is_new = true;
  }
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::ContactChanged, dmKey(in.id.pub_key), 0, is_new ? 1 : 0);
  return true;
}

bool McMesh::setChannelSecret(int idx, const char* name, const uint8_t secret[16]) {
  Lock lock(mu_);
  if (idx < 0 || idx >= MAX_GROUP_CHANNELS || !name || !secret) return false;
  ChannelDetails ch;
  memset(&ch, 0, sizeof ch);
  snprintf(ch.name, sizeof ch.name, "%s", name);
  memcpy(ch.channel.secret, secret, 16);
  ChannelDetails cur;
  if (getChannel(idx, cur) && strcmp(cur.name, ch.name) == 0 &&
      memcmp(cur.channel.secret, ch.channel.secret, sizeof ch.channel.secret) == 0)
    return true;
  if (!BaseChatMesh::setChannel(idx, ch)) return false;
  store_.forgetThread(channelKey((uint8_t)idx));
  ds_.saveChannels(*this);
  post(McEvt::ChannelsChanged);
  return true;
}

bool McMesh::setRtcTime(uint32_t epoch_secs) {
  Lock lock(mu_);
  if (epoch_secs < getRTCClock()->getCurrentTime()) return false;
  getRTCClock()->setCurrentTime(epoch_secs);
  return true;
}

size_t McMesh::exportContact(const uint8_t* pub_key, uint8_t* out) {
  Lock lock(mu_);
  if (!out) return 0;
  if (!pub_key) {
    const bool with_loc = prefs_.share_loc && (self_lat_ != 0 || self_lon_ != 0);
    mesh::Packet* pkt = with_loc ? createSelfAdvert(prefs_.node_name, self_lat_ / 1e6, self_lon_ / 1e6)
                                 : createSelfAdvert(prefs_.node_name);
    if (!pkt) return 0;
    pkt->header |= ROUTE_TYPE_FLOOD;  // as it would normally travel
    const size_t n = pkt->writeTo(out);
    releasePacket(pkt);
    return n;
  }
  ContactInfo* c = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
  return c ? BaseChatMesh::exportContact(*c, out) : 0;
}

bool McMesh::importContact(const uint8_t* data, size_t len) {
  Lock lock(mu_);
  return data && len <= MAX_TRANS_UNIT && BaseChatMesh::importContact(data, (uint8_t)len);
}

bool McMesh::shareContact(const uint8_t pub_key[32]) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
  return c && shareContactZeroHop(*c);
}

bool McMesh::hasConnection(const uint8_t pub_key[32]) {
  Lock lock(mu_);
  return hasConnectionTo(pub_key);
}

void McMesh::logout(const uint8_t pub_key[32]) {
  Lock lock(mu_);
  stopConnection(pub_key);
}

bool McMesh::bleOn() {
  Lock lock(mu_);
  return prefs_.ble_on;
}

bool McMesh::usbCompanionOn() {
  Lock lock(mu_);
  return prefs_.usb_companion;
}

uint32_t McMesh::blePin() {
  Lock lock(mu_);
  return prefs_.ble_pin;
}

bool McMesh::setBleOn(bool on) {
  Lock lock(mu_);
  prefs_.ble_on = on;
  return prefs_loaded_ && mcPrefsSave(prefs_);
}

bool McMesh::setUsbCompanionOn(bool on) {
  Lock lock(mu_);
  prefs_.usb_companion = on;
  return prefs_loaded_ && mcPrefsSave(prefs_);
}

bool McMesh::setBlePin(uint32_t pin) {
  if (pin != 0 && (pin < 100000 || pin > 999999)) return false;
  Lock lock(mu_);
  if (!prefs_loaded_) return false;
  prefs_.ble_pin = pin;
  return mcPrefsSave(prefs_);
}

// Called by BaseChatMesh under the lock (advert received, export, share).
int McMesh::getBlobByKey(const uint8_t key[], int key_len, uint8_t dest_buf[]) {
  if (!blobs_ || key_len <= 0 || key_len > PUB_KEY_SIZE) return 0;
  for (int i = 0; i < kAdvertBlobs; i++) {
    if (blobs_[i].len && memcmp(blobs_[i].key, key, key_len) == 0) {
      memcpy(dest_buf, blobs_[i].data, blobs_[i].len);
      return blobs_[i].len;
    }
  }
  return 0;
}

bool McMesh::putBlobByKey(const uint8_t key[], int key_len, const uint8_t src_buf[], int len) {
  if (!blobs_ || key_len != PUB_KEY_SIZE || len <= 0 || len > MAX_TRANS_UNIT) return false;
  int slot = -1;
  for (int i = 0; i < kAdvertBlobs && slot < 0; i++) {
    if (blobs_[i].len && memcmp(blobs_[i].key, key, PUB_KEY_SIZE) == 0) slot = i;
  }
  if (slot < 0) {
    slot = 0;
    for (int i = 0; i < kAdvertBlobs; i++) {
      if (!blobs_[i].len) {
        slot = i;
        break;
      }
      if (blobs_[i].stamp < blobs_[slot].stamp) slot = i;
    }
  }
  AdvertBlob& b = blobs_[slot];
  memcpy(b.key, key, PUB_KEY_SIZE);
  b.stamp = ++blob_stamp_;
  b.len = (uint8_t)len;
  memcpy(b.data, src_buf, len);
  return true;
}

// The mesh object is large (the contact sort array lives inside it), so it goes
// in PSRAM, as in wadamesh.
static McMesh& makeTheMesh() {
  void* mem = heap_caps_malloc(sizeof(McMesh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = malloc(sizeof(McMesh));
  return *new (mem) McMesh(radio_driver, *new ArduinoMillis(), fast_rng, rtc_clock,
                           *new StaticPoolPacketManager(16), tables);
}
McMesh& the_mesh = makeTheMesh();
