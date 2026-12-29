// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The one header camillia-mc-gtk's two halves share. The core side
// (core_host.cpp and the *_store.cpp files) is compiled with the firmware
// sources against the Arduino shims and runs the mesh on a thread of its own;
// the GTK side is compiled without them. The core says what happened with
// CoreEvents, taken on the GTK main loop with takeEvents(); the GTK side asks
// for things with the functions at the end, which may be called from any
// thread. Everything passed is a copy.
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace corehost {

// A channel by its slot, or a contact by the first 6 bytes of its public key,
// the first of them highest.
struct ConversationId {
    bool     direct = false;
    uint64_t id = 0;
    bool operator==(const ConversationId &o) const { return direct == o.direct && id == o.id; }
    bool operator!=(const ConversationId &o) const { return !(*this == o); }
    bool operator<(const ConversationId &o) const { return direct != o.direct ? direct < o.direct : id < o.id; }
};

// mc_contact_util.h's MC_TYPE_*.
enum class NodeType { Unknown = 0, Chat = 1, Repeater = 2, Room = 3, Sensor = 4 };

// ── Core to GTK ──────────────────────────────────────────────────────────────

struct BootStep {
    std::string text;
};

struct Started {
    std::string self;
    bool        radioReady = false;
};

struct ChatMessage {
    enum class Ack { None, Pending, Delivered, Failed };
    struct Reaction {
        std::string emoji;
        int         count = 0;
        bool operator==(const Reaction &o) const { return emoji == o.emoji && count == o.count; }
    };
    uint32_t    seq = 0;       // the store's, the same in every history
    bool        mine = false;
    bool        fresh = false;   // not yet read
    std::string sender;
    std::string text;
    uint32_t    epoch = 0;     // 0: its sender had no clock
    std::string clock;         // the time, as the Clock setting writes it
    Ack         ack = Ack::None;
    int         hops = -1;     // -1: not known
    int         repeats = 0;   // repeaters heard passing it on
    std::vector<std::string> repeaters;   // the names of those kept
    uint32_t    globalId = 0;  // on Global: what a reaction names; 0 elsewhere
    std::vector<Reaction> reactions;
};

struct ChatHistory {
    ConversationId conv;
    size_t         cap = 0;    // bytes one message holds
    std::vector<ChatMessage> messages;   // oldest first
};

struct ChannelInfo {
    int         index = 0;
    std::string name;
    int         unread = 0;
    bool        global = false;      // the Global channel: over the internet
    bool        connected = false;   // Global: to its server
    bool operator==(const ChannelInfo &o) const {
        return index == o.index && name == o.name && unread == o.unread && global == o.global &&
               connected == o.connected;
    }
};
struct ChannelsChanged {
    std::vector<ChannelInfo> channels;
};

struct DirectInfo {
    uint64_t    id = 0;
    std::string name;
    NodeType    type = NodeType::Unknown;   // Unknown: no longer a contact
    int         unread = 0;
    bool        favorite = false;
    bool operator==(const DirectInfo &o) const {
        return id == o.id && name == o.name && type == o.type && unread == o.unread && favorite == o.favorite;
    }
};
// The conversations with contacts, newest first.
struct DirectsChanged {
    std::vector<DirectInfo> directs;
};

// A message that arrived and should alert.
struct TextReceived {
    ConversationId conv;
    std::string    title;    // the channel's or the contact's name
    std::string    sender;   // empty in a conversation with a person
    std::string    text;
};

struct SendRequest {
    uint32_t       id = 0;
    ConversationId conv;
    std::string    text;
    uint32_t       reactTo = 0;   // on Global: the message `text`, an emoji, answers
};
struct SendResult {
    uint32_t       id = 0;
    ConversationId conv;
    std::string    error;   // empty: sent
};

// A contact, or a node heard whose advert was not added to the contacts.
struct NodeInfo {
    uint64_t    id = 0;
    std::string name;
    std::string key;             // hex
    NodeType    type = NodeType::Unknown;
    bool        contact = true;  // false: only heard
    bool        favorite = false;
    uint32_t    heard = 0;       // by our clock
    int         hops = -1;       // -1: no path known, so messages flood
    std::string route;           // "2 hops", "Direct", "Flood"
    std::string path;            // the repeaters on it, in hex
    bool        hasPosition = false;
    int32_t     latE6 = 0, lonE6 = 0;
    double      distanceM = -1;  // from here; -1: not known
    bool        telemBattery = false, telemLocation = false, telemEnvironment = false;   // it may ask for
    int         login = 0;       // servers: 0 not logged in, 1 guest, 2 admin
    bool operator==(const NodeInfo &o) const {
        return id == o.id && name == o.name && key == o.key && type == o.type && contact == o.contact &&
               favorite == o.favorite && heard == o.heard && hops == o.hops && route == o.route && path == o.path &&
               hasPosition == o.hasPosition && latE6 == o.latE6 && lonE6 == o.lonE6 && distanceM == o.distanceM &&
               telemBattery == o.telemBattery && telemLocation == o.telemLocation &&
               telemEnvironment == o.telemEnvironment && login == o.login;
    }
};
struct NodesChanged {
    std::vector<NodeInfo> nodes;
    bool    selfHasPosition = false;
    int32_t selfLatE6 = 0, selfLonE6 = 0;
    bool    imperial = false;
    bool operator==(const NodesChanged &o) const {
        return nodes == o.nodes && selfHasPosition == o.selfHasPosition && selfLatE6 == o.selfLatE6 &&
               selfLonE6 == o.selfLonE6 && imperial == o.imperial;
    }
};

// The repeater or room server openServer() named.
struct ServerState {
    struct Line {
        bool        mine = false;
        std::string text;
        std::string clock;
        bool operator==(const Line &o) const { return mine == o.mine && text == o.text && clock == o.clock; }
    };
    uint64_t    id = 0;
    std::string name;
    NodeType    type = NodeType::Unknown;
    bool        loggingIn = false;
    int         login = 0;         // 0 no, 1 guest, 2 admin
    std::string error;             // the last login's or command's
    std::string status;
    std::string neighbours;        // repeaters only
    std::vector<Line> lines;       // the terminal's, oldest first
    bool operator==(const ServerState &o) const {
        return id == o.id && name == o.name && type == o.type && loggingIn == o.loggingIn && login == o.login &&
               error == o.error && status == o.status && neighbours == o.neighbours && lines == o.lines;
    }
};

// What came of something asked for, to be said in the window.
struct Notice {
    std::string text;
    bool        error = false;
};

// Preferences, as a list the window builds its pages from.
struct Setting {
    enum class Kind { Toggle, Choice, Text, Info, Action };
    // What an Action's button opens in place of acting. The file ones carry
    // the path back in SettingChange::text.
    enum class Opens { Nothing, Channel, ExportConfig, ImportConfig };
    int         id = 0;
    std::string page, group, title, subtitle;
    Kind        kind = Kind::Info;
    bool        on = false;             // Toggle
    std::vector<std::string> options;   // Choice
    int         index = -1;             // Choice: -1: none of them, see value
    std::string value;                  // Text, Info, Action, and a Choice off its list
    std::string action;                 // Action: its button
    Opens       opens = Opens::Nothing;
    int         slot = -1;              // Opens::Channel: -1 for a new one
    std::string placeholder;            // Text: what empty means
    size_t      maxBytes = 0;           // Text: 0 for no limit
    bool        restarts = false;       // Camillia restarts to apply it
    std::string warning;                // agreed to before a change
    bool        enabled = true;
    std::string disabledWhy;
    bool operator==(const Setting &o) const {
        return id == o.id && page == o.page && group == o.group && title == o.title && subtitle == o.subtitle &&
               kind == o.kind && on == o.on && options == o.options && index == o.index && value == o.value &&
               action == o.action && opens == o.opens && slot == o.slot && placeholder == o.placeholder &&
               maxBytes == o.maxBytes && restarts == o.restarts && warning == o.warning && enabled == o.enabled &&
               disabledWhy == o.disabledWhy;
    }
    bool operator!=(const Setting &o) const { return !(*this == o); }
};
struct SettingsChanged {
    std::vector<Setting> settings;
};
struct SettingChange {
    int         id = 0;
    bool        on = false;    // Toggle
    int         index = -1;    // Choice
    std::string text;          // Text, and a file's path
    bool        withKey = false;   // ExportConfig: the private key too
};
struct SettingResult {
    int         id = 0;
    std::string error;   // empty: made
};

struct ChannelSetting {
    enum class Kind { Public, Hashtag, Private };   // mc_channel_util.h's McChanKind
    int         slot = -1;     // -1: a new one
    std::string name;
    Kind        kind = Kind::Private;
    std::string key;           // base64; hex is taken too
};
struct ChannelSettingsChanged {
    std::vector<ChannelSetting> channels;
};
struct ChannelResult {
    int         slot = -1;
    std::string error;
};

struct MapTileKey {
    int     zoom = 0;
    int32_t x = 0, y = 0;
    bool operator==(const MapTileKey &o) const { return zoom == o.zoom && x == o.x && y == o.y; }
    bool operator<(const MapTileKey &o) const {
        return zoom != o.zoom ? zoom < o.zoom : x != o.x ? x < o.x : y < o.y;
    }
};
struct MapTile {
    enum class Outcome {
        Loaded,      // png
        NoNetwork,   // fetched once there is a network
        Failed,
    };
    uint32_t    token = 0;   // mapTiles()'s
    MapTileKey  key;
    Outcome     outcome = Outcome::Loaded;
    std::string png;         // 256 x 256
};

// The theme's colours (rgb565), as the settings have them.
struct ThemeChanged {
    bool     light = false;
    uint16_t bgMain = 0, panelBg = 0, panelAlt = 0, accent = 0;
    bool operator==(const ThemeChanged &o) const {
        return light == o.light && bgMain == o.bgMain && panelBg == o.panelBg && panelAlt == o.panelAlt &&
               accent == o.accent;
    }
};

// A browser asks to use web config; `ip` empty once it no longer does.
struct WebApproval {
    std::string ip;
};
enum class WebDecision { Allow, Always, Deny };

struct HomeState {
    std::string name;
    std::string key;            // hex
    std::string version;
    std::string radio;          // "869.618 MHz, BW 62.5, SF8, CR 4/8"
    std::string preset;
    std::string gps;
    std::string webConfig;      // its address; empty while off
    bool        network = false;
    bool        globalOn = false, globalConnected = false;
    bool        radioReady = false;
    bool        sharing = false;
    int         contacts = 0, repeaters = 0, unread = 0;
    float       chUtil = -1, airTx = -1;   // percent; -1: not measured yet
    bool operator==(const HomeState &o) const {
        return name == o.name && key == o.key && version == o.version && radio == o.radio && preset == o.preset &&
               gps == o.gps && webConfig == o.webConfig && network == o.network && globalOn == o.globalOn &&
               globalConnected == o.globalConnected && radioReady == o.radioReady && sharing == o.sharing &&
               contacts == o.contacts && repeaters == o.repeaters && unread == o.unread && chUtil == o.chUtil &&
               airTx == o.airTx;
    }
};

// The Tools window's, while it is open.
struct ToolsState {
    static constexpr int kSamples = 60;
    struct Packet {
        std::string clock, type, who;
        bool        flood = false;
        int         kind = 0;   // PAYLOAD_TYPE_*
        int         hops = 0, rssi = 0, bytes = 0;
        float       snr = 0;
    };
    struct Found {
        uint64_t    id = 0;
        std::string name;
        NodeType    type = NodeType::Unknown;
        bool        contact = false;
        float       snrThem = 0, snrUs = 0;
    };
    std::vector<float> chUtil, airTx, snr, rssi;   // oldest first
    std::string radio;               // the counters, a few lines
    uint32_t    liveSeq = 0;
    std::vector<Packet> live;        // newest first
    bool        scanning = false;
    bool        scanFailed = false;
    bool        scanned = false;     // since the app started
    std::vector<Found> found;        // strongest first
};

using CoreEvent = std::variant<BootStep, Started, ChatHistory, ChannelsChanged, DirectsChanged, TextReceived,
                               SendResult, NodesChanged, ServerState, Notice, SettingsChanged, SettingResult,
                               ChannelSettingsChanged, ChannelResult, MapTile, ThemeChanged, WebApproval, HomeState,
                               ToolsState>;

// Starts the core; `wake` is then called, on the core's thread, whenever
// there are events to take.
void start(std::function<void()> wake);
std::vector<CoreEvent> takeEvents();
// Saves and ends the process.
void quit();

// ── GTK to core ──────────────────────────────────────────────────────────────

// The conversation shown, and whether it is being read: its ChatHistory comes
// at once and with every change.
void setView(ConversationId conv, bool visible);
void send(SendRequest req);
// Lists a contact's conversation before it has a message.
void openDirect(uint64_t node);
void sendAdvert(bool flood);

void setFavorite(uint64_t node, bool favorite);
void resetPath(uint64_t node);
void deleteContact(uint64_t node);
void addHeard(uint64_t node);
enum class Telemetry { Battery, Location, Environment };
void setTelemetry(uint64_t node, Telemetry what, bool allowed);

// The server a window is on; 0 for none.
void openServer(uint64_t node);
void login(uint64_t node, std::string password);
void refreshServer(uint64_t node);
void sendCommand(uint64_t node, std::string line);

void setSetting(SettingChange change);
void saveChannel(ChannelSetting channel);
void deleteChannel(int slot);
void decideWeb(WebDecision d);

// The tiles wanted now, nearest first, in place of those asked for before.
uint32_t mapTiles(std::vector<MapTileKey> tiles);
void cancelMapTiles(uint32_t token);

void openTools();
void closeTools();
void clearLive();
void discover();

}  // namespace corehost
