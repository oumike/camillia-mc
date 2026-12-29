// SPDX-License-Identifier: GPL-3.0-or-later
// camillia-mc-gtk's contacts, and the login sessions with the repeaters and
// room servers among them, on the core thread (core_thread.h). The sessions
// are src/ui/31_repeater_room.inc's: a login lasts until Camillia restarts.
#include <Arduino.h>

#include <math.h>
#include <string.h>

#include <map>

#include "config_store.h"
#include "core_thread.h"
#include "global/gc_chat.h"
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"

namespace {

using corehost::NodeType;

constexpr uint32_t kPollMs = 2000;
constexpr int      kNeighbours = 12;
constexpr uint8_t  kNeighbourPrefix = 6;

bool     s_dirty = true;
uint32_t s_polledAt = 0;
bool     s_sent = false;
corehost::NodesChanged s_told;

std::map<uint64_t, int> s_logins;   // 1 guest, 2 admin
uint64_t s_loginPending = 0;

uint64_t s_server = 0;              // the window's
bool     s_serverDirty = false;
bool     s_serverSent = false;
bool     s_askNeighbours = false;   // once the status has come: one request at a time
corehost::ServerState s_serverTold;
std::string s_error, s_status, s_neighbours;

std::string hex(const uint8_t *p, size_t n) {
    static const char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(2 * n);
    for (size_t i = 0; i < n; i++) {
        out += kDigits[p[i] >> 4];
        out += kDigits[p[i] & 15];
    }
    return out;
}

double metres(int32_t latA, int32_t lonA, int32_t latB, int32_t lonB) {
    constexpr double kRad = M_PI / 180.0 / 1e6, kEarth = 6371000.0;
    const double a = latA * kRad, b = latB * kRad;
    const double sLat = sin((b - a) / 2), sLon = sin((lonB - lonA) * kRad / 2);
    const double h = sLat * sLat + cos(a) * cos(b) * sLon * sLon;
    return 2 * kEarth * asin(sqrt(h < 1 ? h : 1));
}

corehost::NodeInfo info(const ContactInfo &c, bool contact, const corehost::NodesChanged &all) {
    corehost::NodeInfo n;
    n.id = corehost::nodeOf(c.id.pub_key);
    n.name = std::string(c.name, strnlen(c.name, sizeof c.name));
    n.key = hex(c.id.pub_key, PUB_KEY_SIZE);
    if (n.name.empty()) n.name = n.key.substr(0, 12);
    n.type = c.type <= MC_TYPE_SENSOR ? (NodeType)c.type : NodeType::Unknown;
    n.contact = contact;
    n.favorite = (c.flags & 0x01) != 0;
    n.heard = c.lastmod;
    n.hops = mcPathHops(c.out_path_len);
    char buf[MAX_PATH_SIZE * 3 + 8];
    mcFormatRoute(c.out_path_len, buf, 16);
    n.route = buf;
    if (n.hops > 0) {
        mcFormatPath(c.out_path, c.out_path_len, buf, sizeof buf);
        n.path = buf;
    }
    n.latE6 = c.gps_lat;
    n.lonE6 = c.gps_lon;
    n.hasPosition = c.gps_lat != 0 || c.gps_lon != 0;
    if (n.hasPosition && all.selfHasPosition)
        n.distanceM = metres(all.selfLatE6, all.selfLonE6, c.gps_lat, c.gps_lon);
    n.telemBattery = (c.flags & (MC_TELEM_PERM_BASE << 1)) != 0;
    n.telemLocation = (c.flags & (MC_TELEM_PERM_LOC << 1)) != 0;
    n.telemEnvironment = (c.flags & (MC_TELEM_PERM_ENV << 1)) != 0;
    const auto it = s_logins.find(n.id);
    if (it != s_logins.end()) n.login = it->second;
    return n;
}

void sendNodes() {
    corehost::NodesChanged all;
    all.imperial = s_cfg.displayUnits != 0;
    all.selfHasPosition = the_mesh.selfPosition(all.selfLatE6, all.selfLonE6);
    ContactInfo c;
    const int n = the_mesh.contactCount();
    all.nodes.reserve(n);
    for (int i = 0; i < n; i++) {
        if (the_mesh.contactAt(i, c)) all.nodes.push_back(info(c, true, all));
    }
    const int heard = the_mesh.heardCount();
    for (int i = 0; i < heard; i++) {
        if (the_mesh.heardAt(i, c)) all.nodes.push_back(info(c, false, all));
    }
    if (s_sent && all == s_told) return;
    s_sent = true;
    s_told = all;
    corehost::push(std::move(all));
}

void askStatus() {
    uint8_t p[6];
    corehost::prefixOf(s_server, p);
    ContactInfo ci;
    s_askNeighbours = the_mesh.contactByPrefix(p, ci) && ci.type == MC_TYPE_REPEATER;
    s_status = the_mesh.requestStatus(p) ? "Asking\u2026" : "Could not send.";
    s_serverDirty = true;
}

void askNeighbours() {
    s_askNeighbours = false;
    uint8_t p[6];
    corehost::prefixOf(s_server, p);
    s_neighbours = the_mesh.requestNeighbours(p, kNeighbours, kNeighbourPrefix) ? "Asking\u2026" : "Could not send.";
}

// srvTakeStatus().
void takeStatus() {
    uint8_t p[6], buf[MAX_PACKET_PAYLOAD];
    corehost::prefixOf(s_server, p);
    ContactInfo ci;
    const bool room = the_mesh.contactByPrefix(p, ci) && ci.type == MC_TYPE_ROOM;
    const size_t n = the_mesh.serverReply(p, McReq::Status, buf, sizeof buf);
    McServerStatus st;
    char text[512];
    if (!mcParseServerStatus(buf, n, room, st)) {
        s_status = "Reply not understood.";
        return;
    }
    mcFormatServerStatus(st, text, sizeof text);
    s_status = text;
}

// srvTakeNeighbours().
void takeNeighbours() {
    uint8_t p[6], buf[MAX_PACKET_PAYLOAD];
    corehost::prefixOf(s_server, p);
    const size_t n = the_mesh.serverReply(p, McReq::Neighbours, buf, sizeof buf);
    McNeighbour nb[kNeighbours];
    uint16_t total = 0;
    const int count = mcParseNeighbours(buf, n, kNeighbourPrefix, nb, kNeighbours, &total);
    if (count <= 0) {
        s_neighbours = count < 0 ? "Reply not understood." : "None heard.";
        return;
    }
    s_neighbours.clear();
    for (int i = 0; i < count; i++) {
        ContactInfo ci;
        const std::string name = the_mesh.contactByPrefix(nb[i].prefix, ci) && ci.name[0]
                                     ? std::string(ci.name, strnlen(ci.name, sizeof ci.name))
                                     : hex(nb[i].prefix, 4);
        char ago[16], snr[12];
        mcFormatDuration(nb[i].heard_ago, ago, sizeof ago);
        mcFormatSnrQ4(nb[i].snr_q4, snr, sizeof snr);
        s_neighbours += (i ? "\n" : "") + name + "\n    " + snr + " dB, " + ago + " ago";
    }
    if (total > count) s_neighbours += "\n+" + std::to_string(total - count) + " more";
}

void sendServer() {
    uint8_t p[6];
    corehost::prefixOf(s_server, p);
    corehost::ServerState s;
    s.id = s_server;
    ContactInfo ci;
    if (the_mesh.contactByPrefix(p, ci)) {
        s.name = std::string(ci.name, strnlen(ci.name, sizeof ci.name));
        s.type = (NodeType)ci.type;
    }
    s.loggingIn = s_loginPending == s_server;
    const auto it = s_logins.find(s_server);
    if (it != s_logins.end()) s.login = it->second;
    s.error = s_error;
    s.status = s_status;
    s.neighbours = s_neighbours;
    // A room's thread is its posts, shown as a conversation; the terminal is
    // the repeaters'.
    if (s.type == NodeType::Repeater) {
        const McThreadKey key = McMesh::dmKey(p);
        static ChatMsg m;
        const int count = chatMsgCount(key);
        for (int i = 0; i < count; i++) {
            if (chatMsgAt(key, i, m)) s.lines.push_back({m.outgoing, m.body(), corehost::clockText(m.ts)});
        }
        if (chatUnread(key) > 0) chatMarkRead(key);
    }
    if (s_serverSent && s == s_serverTold) return;
    s_serverSent = true;
    s_serverTold = s;
    corehost::push(std::move(s));
}

}  // namespace

