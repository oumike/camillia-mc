// SPDX-License-Identifier: GPL-3.0-or-later
// camillia-mc-gtk's channels, conversations and messages, on the core thread
// (core_thread.h), read from the mesh's own store (McMesh) and Global's
// (src/global/gc_chat.h).
#include <Arduino.h>

#include <string.h>

#include <algorithm>

#include "config.h"
#include "config_store.h"
#include "core_thread.h"
#include "global/gc_chat.h"
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"

namespace {

using corehost::ConversationId;

constexpr uint32_t kPollMs = 1000;   // for what sends no event: the web page's changes

bool           s_haveView = false;
bool           s_visible = false;
ConversationId s_view;
bool           s_viewDirty = false;
bool           s_listsDirty = true;
uint32_t       s_polledAt = 0;
// A conversation opened before it has a message, listed all the same.
bool           s_haveOpened = false;
uint64_t       s_opened = 0;
bool           s_listed = false;
std::vector<corehost::ChannelInfo> s_channels;
std::vector<corehost::DirectInfo>  s_directs;

std::string fixed(const char *s, size_t cap) { return std::string(s, strnlen(s, cap)); }

// dmIsTerminal() (src/ui/21_dm.inc): a repeater's thread is a terminal, not a
// conversation.
bool isTerminal(const McThreadKey &key) {
    ContactInfo ci;
    if (the_mesh.contactByPrefix(key.pub_prefix, ci)) return ci.type == MC_TYPE_REPEATER;
    static ChatMsg m;
    const int count = chatMsgCount(key);
    for (int i = 0; i < count; i++) {
        if (chatMsgAt(key, i, m) && m.outgoing && m.ack == McAck::None) return true;
    }
    return false;
}

corehost::DirectInfo directInfo(const uint8_t *prefix) {
    corehost::DirectInfo d;
    d.id = corehost::nodeOf(prefix);
    ContactInfo ci;
    if (the_mesh.contactByPrefix(prefix, ci)) {
        d.name = fixed(ci.name, sizeof ci.name);
        d.type = (corehost::NodeType)ci.type;
        d.favorite = (ci.flags & 0x01) != 0;
    }
    if (d.name.empty()) {
        char hex[13];
        for (int i = 0; i < 6; i++) snprintf(hex + 2 * i, 3, "%02x", prefix[i]);
        d.name = hex;
    }
    d.unread = chatUnread(McMesh::dmKey(prefix));
    return d;
}

std::vector<corehost::ChannelInfo> channelList() {
    std::vector<corehost::ChannelInfo> out;
#if GLOBAL_CHANNEL_ENABLED
    if (gcEnabled()) {
        corehost::ChannelInfo c;
        c.index = CHAN_GLOBAL;
        c.name = "Global";
        c.global = true;
        c.connected = gcConnected();
        c.unread = chatUnread(McMesh::channelKey(CHAN_GLOBAL));
        out.push_back(std::move(c));
    }
#endif
    ChannelDetails d;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        if (!the_mesh.channelAt(i, d) || !d.name[0]) continue;
        corehost::ChannelInfo c;
        c.index = i;
        c.name = fixed(d.name, sizeof d.name);
        c.unread = chatUnread(McMesh::channelKey((uint8_t)i));
        out.push_back(std::move(c));
    }
    return out;
}

std::vector<corehost::DirectInfo> directList() {
    std::vector<corehost::DirectInfo> out;
    static McThreadKey keys[McStore::kMaxThreads];
    const int n = the_mesh.dmThreads(keys, McStore::kMaxThreads);
    for (int i = 0; i < n; i++) {
        if (isTerminal(keys[i])) continue;
        out.push_back(directInfo(keys[i].pub_prefix));
        if (s_haveOpened && out.back().id == s_opened) s_haveOpened = false;   // it has a thread now
    }
    if (s_haveOpened) {
        uint8_t p[6];
        corehost::prefixOf(s_opened, p);
        ContactInfo ci;
        if (the_mesh.contactByPrefix(p, ci)) out.insert(out.begin(), directInfo(p));
        else s_haveOpened = false;
    }
    return out;
}

void sendLists() {
    auto channels = channelList();
    if (!s_listed || !(channels == s_channels)) {
        s_channels = channels;
        corehost::push(corehost::ChannelsChanged{std::move(channels)});
    }
    auto directs = directList();
    if (!s_listed || !(directs == s_directs)) {
        s_directs = directs;
        corehost::push(corehost::DirectsChanged{std::move(directs)});
    }
    s_listed = true;
}

