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
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "mc/mc_contact_util.h"
#include "mc/mc_datastore.h"
#include "mc/mc_prefs.h"
#include "mc/mc_radio.h"
#include "mc/mc_store.h"

class McMesh : public BaseChatMesh {
 public:
  McMesh(mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng,
         mesh::RTCClock& rtc, mesh::PacketManager& mgr, mesh::MeshTables& tables);

  void begin();
  void loop();
  const mesh::LocalIdentity& identity() const { return self_id; }

  // --- The UI's whole interface to the mesh ---
  bool sendChannelText(uint8_t ch_idx, const char* text);
  // False, with nothing stored, when the contact is gone or the radio refused
  // the packet, so the composer can keep the text.
  bool sendDirectText(const uint8_t pub_prefix[6], const char* text);
  bool sendAdvert(bool flood);
  bool resetPath(const uint8_t pub_prefix[6]);
  int contactCount();
  bool contactAt(int idx, ContactInfo& out);
  bool contactByPrefix(const uint8_t pub_prefix[6], ContactInfo& out);
  // Favourite is ContactInfo flags bit 0 (meshcomod's isFav()).
  bool setFavourite(const uint8_t pub_prefix[6], bool fav);
  // Removes the contact and its DM thread.
  bool deleteContact(const uint8_t pub_prefix[6]);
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
  bool login(const uint8_t pub_prefix[6], const char* password);  // repeater / room
  // History, read under the mutex (copies out; never a pointer into the ring).
  int msgCount(const McThreadKey& key);
  bool msgAt(const McThreadKey& key, int idx, McMsg& out);
  int unread(const McThreadKey& key);
  void markRead(const McThreadKey& key);
  size_t channelTextCap();
  // Bytes one direct message carries (meshcomod MAX_TEXT_LEN).
  size_t directTextCap() const { return MAX_TEXT_LEN; }
  void nodeName(char* out, size_t cap);
  // Our own position, degrees x 1e6 as in adverts; 0/0 clears it. Fed from
  // the GPS by loop(); kept in RAM only, so a reboot starts without one.
  void setSelfPosition(int32_t lat_e6, int32_t lon_e6);
  bool selfPosition(int32_t& lat_e6, int32_t& lon_e6);
  // Whether sendAdvert() carries the self position (default off). Saved.
  bool shareLocation();
  bool setShareLocation(bool on);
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

  static McThreadKey dmKey(const uint8_t* pub_key);
  static McThreadKey channelKey(uint8_t idx);

 protected:
  bool shouldOverwriteWhenFull() const override { return true; }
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

 private:
  class Lock {
   public:
    explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTakeRecursive(m_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGiveRecursive(m_); }
   private:
    SemaphoreHandle_t m_;
  };

  void addIncoming(const McThreadKey& key, const char* sender, uint32_t ts, uint8_t hops, const char* text);
  void resendDue();
  void saveHistory(bool force);
  void applyRadio();
  int configuredChannelIdx(const mesh::GroupChannel& ch);

  SemaphoreHandle_t mu_;
  McStore store_;
  McDataStore ds_;
  McPrefs prefs_{};
  bool prefs_loaded_ = false;
  uint8_t* history_buf_ = nullptr;
  uint32_t pending_login_ = 0;
  uint32_t contacts_save_at_ = 0;   // 0 = nothing to save
  uint32_t history_saved_at_ = 0;
  int32_t self_lat_ = 0;   // degrees x 1e6; 0/0 = no position
  int32_t self_lon_ = 0;
};

extern McMesh& the_mesh;
