// SPDX-License-Identifier: GPL-3.0-or-later
// McMesh: the BaseChatMesh subclass that runs MeshCore for the UI (the job
// wadamesh's MyMesh does). Only src/mc/ includes meshcomod headers.
//
// Threading: one recursive mutex guards the mesh and the message store.
// loop() holds it while the mesh runs (so every callback runs under it), and
// every public method takes it, so the UI task can call them at any time.
#pragma once

#include <Mesh.h>
#include <helpers/BaseChatMesh.h>
#include <helpers/TransportKeyStore.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "mc/mc_admin_proto.h"
#include "mc/mc_contact_util.h"
#include "mc/mc_datastore.h"
#include "mc/mc_echo.h"
#include "mc/mc_prefs.h"
#include "mc/mc_radio.h"
#include "mc/mc_store.h"
#include "mc/mc_tables.h"
#include "mc/mc_tools_util.h"

// The companion link's feed (mc_companion). Every call runs on loopTask under
// the mesh lock, after the UI's own event for the same thing is posted.
class McCompanionSink {
 public:
  virtual ~McCompanionSink() = default;
  // txt_type is meshcomod's TXT_TYPE_*; extra is the 4-byte author prefix of a
  // room post (TXT_TYPE_SIGNED_PLAIN), else null.
  virtual void onContactMsg(const ContactInfo& from, uint8_t txt_type, const mesh::Packet* pkt,
                            uint32_t ts, const uint8_t* extra, uint8_t extra_len, const char* text) = 0;
  // text is the raw "sender: body" the channel carries.
  virtual void onChannelMsg(uint8_t idx, const mesh::Packet* pkt, uint32_t ts, const char* text) = 0;
  // A DM in the store (by McMsg::seq) was ACKed.
  virtual void onAcked(uint32_t seq) = 0;
  // stored is false for an advert not added to contacts (the heard list).
  virtual void onAdvert(const ContactInfo& c, bool is_new, bool stored) = 0;
  virtual void onPathUpdated(const ContactInfo& c) = 0;
  // A contact pushed out to make room for a new one.
  virtual void onContactDeleted(const uint8_t* pub_key) = 0;
  // resp is the server's answer (null when the login timed out).
  virtual void onLoginResult(const uint8_t* pub_key, bool ok, const uint8_t* resp, uint8_t len) = 0;
  // Every packet the radio received, as received (the app's RX log).
  virtual void onRxRaw(float snr, float rssi, const uint8_t* raw, int len) = 0;
};

// The radio's counters, for the Tools screens. Airtime is cumulative ms.
struct McRadioStats {
  uint32_t txAirMs, rxAirMs;
  uint32_t pktsRecv, pktsSent, recvErrors;
  uint32_t sentFlood, sentDirect, recvFlood, recvDirect;
  int16_t noiseFloor;
  float lastRssi, lastSnr;
};

// What sendDirectText() sent, for a caller that has to report it (the phone).
// One packet heard on air, for the Live screen.
struct McLivePkt {
  uint32_t ms;        // millis() when heard
  uint8_t type;       // PAYLOAD_TYPE_*
  bool flood;
  uint8_t hops;       // path hash count so far
  int8_t snrX4;
  int16_t rssi;
  uint16_t len;       // raw packet length
  char who[24];       // sender / channel name, or hex hash; empty if unknown
};

struct McSendInfo {
  uint32_t seq;          // McMsg::seq in the store
  uint32_t expected_ack;
  uint32_t timeout_ms;
  bool flood;
};

class McMesh : public BaseChatMesh {
 public:
  McMesh(mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng,
         mesh::RTCClock& rtc, mesh::PacketManager& mgr, McTables& tables);

  void begin();
  void loop();
  const mesh::LocalIdentity& identity() const { return self_id; }

