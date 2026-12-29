// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The core side's own interface: everything here runs on the core thread
// (core_host.cpp).
#include <functional>
#include <string>
#include <vector>

#include "core_host.h"
#include "mc/mc_events.h"
#include "mc/mc_store.h"

namespace corehost {
void push(CoreEvent ev);
void post(std::function<void()> fn);
inline void note(std::string text, bool error = false) { push(Notice{std::move(text), error}); }

McThreadKey keyOf(const ConversationId &conv);
uint64_t nodeOf(const uint8_t *prefix);          // the first 6 bytes
void prefixOf(uint64_t node, uint8_t out[6]);
std::string clockText(uint32_t epoch);           // "" without a valid one
}  // namespace corehost

// The channels, conversations and messages.
namespace chatstore {
void event(const McEvent &ev);
void globalMessage();                            // one came in on Global
void setView(const corehost::ConversationId &conv, bool visible);
void send(const corehost::SendRequest &req);
void openDirect(uint64_t node);
void dirty();
int unread();
void service(uint32_t now);
}  // namespace chatstore

// The contacts, and the servers among them.
namespace nodestore {
void event(const McEvent &ev);
void dirty();
void service(uint32_t now);
void openServer(uint64_t node);
void login(uint64_t node, const std::string &password);
void refreshServer(uint64_t node);
void sendCommand(uint64_t node, const std::string &line);
}  // namespace nodestore

// Preferences, the theme, web config and Home.
namespace settingsstore {
void service(uint32_t now);
void set(const corehost::SettingChange &change);
void saveChannel(const corehost::ChannelSetting &c);
void deleteChannel(int slot);
corehost::ThemeChanged theme();
}  // namespace settingsstore

namespace webhost {
const char *setEnabled(bool on);                 // why not, or null
void service();
}  // namespace webhost

// The Tools window: the charts, the live feed and discovery.
namespace toolstore {
void open();
void close();
void clearLive();
void discover();
void service(uint32_t now);
int samples(int which, float *out, int cap);     // WEBCFG_CHART_*
bool last(int which, float &out);
}  // namespace toolstore

namespace mapstore {
void request(uint32_t token, std::vector<corehost::MapTileKey> tiles);
void cancel(uint32_t token);
void service();
}  // namespace mapstore
