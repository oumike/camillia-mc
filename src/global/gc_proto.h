// SPDX-License-Identifier: GPL-3.0-or-later
// The Global channel's wire format and rules, trimmed from camillia-mt
// (mesh_proto.cpp, global_channel.cpp; same author, GPL-3.0). Global is an
// internet-only chat on a fixed MQTT broker, shared with camillia-mt, and it
// speaks Meshtastic's format: a Data protobuf, AES-256-CTR, in a
// ServiceEnvelope. It never touches the mesh or the radio.
// Plain C++ (no Arduino), so it runs under the host tests.
#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr const char* kGcHost = "mqtt.sumat.org";
constexpr uint16_t kGcPort = 1883;  // plain TCP
constexpr const char* kGcUser = "meshdev";
constexpr const char* kGcPass = "large4cats";
constexpr const char* kGcChannel = "Global";

// Text we send, in bytes: what camillia-mt accepts.
constexpr size_t kGcSendCap = 200;
// Text we keep, in bytes: the most a Meshtastic packet can carry is less.
constexpr size_t kGcTextMax = 240;
constexpr size_t kGcNameMax = 31;
constexpr size_t kGcEnvelopeMax = 400;
constexpr size_t kGcTopicMax = 64;

struct GcIncoming {
  enum class Kind : uint8_t { Text, Name };
  Kind kind;
  uint32_t from;
  uint32_t id;
  uint32_t react_to;  // Text: not 0 when it is a reaction to that message
  char text[kGcTextMax + 1];  // Text: the message. Name: the sender's name.
};

// Our node ID on Global: from the MeshCore public key, so it lasts as long as
// the identity. Never the MAC-derived ID camillia-mt gives the same hardware,
// whose public key other nodes may already have pinned.
uint32_t gcNodeId(const uint8_t* pub_key, size_t len);

// "<root>/2/e/Global/!<node>" and "<root>/2/e/Global/#". False if cut short.
bool gcPublishTopic(char* out, size_t cap, uint32_t node);
bool gcSubscribeTopic(char* out, size_t cap);

// Whole ServiceEnvelopes, ready to publish; 0 when it does not fit, or the
// text is empty or over kGcSendCap. With react_to, the text is an emoji
// reacting to the message of that ID.
size_t gcEncodeText(uint32_t from, uint32_t id, const char* text, uint8_t* out, size_t cap,
                    uint32_t react_to = 0);
size_t gcEncodeName(uint32_t from, uint32_t id, const char* name, uint8_t* out, size_t cap);

// A ServiceEnvelope off the broker. False for anything that is not a text or a
// name on Global from someone else: our own echoes, plaintext, other channels
// or keys, other ports, malformed input.
bool gcDecode(const uint8_t* buf, size_t len, uint32_t my_node, GcIncoming& out);

// Our name goes out on each connect, then every kGcAnnounceMs.
constexpr uint32_t kGcAnnounceMs = 3UL * 60UL * 60UL * 1000UL;
bool gcAnnounceDue(bool just_connected, bool ever_sent, uint32_t now, uint32_t last);

// AES-256-CTR with a big-endian counter in the last bytes; in == out is fine.
void gcAes256Ctr(const uint8_t key[32], const uint8_t iv[16], const uint8_t* in, uint8_t* out,
                 size_t len);