  // --- The UI's whole interface to the mesh ---
  bool sendChannelText(uint8_t ch_idx, const char* text);
  // False, with nothing stored, when the contact is gone or the radio refused
  // the packet, so the composer can keep the text.
  bool sendDirectText(const uint8_t pub_prefix[6], const char* text, McSendInfo* info = nullptr);
  bool sendAdvert(bool flood);
  bool resetPath(const uint8_t pub_prefix[6]);
  int contactCount();
  bool contactAt(int idx, ContactInfo& out);
  bool contactByPrefix(const uint8_t pub_prefix[6], ContactInfo& out);
  // Favourite is ContactInfo flags bit 0 (meshcomod's isFav()).
  bool setFavourite(const uint8_t pub_prefix[6], bool fav);
  // Removes the contact and its DM thread.
  bool deleteContact(const uint8_t pub_prefix[6]);
  // A name for a repeater ID (McMsg::rpt): a contact (repeaters first), then
  // a heard node, whose key starts with those bytes; else the ID in hex.
  void hopName(const uint8_t* hop, uint8_t sz, char* out, size_t cap);
  // DM threads with messages, newest first, and their unread total.
  int dmThreads(McThreadKey* out, int max_out);
  int dmUnreadTotal();
  // Our RTC in epoch seconds, the clock ContactInfo::lastmod is stamped with.
  uint32_t rtcNow();
  // Slots run 0..MAX_GROUP_CHANNELS-1; false for an empty slot.
  bool channelAt(int idx, ChannelDetails& out);
  // psk_base64 is a 16- or 32-byte key. A name starting with '#' and no key
  // joins that hashtag channel; an empty name and no key clears the slot.
  bool setChannel(int idx, const char* name, const char* psk_base64);
  // Repeater / room. The answer is a LoginResult event: arg bit 0 ok, bit 1
  // admin. A server says nothing to a wrong password, so no answer within the
  // reply wait also posts LoginResult failed.
  bool login(const uint8_t pub_prefix[6], const char* password, uint32_t* timeout_ms = nullptr);
  // A CLI line to a repeater or room server we are admin on. It is kept in
  // the contact's DM thread (no ACK) and the reply lands there as a MsgAdded.
  bool sendCli(const uint8_t pub_prefix[6], const char* cmd);
  // A post to a room server (a plain DM, ACKed by the room, which does not
  // echo it back). False for a contact that is not a room.
  bool sendRoomPost(const uint8_t pub_prefix[6], const char* text);
  // Status / neighbour list from a repeater or room server. One request is in
  // flight at a time; a new one replaces it. The answer is a ServerReply
  // event (seq = McReq, arg 1 answered / 0 no reply); serverReply() then
  // copies the payload (after the tag) for mc_admin_proto to parse.
  bool requestStatus(const uint8_t pub_prefix[6]);
  bool requestNeighbours(const uint8_t pub_prefix[6], uint8_t count, uint8_t prefix_len);
  size_t serverReply(const uint8_t pub_prefix[6], McReq kind, uint8_t* out, size_t cap);
  // History, read under the mutex (copies out; never a pointer into the ring).
  int msgCount(const McThreadKey& key);
  bool msgAt(const McThreadKey& key, int idx, McMsg& out);
  int unread(const McThreadKey& key);
  void markRead(const McThreadKey& key);
  size_t channelTextCap();
  // Bytes one direct message carries (meshcomod MAX_TEXT_LEN).
  size_t directTextCap() const { return MAX_TEXT_LEN; }
  void nodeName(char* out, size_t cap);
  // Still the name begin() made from the public key.
  bool nodeNameIsDefault();
  // Our own position, degrees x 1e6 as in adverts; 0/0 clears it. Fed from
  // the GPS by loop(); kept in RAM only, so a reboot starts without one.
  void setSelfPosition(int32_t lat_e6, int32_t lon_e6);
  // The GPS position when there is one, else the saved manual position
  // (McMeshOpts::manual_lat/lon); false when neither is set.
  bool selfPosition(int32_t& lat_e6, int32_t& lon_e6);
  // The saved manual position; 0/0 clears it. Saved.
  bool setManualPosition(int32_t lat_e6, int32_t lon_e6);
  // Whether sendAdvert() carries the self position (default off). Saved.
  bool shareLocation();
  bool setShareLocation(bool on);
  // The Global channel's switch (default on), kept with our other settings.
  // Saved; src/global/ runs the channel.
  bool globalEnabled();
  bool setGlobalEnabled(bool on);
  // Whether the GPS receiver should run (default on). Saved; the caller
  // powers the receiver.
  bool gpsEnabled();
  bool setGpsEnabled(bool on);
  // Saves whatever is dirty now; call before a deliberate reboot.
  void saveNow();
  // LoRa settings. setRadio() refuses anything mcRadioValid() does not take,
  // then saves and retunes the radio at once.
  void radioParams(McRadioParams& out);
  bool setRadio(const McRadioParams& p);
  // The amplifier after the radio chip, if any. McRadioParams::tx_power is the
  // chip's setting; setRadio() brings it down to chip_max.
  McTxStage txStage();
  // Mesh Deck with a LoRa Pager: which Pager is fitted, and whether the 1W may
  // use its full output. Saved; lowers the TX power when it is over the new
  // limit. No effect on the radio while no Pager is fitted.
  bool pager1w();
  bool pagerHighPower();
  bool setPager(bool is_1w, bool high_power);
  // T-Display P4: which antenna the radio is on. Applied at once and saved;
  // false, with nothing changed, when the switch did not move. Transmitting
  // into an empty external socket can damage the radio: ask before choosing it.
  bool externalAntenna();
  bool setExternalAntenna(bool external);
  // Contacts, telemetry and advanced options (McMeshOpts). setMeshOpts()
  // refuses anything mcOptsValid() does not take, or client repeat on a
  // frequency stock does not allow it on; else saves and applies at once.
  // It derives scope_key from scope_name; setMeshOptsRaw() keeps the key it
  // is given (the phone app sends name and key).
  void meshOpts(McMeshOpts& out);
  bool setMeshOpts(const McMeshOpts& in);
  bool setMeshOptsRaw(const McMeshOpts& in);
  // Whether the radio's frequency is one where client repeat is allowed.
  bool repeatAllowedHere();
  // The phone's per-session flood scope override (RAM); null clears it.
  void setSendScope(const uint8_t* key16);
  // Nodes heard whose adverts were not added to contacts (auto-add off for
  // their type, too many hops, or the table full), newest first. RAM only.
  int heardCount();
  bool heardAt(int idx, ContactInfo& out);
  // Adds a heard node to contacts; false when gone or the table is full.
  bool addHeard(const uint8_t pub_prefix[6]);
  // Sets a contact's flags byte (bit 0 favourite, bits 1..3 the telemetry
  // permissions MC_TELEM_PERM_* << 1). Saved.
  bool setContactFlags(const uint8_t pub_prefix[6], uint8_t flags);
  // Our advert name: 1..31 bytes, saved, carried by the next advert.
  bool setNodeName(const char* name);
  // The private key as mc_datastore stores it (64 or 96 bytes); 0 on failure.
  size_t exportIdentity(uint8_t* out, size_t cap);
  // Saves a 64- or 96-byte key as our identity. Used from the next boot: the
  // running mesh keeps the key it started with, so the caller reboots.
  bool importIdentity(const uint8_t* key, size_t len);
  // Deletes our LittleFS files (identity, contacts, channels, history) and
  // stops saving anything more; the caller erases NVS and reboots.
  void factoryErase();

