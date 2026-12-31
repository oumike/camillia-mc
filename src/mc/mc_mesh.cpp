// SPDX-License-Identifier: GPL-3.0-or-later
// Timeout formulas, begin() order and the login handling follow wadamesh
// src/MyMesh.cpp (GPL-3.0, ALLFATHER-BV/wadamesh).
#include "mc_mesh.h"

#include <esp_heap_caps.h>
#include <CayenneLPP.h>
#include <helpers/AdvertDataHelpers.h>
#include <helpers/SensorManager.h>
#include <math.h>
#include <new>
#include <string.h>

#include "battery_util.h"

#include "mc/mc_channel_util.h"
#include "mc/mc_contact_util.h"
#include "mc/mc_events.h"
#if defined(DEVICE_TDISPLAY_P4)
#include "hal/tdisplay_p4_io.h"
#endif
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
               mesh::RTCClock& rtc, mesh::PacketManager& mgr, McTables& tables)
    : BaseChatMesh(radio, ms, rng, rtc, mgr, tables) {
  mu_ = xSemaphoreCreateRecursiveMutex();
  tables.setHook(&McMesh::onMarkSeen, this);
}

// --- Repeats heard (see mc_echo.h) ------------------------------------------

static bool isTextPayload(uint8_t type) {
  return type == PAYLOAD_TYPE_TXT_MSG || type == PAYLOAD_TYPE_GRP_TXT;
}

static uint32_t packetFingerprint(const mesh::Packet* pkt) {
  uint8_t h[MAX_HASH_SIZE];
  pkt->calculatePacketHash(h);
  uint32_t fp = (uint32_t)h[0] | ((uint32_t)h[1] << 8) | ((uint32_t)h[2] << 16) | ((uint32_t)h[3] << 24);
  return fp ? fp : 1;
}

void McMesh::onMarkSeen(void* ctx, const mesh::Packet* pkt) {
  McMesh* self = static_cast<McMesh*>(ctx);
  if (!self->capturing_ || self->captured_ || !isTextPayload(pkt->getPayloadType())) return;
  self->captured_ = true;
  self->cap_fp_ = packetFingerprint(pkt);
  self->cap_flood_ = pkt->isRouteFlood();
  self->cap_count_ = pkt->getPathHashCount();
  self->cap_size_ = pkt->getPathHashSize();
  memcpy(self->cap_path_, pkt->path, pkt->getPathByteLen());
}

void McMesh::trackCapture(const McThreadKey& key, uint32_t seq) {
  capturing_ = false;
  if (!captured_ || seq == 0) return;
  captured_ = false;
  echo_.track(cap_fp_, key, seq, cap_flood_, cap_path_, cap_count_, cap_size_);
}

void McMesh::logRx(mesh::Packet* pkt, int, float) {
  liveRecord(pkt);
  if (!isTextPayload(pkt->getPayloadType())) return;
  McEchoHit hit;
  if (!echo_.match(packetFingerprint(pkt), pkt->isRouteFlood(), pkt->path, pkt->getPathHashCount(),
                   pkt->getPathHashSize(), hit)) {
    return;
  }
  if (store_.addRepeater(hit.seq, hit.hop, hit.hop_sz)) post(McEvt::AckChanged, hit.key, hit.seq, 0);
}

void McMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {
  last_rssi_ = (int16_t)rssi;
  if (sink_ && len > 0) sink_->onRxRaw(snr, rssi, raw, len);
}

void McMesh::hopName(const uint8_t* hop, uint8_t sz, char* out, size_t cap) {
  Lock lock(mu_);
  if (!out || cap == 0) return;
  if (sz > 3) sz = 3;
  bool named = false;
  ContactInfo c;
  const int n = getNumContacts();
  for (int i = 0; i < n && getContactByIdx((uint32_t)i, c); i++) {
    if (memcmp(c.id.pub_key, hop, sz) != 0) continue;
    if (c.type == ADV_TYPE_REPEATER || c.type == ADV_TYPE_ROOM) {
      snprintf(out, cap, "%s", c.name);
      return;
    }
    if (!named) {
      snprintf(out, cap, "%s", c.name);
      named = true;
    }
  }
  if (named) return;
  for (int i = 0; heard_ && i < heard_count_; i++) {
    if (memcmp(heard_[i].id.pub_key, hop, sz) == 0) {
      ContactInfo h = heard_[i];
      snprintf(out, cap, "%s", h.name);
      return;
    }
  }
  char hex[7] = {};
  for (uint8_t i = 0; i < sz; i++) snprintf(hex + i * 2, 3, "%02X", hop[i]);
  snprintf(out, cap, "%s", hex);
}

