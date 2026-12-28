// SPDX-License-Identifier: GPL-3.0-or-later
// Mesh -> UI notifications. McMesh posts from the mesh task; the UI drains them
// on the LVGL task and then reads state through McMesh's locked helpers.
#pragma once

#include <stdint.h>
#include "mc/mc_store.h"

enum class McEvt : uint8_t {
  MsgAdded,         // key, seq, arg 1 if it should alert: not ours, not a CLI reply
  AckChanged,       // key, seq 0, arg = the ACK code
  ContactChanged,   // key = the contact's DM key, arg 1 if new
  ContactRemoved,   // key = the evicted contact's DM key
  PathChanged,      // key = the contact's DM key
  LoginResult,      // key = the server's DM key, arg bit 0 ok, bit 1 admin
  ServerReply,      // key = the server's DM key, seq = McReq, arg 1 answered / 0 no reply
  ChannelsChanged,
  RadioStatus,      // arg 1 up / 0 failed
};

struct McEvent {
  McEvt type;
  McThreadKey key;
  uint32_t seq;
  int32_t arg;
};

bool mcPostEvent(const McEvent& ev);  // never blocks; false (dropped) when full
bool mcPollEvent(McEvent& out);       // false when empty
