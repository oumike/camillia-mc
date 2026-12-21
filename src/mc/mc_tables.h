// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <helpers/SimpleMeshTables.h>

// SimpleMeshTables that tells McMesh which packets it marks seen: meshcomod
// marks each packet it sends, which is where McMesh fingerprints its texts.
class McTables : public SimpleMeshTables {
 public:
  using Hook = void (*)(void* ctx, const mesh::Packet* pkt);
  void setHook(Hook hook, void* ctx) {
    hook_ = hook;
    ctx_ = ctx;
  }
  void markSeen(const mesh::Packet* packet) override {
    SimpleMeshTables::markSeen(packet);
    if (hook_) hook_(ctx_, packet);
  }

 private:
  Hook hook_ = nullptr;
  void* ctx_ = nullptr;
};