static void mcDefaultName(const uint8_t* key, char* out, size_t cap) {
  snprintf(out, cap, "%02X%02X%02X%02X", key[0], key[1], key[2], key[3]);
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
  mcDefaultName(self_id.pub_key, default_name, sizeof default_name);
  mcPrefsLoad(prefs_, default_name);
  prefs_loaded_ = true;

  resetContacts();
  ds_.loadContacts(*this);
  if (!ds_.loadChannels(*this)) {
    addChannel("Public", MC_PUBLIC_PSK);
    ds_.saveChannels(*this);
  }

  if (!heard_) {
    heard_ = (ContactInfo*)heap_caps_calloc(kHeardMax, sizeof(ContactInfo), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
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
  radio_driver.setTxPower(mcTxChipDbm(txStage(), prefs_.tx_power));
  radio_driver.setRxBoostedGainMode(prefs_.opts.rx_boost);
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
  size_t n = store_.serialize(history_buf_, mcHistoryBudget(ds_.totalBytes()));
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
    beginCapture();
    int r = sendMessage(*c, m.ts, next, m.text, ack, timeout);
    trackCapture(key, r == MSG_SEND_FAILED ? 0 : m.seq);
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

bool McMesh::nodeNameIsDefault() {
  Lock lock(mu_);
  char name[12];
  mcDefaultName(self_id.pub_key, name, sizeof name);
  return strcmp(prefs_.node_name, name) == 0;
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
  beginCapture();
  if (!sendGroupMessage(ts, ch.channel, prefs_.node_name, text, (int)len)) {
    capturing_ = false;
    return false;
  }

  McMsg m{};
  m.ts = ts;
  m.outgoing = true;
  m.ack = McAck::None;
  snprintf(m.sender, sizeof m.sender, "%s", prefs_.node_name);
  memcpy(m.text, text, len);
  m.text[len] = '\0';
  McThreadKey key = channelKey(ch_idx);
  uint32_t seq = store_.add(key, m);
  trackCapture(key, seq);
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
  beginCapture();
  const int r = sendMessage(*c, m.ts, 0, m.text, ack, timeout);
  if (r == MSG_SEND_FAILED) {
    capturing_ = false;
    return false;
  }
  m.ack = McAck::Pending;
  m.expected_ack = ack;
  McThreadKey key = dmKey(c->id.pub_key);
  uint32_t seq = store_.add(key, m);
  trackCapture(key, seq);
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
  int32_t lat = 0, lon = 0;
  const bool with_loc = prefs_.share_loc && selfPosition(lat, lon);
  mesh::Packet* pkt = with_loc ? createSelfAdvert(prefs_.node_name, lat / 1e6, lon / 1e6)
                               : createSelfAdvert(prefs_.node_name);
  if (!pkt) return false;
  if (flood) {
    // As stock: adverts carry the default scope and our path hash size.
    sendFloodWithKey(prefs_.opts.scope_key, pkt, 0);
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
  if (self_lat_ != 0 || self_lon_ != 0) {
    lat_e6 = self_lat_;
    lon_e6 = self_lon_;
    return true;
  }
  lat_e6 = prefs_.opts.manual_lat;
  lon_e6 = prefs_.opts.manual_lon;
  return lat_e6 != 0 || lon_e6 != 0;
}

bool McMesh::setManualPosition(int32_t lat_e6, int32_t lon_e6) {
  Lock lock(mu_);
  McMeshOpts o = prefs_.opts;
  o.manual_lat = lat_e6;
  o.manual_lon = lon_e6;
  return applyOpts(o);
}

void McMesh::meshOpts(McMeshOpts& out) {
  Lock lock(mu_);
  out = prefs_.opts;
}

bool McMesh::setMeshOpts(const McMeshOpts& in) {
  McMeshOpts o = in;
  o.scope_name[sizeof o.scope_name - 1] = '\0';
  mcScopeKey(o.scope_name, o.scope_key);
  Lock lock(mu_);
  return applyOpts(o);
}

bool McMesh::setMeshOptsRaw(const McMeshOpts& in) {
  Lock lock(mu_);
  return applyOpts(in);
}

// Caller holds the lock.
bool McMesh::applyOpts(const McMeshOpts& in) {
  if (!prefs_loaded_ || !mcOptsValid(in)) return false;
  if (in.client_repeat && !mcRepeatFreqAllowed((uint32_t)lroundf(prefs_.freq * 1000.0f))) return false;
  const bool boost_changed = in.rx_boost != prefs_.opts.rx_boost;
  prefs_.opts = in;
  const bool saved = mcPrefsSave(prefs_);
  if (boost_changed) radio_driver.setRxBoostedGainMode(in.rx_boost);
  return saved;
}

bool McMesh::repeatAllowedHere() {
  Lock lock(mu_);
  return mcRepeatFreqAllowed((uint32_t)lroundf(prefs_.freq * 1000.0f));
}

void McMesh::setSendScope(const uint8_t* key16) {
  Lock lock(mu_);
  if (key16) {
    memcpy(send_scope_, key16, sizeof send_scope_);
  } else {
    memset(send_scope_, 0, sizeof send_scope_);
  }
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

bool McMesh::globalEnabled() {
  Lock lock(mu_);
  return prefs_.global_on;
}

bool McMesh::setGlobalEnabled(bool on) {
  Lock lock(mu_);
  prefs_.global_on = on;
  return prefs_loaded_ && mcPrefsSave(prefs_);
}

bool McMesh::gpsEnabled() {
#if defined(DEVICE_CARDPUTER_ZERO)
  return true;   // the system's GPS: no switch of ours
#endif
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
  prefs_.tx_power = mcTxChipDbm(txStage(), p.tx_power);
  // Client repeat is only allowed on stock's list of frequencies.
  if (prefs_.opts.client_repeat && !mcRepeatFreqAllowed((uint32_t)lroundf(p.freq * 1000.0f))) {
    prefs_.opts.client_repeat = false;
  }
  bool saved = mcPrefsSave(prefs_);
  applyRadio();
  Serial.printf("MC: radio set %.3f MHz bw %.2f sf %u cr %u %d dBm\n", (double)p.freq,
                (double)p.bw, (unsigned)p.sf, (unsigned)p.cr, (int)prefs_.tx_power);
  post(McEvt::RadioStatus, 1);
  return saved;
}

McTxStage McMesh::txStage() {
#if defined(DEVICE_MESH_DECK)
  Lock lock(mu_);
  return mcTxStage(meshDeckPagerPresent() && prefs_.pager_1w, prefs_.pager_high_power,
                   meshDeckPager1wGainDb());
#else
  return mcTxStage(false, true, 0);
#endif
}

bool McMesh::pager1w() {
  Lock lock(mu_);
  return prefs_.pager_1w;
}

bool McMesh::pagerHighPower() {
  Lock lock(mu_);
  return prefs_.pager_high_power;
}

bool McMesh::setPager(bool is_1w, bool high_power) {
  Lock lock(mu_);
  if (!prefs_loaded_) return false;
  prefs_.pager_1w = is_1w;
  prefs_.pager_high_power = high_power;
  const McTxStage st = txStage();
  prefs_.tx_power = mcTxChipDbm(st, prefs_.tx_power);
  const bool saved = mcPrefsSave(prefs_);
  applyRadio();
  Serial.printf("MC: pager %s, high power %s: chip %d dBm, output about %d dBm\n",
                is_1w ? "1W" : "standard", high_power ? "on" : "off", (int)prefs_.tx_power,
                (int)prefs_.tx_power + st.gain_db);
  return saved;
}

bool McMesh::externalAntenna() {
  Lock lock(mu_);
  return prefs_.ext_antenna;
}

bool McMesh::setExternalAntenna(bool external) {
#if defined(DEVICE_TDISPLAY_P4)
  Lock lock(mu_);
  if (!prefs_loaded_) return false;
  if (external == prefs_.ext_antenna) return true;
  // Not under a packet on the air: the switch would open the transmitter onto
  // nothing for a moment. A send is over within a few seconds at most.
  for (const uint32_t start = millis(); !radio_driver.isInRecvMode();) {
    if (millis() - start > 8000) return false;
    BaseChatMesh::loop();
    delay(2);
  }
  if (!tdisplayP4IoSelectInternalAntenna(!external)) {
    Serial.println("[radio] T-Display P4 antenna select failed");
    return false;
  }
  prefs_.ext_antenna = external;
  Serial.printf("[radio] antenna: %s\n", external ? "external" : "internal");
  return mcPrefsSave(prefs_);
#else
  (void)external;
  return false;
#endif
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
  if (!(idx >= 0 && getContactByIdx((uint32_t)idx, out))) return false;
  return true;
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

bool McMesh::setContactFlags(const uint8_t pub_prefix[6], uint8_t flags) {
  Lock lock(mu_);
  ContactInfo* c = lookupContactByPubKey(pub_prefix, 6);
  if (!c) return false;
  if (flags == c->flags) return true;
  c->flags = flags;
  contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
  post(McEvt::ContactChanged, dmKey(c->id.pub_key));
  return true;
}

int McMesh::heardCount() {
  Lock lock(mu_);
  return heard_count_;
}

bool McMesh::heardAt(int idx, ContactInfo& out) {
  Lock lock(mu_);
  if (!heard_ || idx < 0 || idx >= heard_count_) return false;
  out = heard_[idx];
  return true;
}

bool McMesh::addHeard(const uint8_t pub_prefix[6]) {
  Lock lock(mu_);
  if (!heard_) return false;
  for (int i = 0; i < heard_count_; i++) {
    if (memcmp(heard_[i].id.pub_key, pub_prefix, 6) != 0) continue;
    ContactInfo c = heard_[i];
    c.lastmod = rtcNow();
    if (!addOrUpdateContact(c)) return false;
    heardForget(c.id.pub_key);
    return true;
  }
  return false;
}

// Caller holds the lock.
void McMesh::heardRemember(const ContactInfo& c) {
  if (!heard_) return;
  int at = heard_count_ < kHeardMax ? heard_count_ : kHeardMax - 1;
  for (int i = 0; i < heard_count_; i++) {
    if (memcmp(heard_[i].id.pub_key, c.id.pub_key, PUB_KEY_SIZE) == 0) {
      at = i;
      break;
    }
  }
  if (at == heard_count_) heard_count_++;
  memmove(&heard_[1], &heard_[0], at * sizeof(ContactInfo));
  heard_[0] = c;
}

// Caller holds the lock.
void McMesh::heardForget(const uint8_t* pub_key) {
  if (!heard_) return;
  for (int i = 0; i < heard_count_; i++) {
    if (memcmp(heard_[i].id.pub_key, pub_key, PUB_KEY_SIZE) != 0) continue;
    memmove(&heard_[i], &heard_[i + 1], (heard_count_ - i - 1) * sizeof(ContactInfo));
    heard_count_--;
    return;
  }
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
  if (!mcIsConfiguredSlot(out.channel.secret, out.name)) return false;
  return true;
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

void McMesh::addIncoming(const McThreadKey& key, const char* sender, uint32_t ts, uint8_t hops, const char* text,
                         bool alert) {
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
  post(McEvt::MsgAdded, key, seq, alert ? 1 : 0);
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
  // BaseChatMesh hands over a temporary for an advert it did not add.
  const bool stored = lookupContactByPubKey(contact.id.pub_key, PUB_KEY_SIZE) != nullptr;
  if (stored) {
    contacts_save_at_ = nowMs() + kContactsSaveDelayMs;
    heardForget(contact.id.pub_key);
  } else {
    heardRemember(contact);
  }
  post(McEvt::ContactChanged, dmKey(contact.id.pub_key), 0, is_new ? 1 : 0);
  if (sink_) sink_->onAdvert(contact, is_new, stored);
}

// --- stock companion_radio's NodePrefs hooks ----------------------------------

bool McMesh::shouldOverwriteWhenFull() const { return (prefs_.opts.autoadd_config & MC_AUTOADD_OVERWRITE) != 0; }
bool McMesh::isAutoAddEnabled() const { return (prefs_.opts.manual_add & 1) == 0; }
bool McMesh::shouldAutoAddContactType(uint8_t type) const { return mcAutoAddType(prefs_.opts, type); }
uint8_t McMesh::getAutoAddMaxHops() const { return prefs_.opts.autoadd_max_hops; }
float McMesh::getAirtimeBudgetFactor() const { return prefs_.opts.airtime_factor; }
int McMesh::calcRxDelay(float score, uint32_t air_time) const {
  return mcRxDelayMs(prefs_.opts.rx_delay_base, score, air_time);
}
uint8_t McMesh::getExtraAckTransmitCount() const { return prefs_.opts.multi_acks; }
bool McMesh::allowPacketForward(const mesh::Packet*) { return prefs_.opts.client_repeat; }

void McMesh::sendFloodWithKey(const uint8_t* key16, mesh::Packet* pkt, uint32_t delay_millis) {
  const uint8_t phs = (uint8_t)(prefs_.opts.path_hash_mode + 1);
  if (!key16 || mcScopeKeyIsNull(key16)) {
    sendFlood(pkt, delay_millis, phs);
    return;
  }
  TransportKey scope;
  memcpy(scope.key, key16, sizeof scope.key);
  uint16_t codes[2] = {scope.calcTransportCode(pkt), 0};
  sendFlood(pkt, codes, delay_millis, phs);
}

// As stock: a flood to one contact is scoped only by the phone's explicit
// override, so it can reach the contact outside our region.
void McMesh::sendFloodScoped(const ContactInfo&, mesh::Packet* pkt, uint32_t delay_millis) {
  sendFloodWithKey(send_scope_, pkt, delay_millis);
}

// Channel floods carry the override, else the default scope.
void McMesh::sendFloodScoped(const mesh::GroupChannel&, mesh::Packet* pkt, uint32_t delay_millis) {
  sendFloodWithKey(mcScopeKeyIsNull(send_scope_) ? prefs_.opts.scope_key : send_scope_, pkt, delay_millis);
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
  addIncoming(dmKey(contact.id.pub_key), contact.name, sender_timestamp, hopsOf(pkt), text, /*alert=*/false);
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

// Telemetry, as stock companion_radio: battery always, our position when the
// contact may have it. reply holds MAX_PACKET_PAYLOAD bytes.
uint8_t McMesh::onContactRequest(const ContactInfo& contact, uint32_t sender_timestamp, const uint8_t* data,
                                 uint8_t len, uint8_t* reply) {
  static constexpr uint8_t kReqTelemetry = 0x03;   // stock REQ_TYPE_GET_TELEMETRY_DATA
  if (!data || len < 1 || data[0] != kReqTelemetry) return 0;
  const uint8_t perms = mcTelemPermissions(prefs_.opts, contact.flags, len >= 2 ? data[1] : 0);
  if (!(perms & MC_TELEM_PERM_BASE)) return 0;
  CayenneLPP lpp(MAX_PACKET_PAYLOAD - 4);
  const float v = batteryReadVoltage();
  lpp.addVoltage(TELEM_CHANNEL_SELF, v > 0 ? v : 0.0f);
  int32_t lat, lon;
  if ((perms & MC_TELEM_PERM_LOC) && selfPosition(lat, lon)) {
    lpp.addGPS(TELEM_CHANNEL_SELF, lat / 1e6f, lon / 1e6f, 0.0f);
  }
  memcpy(reply, &sender_timestamp, 4);
  const uint8_t n = lpp.getSize();
  memcpy(reply + 4, lpp.getBuffer(), n);
  return 4 + n;
}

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

// --- Tools ---------------------------------------------------------------

void McMesh::radioStats(McRadioStats& out) {
  Lock lock(mu_);
  out.txAirMs = getTotalAirTime();
  out.rxAirMs = getReceiveAirTime();
  out.pktsRecv = radio_driver.getPacketsRecv();
  out.pktsSent = radio_driver.getPacketsSent();
  out.recvErrors = radio_driver.getPacketsRecvErrors();
  out.sentFlood = getNumSentFlood();
  out.sentDirect = getNumSentDirect();
  out.recvFlood = getNumRecvFlood();
  out.recvDirect = getNumRecvDirect();
  out.noiseFloor = (int16_t)radio_driver.getNoiseFloor();
  out.lastRssi = radio_driver.getLastRSSI();
  out.lastSnr = radio_driver.getLastSNR();
}

bool McMesh::startDiscovery() {
  Lock lock(mu_);
  uint32_t tag = 0;
  while (tag == 0) getRNG()->random((uint8_t*)&tag, sizeof(tag));
  uint8_t req[kMcDiscoverReqLen];
  mcBuildDiscoverReq(tag, req);
  mesh::Packet* pkt = createControlData(req, sizeof(req));
  if (!pkt) return false;
  discover_tag_ = tag;
  discovered_count_ = 0;
  discover_seq_++;
  sendZeroHop(pkt);
  return true;
}

int McMesh::discoveredCount() {
  Lock lock(mu_);
  return discovered_count_;
}

bool McMesh::discoveredAt(int idx, McDiscovered& out) {
  Lock lock(mu_);
  if (idx < 0 || idx >= discovered_count_) return false;
  out = discovered_[idx];
  return true;
}

// Called from the mesh loop with the lock held. Payload bytes are untrusted:
// every offset is checked against payload_len first.
void McMesh::liveRecord(const mesh::Packet* pkt) {
  McLivePkt& e = live_[live_head_];
  memset(&e, 0, sizeof e);
  e.ms = nowMs();
  e.type = pkt->getPayloadType();
  e.flood = pkt->isRouteFlood();
  e.hops = pkt->getPathHashCount();
  e.snrX4 = pkt->_snr;
  e.rssi = last_rssi_;
  e.len = (uint16_t)pkt->getRawLength();
  const uint8_t* p = pkt->payload;
  const int n = pkt->payload_len;
  switch (e.type) {
    case PAYLOAD_TYPE_ADVERT: {
      const int app = PUB_KEY_SIZE + 4 + SIGNATURE_SIZE;
      if (n > app) {
        AdvertDataParser parser(&p[app], (uint8_t)(n - app));
        if (parser.isValid() && parser.hasName()) {
          snprintf(e.who, sizeof e.who, "%s", parser.getName());
          break;
        }
      }
      if (n >= 3) hopName(p, 3, e.who, sizeof e.who);
      break;
    }
    case PAYLOAD_TYPE_REQ:
    case PAYLOAD_TYPE_RESPONSE:
    case PAYLOAD_TYPE_TXT_MSG:
    case PAYLOAD_TYPE_PATH:
      if (n >= 2) hopName(&p[1], 1, e.who, sizeof e.who);
      break;
    case PAYLOAD_TYPE_ANON_REQ:
      if (n >= 4) hopName(&p[1], 3, e.who, sizeof e.who);
      break;
    case PAYLOAD_TYPE_GRP_TXT:
    case PAYLOAD_TYPE_GRP_DATA:
      if (n >= 1) {
        ChannelDetails cd;
        for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
          if (getChannel(i, cd) && cd.name[0] && cd.channel.hash[0] == p[0]) {
            snprintf(e.who, sizeof e.who, "%s", cd.name);
            break;
          }
        }
        if (!e.who[0]) snprintf(e.who, sizeof e.who, "#%02X", p[0]);
      }
      break;
    default:
      break;
  }
  live_head_ = (live_head_ + 1) % kLiveMax;
  if (live_count_ < kLiveMax) live_count_++;
  live_seq_++;
}

int McMesh::liveCount() {
  Lock lock(mu_);
  return live_count_;
}

bool McMesh::liveAt(int idx, McLivePkt& out) {
  Lock lock(mu_);
  if (idx < 0 || idx >= live_count_) return false;
  out = live_[(live_head_ - 1 - idx + kLiveMax) % kLiveMax];
  return true;
}

uint32_t McMesh::liveSeq() {
  Lock lock(mu_);
  return live_seq_;
}

void McMesh::liveClear() {
  Lock lock(mu_);
  live_count_ = 0;
  live_seq_++;
}

uint32_t McMesh::discoverySeq() {
  Lock lock(mu_);
  return discover_seq_;
}

void McMesh::onControlDataRecv(mesh::Packet* packet) {
  McDiscovered d;
  if (!mcParseDiscoverResp(packet->payload, packet->payload_len, discover_tag_, packet->_snr, d)) {
    return;
  }
  discovered_count_ = mcDiscoverMerge(discovered_, discovered_count_, kDiscoverMax, d);
  discover_seq_++;
}