void nodestore::dirty() {
    s_dirty = true;
}

void nodestore::event(const McEvent &ev) {
    switch (ev.type) {
    case McEvt::ContactChanged:
    case McEvt::ContactRemoved:
    case McEvt::PathChanged:
        s_dirty = true;
        s_serverDirty = true;
        break;
    case McEvt::MsgAdded:
        if (!ev.key.is_channel) s_serverDirty = true;
        break;
    case McEvt::LoginResult: {
        const uint64_t id = corehost::nodeOf(ev.key.pub_prefix);
        if (id != s_loginPending) break;
        s_loginPending = 0;
        s_serverDirty = s_dirty = true;
        if (!(ev.arg & 1)) {
            if (id == s_server) s_error = "Login failed: wrong password, or the server is out of reach.";
            break;
        }
        s_logins[id] = (ev.arg & 2) ? 2 : 1;
        if (id == s_server) {
            s_error.clear();
            askStatus();
        }
        break;
    }
    case McEvt::ServerReply: {
        if (!s_server || corehost::nodeOf(ev.key.pub_prefix) != s_server) break;
        const McReq kind = (McReq)ev.seq;
        if (kind == McReq::Status) {
            if (ev.arg) takeStatus();
            else s_status = "No reply.";
            if (s_askNeighbours) askNeighbours();
        } else if (kind == McReq::Neighbours) {
            if (ev.arg) takeNeighbours();
            else s_neighbours = "No reply.";
        }
        s_serverDirty = true;
        break;
    }
    default:
        break;
    }
}