void sendHistory() {
    const McThreadKey key = corehost::keyOf(s_view);
    corehost::ChatHistory h;
    h.conv = s_view;
    h.cap = key.is_channel ? chatTextCap(key) : the_mesh.directTextCap();
    static ChatMsg m;
    const int count = chatMsgCount(key);
    h.messages.reserve(count);
    for (int i = 0; i < count; i++) {
        if (!chatMsgAt(key, i, m)) continue;
        corehost::ChatMessage c;
        c.seq = m.seq;
        c.mine = m.outgoing;
        c.sender = fixed(m.sender, sizeof m.sender);
        c.text = m.body();
        c.epoch = m.ts;
        c.clock = corehost::clockText(m.ts);
        c.ack = (corehost::ChatMessage::Ack)(int)m.ack;
        c.hops = m.hops == 0xFF ? -1 : m.hops;
        c.globalId = m.global_id;
        if (m.outgoing && !m.global) {
            c.repeats = m.rpt_n;
            const int kept = std::min<int>(m.rpt_n, McStore::kMaxRepeaterIds);
            for (int r = 0; r < kept; r++) {
                char name[40];
                the_mesh.hopName(m.rpt[r], m.rpt_sz, name, sizeof name);
                c.repeaters.push_back(name);
            }
        }
        for (int r = 0; r < m.reaction_n; r++) c.reactions.push_back({m.reaction[r].emoji, (int)m.reaction[r].n});
        h.messages.push_back(std::move(c));
    }
    int fresh = chatUnread(key);
    for (auto it = h.messages.rbegin(); it != h.messages.rend() && fresh > 0; ++it) {
        if (it->mine) continue;
        it->fresh = true;
        fresh--;
    }
    corehost::push(std::move(h));
    if (s_visible && chatUnread(key) > 0) {
        chatMarkRead(key);
        s_listsDirty = true;
    }
}

}  // namespace

void chatstore::dirty() {
    s_listsDirty = true;
    s_viewDirty = true;
}

void chatstore::event(const McEvent &ev) {
    s_listsDirty = true;
    switch (ev.type) {
    case McEvt::MsgAdded: {
        s_viewDirty = true;
        if (!ev.arg) break;
        static ChatMsg m;
        for (int i = chatMsgCount(ev.key) - 1; i >= 0; i--) {
            if (!chatMsgAt(ev.key, i, m)) continue;
            if (m.seq != ev.seq) continue;
            corehost::TextReceived t;
            t.text = m.body();
            t.sender = fixed(m.sender, sizeof m.sender);
            if (ev.key.is_channel) {
                t.conv = {false, ev.key.channel_idx};
                ChannelDetails d;
                if (the_mesh.channelAt(ev.key.channel_idx, d)) t.title = fixed(d.name, sizeof d.name);
            } else {
                const auto who = directInfo(ev.key.pub_prefix);
                t.conv = {true, who.id};
                t.title = who.name;
                if (who.type != corehost::NodeType::Room) t.sender.clear();
            }
            if (!cfgAlertMuted(s_cfg.msgAlertSound)) corehost::push(std::move(t));
            break;
        }
        break;
    }
    case McEvt::AckChanged:
    case McEvt::ContactRemoved:
    case McEvt::ChannelsChanged:
        s_viewDirty = true;
        break;
    default:
        break;
    }
}

void chatstore::globalMessage() {
#if GLOBAL_CHANNEL_ENABLED
    if (cfgAlertMuted(s_cfg.msgAlertSound)) return;
    const McThreadKey key = McMesh::channelKey(CHAN_GLOBAL);
    static ChatMsg m;
    for (int i = chatMsgCount(key) - 1; i >= 0; i--) {
        if (!chatMsgAt(key, i, m) || m.outgoing) continue;
        corehost::TextReceived t;
        t.conv = {false, CHAN_GLOBAL};
        t.title = "Global";
        t.sender = fixed(m.sender, sizeof m.sender);
        t.text = m.body();
        corehost::push(std::move(t));
        return;
    }
#endif
}

void chatstore::setView(const ConversationId &conv, bool visible) {
    if (s_haveView && conv == s_view && visible == s_visible) return;
    s_viewDirty = s_viewDirty || !s_haveView || conv != s_view || visible;
    s_haveView = true;
    s_view = conv;
    s_visible = visible;
}

void chatstore::send(const corehost::SendRequest &req) {
    corehost::SendResult r;
    r.id = req.id;
    r.conv = req.conv;
    const McThreadKey key = corehost::keyOf(req.conv);
    if (req.reactTo) {
        if (!chatReact(req.reactTo, req.text.c_str())) r.error = "The reaction could not be sent: Global is not connected.";
    } else if (!req.conv.direct) {
        if (!chatSend(key, req.text.c_str())) {
            r.error = chatIsGlobal(key) ? "The message could not be sent: Global is not connected."
                                        : "The radio could not send the message.";
        }
    } else {
        ContactInfo ci;
        if (!the_mesh.contactByPrefix(key.pub_prefix, ci)) r.error = "This node is no longer a contact.";
        else if (!(ci.type == MC_TYPE_ROOM ? the_mesh.sendRoomPost(key.pub_prefix, req.text.c_str())
                                           : the_mesh.sendDirectText(key.pub_prefix, req.text.c_str())))
            r.error = "The radio could not send the message.";
    }
    dirty();
    // The history that shows it goes before the answer.
    if (s_haveView) {
        s_viewDirty = false;
        sendHistory();
    }
    corehost::push(std::move(r));
}

void chatstore::openDirect(uint64_t node) {
    for (const auto &d : s_directs) {
        if (d.id == node) return;
    }
    s_haveOpened = true;
    s_opened = node;
    sendLists();
}

int chatstore::unread() {
    int n = 0;
    for (const auto &c : s_channels) n += c.unread;
    for (const auto &d : s_directs) n += d.unread;
    return n;
}

void chatstore::service(uint32_t now) {
    if (s_viewDirty && s_haveView) {
        s_viewDirty = false;
        sendHistory();
    }
    if (!s_listsDirty && now - s_polledAt < kPollMs) return;
    s_polledAt = now;
    s_listsDirty = false;
    sendLists();
}