  // --- Tools ---
  void radioStats(McRadioStats& out);
  // Sends a zero-hop node discover request (as stock companion's UI) and
  // forgets the last one's replies. Replies are kept, strongest first.
  bool startDiscovery();
  int discoveredCount();
  bool discoveredAt(int idx, McDiscovered& out);
  // Bumps on every startDiscovery() and every reply taken.
  uint32_t discoverySeq();
  // Live: every packet the radio heard, newest first (idx 0), whether or
  // not it was for us. liveSeq() bumps on each one and on liveClear().
  int liveCount();
  bool liveAt(int idx, McLivePkt& out);
  uint32_t liveSeq();
  void liveClear();

  // --- Companion link (mc_companion) ---
  // One sink at a time; null detaches it.
  void setCompanionSink(McCompanionSink* sink);
  bool contactByKey(const uint8_t pub_key[32], ContactInfo& out);
  // ACK state of a stored message by seq (McSendInfo::seq); false if gone.
  bool msgAck(uint32_t seq, McAck& out);
  // The phone's copy of a contact: updates the one we have (keeping its key)
  // or adds it. False when the table is full.
  bool addOrUpdateContact(const ContactInfo& c);
  // A raw channel slot: a 16-byte secret and its name. An empty name and a
  // zero secret clear the slot. A slot set to what it already holds is left
  // alone, so its history survives.
  bool setChannelSecret(int idx, const char* name, const uint8_t secret[16]);
  // Our RTC; refuses to go backwards (as companion_radio does).
  bool setRtcTime(uint32_t epoch_secs);
  // The raw advert packet of a contact, or of ourselves when pub_key is null;
  // 0 when we hold none. out must take MAX_TRANS_UNIT bytes.
  size_t exportContact(const uint8_t* pub_key, uint8_t* out);
  bool importContact(const uint8_t* data, size_t len);
  bool shareContact(const uint8_t pub_key[32]);
  bool hasConnection(const uint8_t pub_key[32]);
  void logout(const uint8_t pub_key[32]);
  bool bleOn();
  bool usbCompanionOn();
  uint32_t blePin();
  bool setBleOn(bool on);
  bool setUsbCompanionOn(bool on);
  // 0 or 100000..999999.
  bool setBlePin(uint32_t pin);

