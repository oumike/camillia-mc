// SPDX-License-Identifier: GPL-3.0-or-later
// Global, the internet-only channel shared with camillia-mt: its history and
// connection, and the calls that let the chat screens and the web page treat
// it as one more thread. Its key is McMesh::channelKey(CHAN_GLOBAL), which is
// no mesh slot. loop() task only.
#pragma once

#include "global/gc_proto.h"
#include "global/gc_store.h"
#include "mc/mc_store.h"

// A message of either kind. Global's text is longer than McMsg::text holds, so
// read it through body().
struct ChatMsg : McMsg {
  bool global = false;
  char long_text[kGcTextMax + 1];
  // Global only: what a reaction names the message by, and those it has.
  static constexpr int kMaxReactions = 6;
  uint32_t global_id = 0;
  int reaction_n = 0;
  GcReactionCount reaction[kMaxReactions];
  const char* body() const { return global ? long_text : text; }
};

// Loads the history; call once LittleFS and the mesh's settings are up.
void gcBegin();
// Runs the connection and the saving. True when Global's thread changed;
// new_message when that was someone's message, not a name or a reaction.
bool gcService(bool& new_message);
void gcSaveNow();
bool gcEnabled();
bool gcConnected();

bool chatIsGlobal(const McThreadKey& key);
int chatMsgCount(const McThreadKey& key);
bool chatMsgAt(const McThreadKey& key, int idx, ChatMsg& out);  // 0 = oldest
int chatUnread(const McThreadKey& key);
void chatMarkRead(const McThreadKey& key);
// Channels and Global only; the most bytes one message may carry.
size_t chatTextCap(const McThreadKey& key);
bool chatSend(const McThreadKey& key, const char* text);
// Sends an emoji on Global as a reaction to a message (ChatMsg::global_id).
bool chatReact(uint32_t global_id, const char* emoji);
