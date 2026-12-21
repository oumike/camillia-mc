// SPDX-License-Identifier: GPL-3.0-or-later
// Timeout formulas from wadamesh src/MyMesh.cpp (GPL-3.0, ALLFATHER-BV/wadamesh).
#include "mc_mesh.h"
#include "mc_target.h"
#include <esp_heap_caps.h>
#include <new>

static constexpr uint32_t kSendTimeoutBaseMs = 500;
static constexpr float kFloodSendTimeoutFactor = 16.0f;
static constexpr float kDirectSendPerHopFactor = 6.0f;
static constexpr uint32_t kDirectSendPerHopExtraMs = 250;

McMesh::McMesh(mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng,
               mesh::RTCClock& rtc, mesh::PacketManager& mgr, mesh::MeshTables& tables)
    : BaseChatMesh(radio, ms, rng, rtc, mgr, tables) {}

void McMesh::begin() {
  BaseChatMesh::begin();
  self_id = mcNewIdentity();
  for (int i = 0; i < 10 && (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF); i++)
    self_id = mcNewIdentity();  // 0x00 and 0xFF are reserved path hashes
}

void McMesh::onDiscoveredContact(ContactInfo&, bool, uint8_t, const uint8_t*) {}
ContactInfo* McMesh::processAck(const uint8_t*) { return nullptr; }
void McMesh::onContactPathUpdated(const ContactInfo&) {}
void McMesh::onMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*) {}
void McMesh::onCommandDataRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*) {}
void McMesh::onCLICommandRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, char* reply) { reply[0] = 0; }
void McMesh::onSignedMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const uint8_t*, const char*) {}
void McMesh::onSendTimeout() {}
void McMesh::onChannelMessageRecv(const mesh::GroupChannel&, mesh::Packet*, uint32_t, const char*) {}
uint8_t McMesh::onContactRequest(const ContactInfo&, uint32_t, const uint8_t*, uint8_t, uint8_t*) { return 0; }
void McMesh::onContactResponse(const ContactInfo&, const uint8_t*, uint8_t) {}

uint32_t McMesh::calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const {
  return kSendTimeoutBaseMs + (kFloodSendTimeoutFactor * pkt_airtime_millis);
}

uint32_t McMesh::calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const {
  // path_len is packed: hash size in the top two bits, hop count in the rest.
  const uint8_t hops = path_len & 0x3F;
  return kSendTimeoutBaseMs +
         ((pkt_airtime_millis * kDirectSendPerHopFactor + kDirectSendPerHopExtraMs) * (hops + 1));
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