  static McThreadKey dmKey(const uint8_t* pub_key);
  static McThreadKey channelKey(uint8_t idx);

 protected:
  bool shouldOverwriteWhenFull() const override;
  bool isAutoAddEnabled() const override;
  bool shouldAutoAddContactType(uint8_t type) const override;
  uint8_t getAutoAddMaxHops() const override;
  float getAirtimeBudgetFactor() const override;
  int calcRxDelay(float score, uint32_t air_time) const override;
  uint8_t getExtraAckTransmitCount() const override;
  bool allowPacketForward(const mesh::Packet* packet) override;
  void sendFloodScoped(const ContactInfo& recipient, mesh::Packet* pkt, uint32_t delay_millis = 0) override;
  void sendFloodScoped(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t delay_millis = 0) override;
  void onContactOverwrite(const uint8_t* pub_key) override;
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override;
  ContactInfo* processAck(const uint8_t* data) override;
  void onContactPathUpdated(const ContactInfo& contact) override;
  void onMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char* text) override;
  void onCommandDataRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char* text) override;
  void onCLICommandRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char* text, char* reply) override;
  void onSignedMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const uint8_t* sender_prefix, const char* text) override;
  uint32_t calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const override;
  uint32_t calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const override;
  void onSendTimeout() override;
  void onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp, const char* text) override;
  uint8_t onContactRequest(const ContactInfo& contact, uint32_t sender_timestamp, const uint8_t* data, uint8_t len, uint8_t* reply) override;
  void onContactResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) override;
  int getBlobByKey(const uint8_t key[], int key_len, uint8_t dest_buf[]) override;
  void onControlDataRecv(mesh::Packet* packet) override;
  bool putBlobByKey(const uint8_t key[], int key_len, const uint8_t src_buf[], int len) override;
  void logRx(mesh::Packet* pkt, int len, float score) override;
  void logRxRaw(float snr, float rssi, const uint8_t raw[], int len) override;

 private:
  class Lock {
   public:
    explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTakeRecursive(m_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGiveRecursive(m_); }
   private:
    SemaphoreHandle_t m_;
  };

  void addIncoming(const McThreadKey& key, const char* sender, uint32_t ts, uint8_t hops, const char* text,
                   bool alert = true);
  void resendDue();
  void saveHistory(bool force);
  void applyRadio();
  bool applyOpts(const McMeshOpts& in);
  void sendFloodWithKey(const uint8_t* key16, mesh::Packet* pkt, uint32_t delay_millis);
  void heardRemember(const ContactInfo& c);
  void heardForget(const uint8_t* pub_key);
  int configuredChannelIdx(const mesh::GroupChannel& ch);
  bool startServerRequest(const uint8_t pub_prefix[6], McReq kind, const uint8_t* data, uint8_t len);
  void expireServerWaits();
  static void onMarkSeen(void* ctx, const mesh::Packet* pkt);
  // Fingerprints the text packet sent between beginCapture() and
  // trackCapture() as message seq of key (see mc_echo.h).
  void beginCapture() { capturing_ = true; captured_ = false; }
  void trackCapture(const McThreadKey& key, uint32_t seq);

  SemaphoreHandle_t mu_;
  McStore store_;
  McDataStore ds_;
  McPrefs prefs_{};
  bool prefs_loaded_ = false;
  uint8_t* history_buf_ = nullptr;
  uint32_t pending_login_ = 0;          // first 4 key bytes; 0 = none
  uint8_t pending_login_key_[6] = {};
  uint32_t login_deadline_ = 0;
  McReq req_kind_ = McReq::None;         // the request in flight
  uint32_t req_tag_ = 0;
  uint8_t req_key_[6] = {};
  uint32_t req_deadline_ = 0;
  McReq reply_kind_ = McReq::None;       // the last answer
  uint8_t reply_key_[6] = {};
  uint8_t reply_len_ = 0;
  uint8_t reply_buf_[MAX_PACKET_PAYLOAD] = {};
  uint32_t contacts_save_at_ = 0;   // 0 = nothing to save
  uint32_t history_saved_at_ = 0;
  int32_t self_lat_ = 0;   // degrees x 1e6; 0/0 = no position
  int32_t self_lon_ = 0;
  McCompanionSink* sink_ = nullptr;
  uint8_t send_scope_[16] = {};   // phone's override; zero = none
  static constexpr int kHeardMax = 16;
  ContactInfo* heard_ = nullptr;  // PSRAM, kHeardMax, newest first
  int heard_count_ = 0;
  // The last raw advert of recently heard contacts (RAM, PSRAM), for contact
  // export / share. Oldest entry replaced first.
  struct AdvertBlob {
    uint8_t key[PUB_KEY_SIZE];
    uint32_t stamp;
    uint8_t len;
    uint8_t data[MAX_TRANS_UNIT];
  };
  static constexpr int kAdvertBlobs = 32;
  AdvertBlob* blobs_ = nullptr;
  uint32_t blob_stamp_ = 0;
  static constexpr int kDiscoverMax = 16;
  McDiscovered discovered_[kDiscoverMax] = {};
  static constexpr int kLiveMax = 48;
  McLivePkt live_[kLiveMax] = {};
  int live_head_ = 0;   // next write
  int live_count_ = 0;
  uint32_t live_seq_ = 0;
  int16_t last_rssi_ = 0;
  void liveRecord(const mesh::Packet* pkt);
  int discovered_count_ = 0;
  uint32_t discover_tag_ = 0;
  uint32_t discover_seq_ = 0;
  McEchoTracker echo_;
  bool capturing_ = false;
  bool captured_ = false;
  uint32_t cap_fp_ = 0;
  bool cap_flood_ = false;
  uint8_t cap_count_ = 0;
  uint8_t cap_size_ = 0;
  uint8_t cap_path_[MAX_PATH_SIZE] = {};
};

extern McMesh& the_mesh;

// The board this runs on, as the phone app and the About pages show it.
const char* mcBoardName();
