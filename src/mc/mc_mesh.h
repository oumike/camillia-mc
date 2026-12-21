// SPDX-License-Identifier: GPL-3.0-or-later
// McMesh: the BaseChatMesh subclass that runs MeshCore for the UI (the job
// wadamesh's MyMesh does). Only src/mc/ includes meshcomod headers.
#pragma once

#include <Mesh.h>
#include <helpers/BaseChatMesh.h>

class McMesh : public BaseChatMesh {
 public:
  McMesh(mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng,
         mesh::RTCClock& rtc, mesh::PacketManager& mgr, mesh::MeshTables& tables);

  void begin();
  const mesh::LocalIdentity& identity() const { return self_id; }

 protected:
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
};

extern McMesh& the_mesh;