void nodestore::openServer(uint64_t node) {
    if (node != s_server) {
        s_error.clear();
        s_status.clear();
        s_neighbours.clear();
        s_askNeighbours = false;
    }
    s_server = node;
    s_serverSent = false;
    s_serverDirty = true;
    if (node && s_logins.count(node) && s_status.empty()) askStatus();
}

void nodestore::login(uint64_t node, const std::string &password) {
    uint8_t p[6];
    corehost::prefixOf(node, p);
    s_error.clear();
    if (the_mesh.login(p, password.c_str())) s_loginPending = node;
    else s_error = "The radio could not send the login.";
    s_serverDirty = true;
}

void nodestore::refreshServer(uint64_t node) {
    if (node == s_server && node) askStatus();
}

void nodestore::sendCommand(uint64_t node, const std::string &line) {
    uint8_t p[6];
    corehost::prefixOf(node, p);
    s_error = the_mesh.sendCli(p, line.c_str()) ? "" : "The radio could not send the command.";
    s_serverDirty = true;
}

void nodestore::service(uint32_t now) {
    if (s_server && s_serverDirty) {
        s_serverDirty = false;
        sendServer();
    }
    // A busy mesh changes its contacts often: once a second is enough, and
    // the poll catches what sends no event, the heard nodes and this node's
    // position.
    if (now - s_polledAt < (s_dirty ? 1000 : kPollMs) && s_sent) return;
    s_polledAt = now;
    s_dirty = false;
    sendNodes();
}
