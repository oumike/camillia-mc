// SPDX-License-Identifier: GPL-3.0-or-later
// camillia-mc-gtk's Preferences, theme and Home, on the core thread
// (core_thread.h): the rows of src/ui/22_settings.inc that are Camillia's. The
// network, GPS, screen, volume and clock are the system's (HAS_SYSTEM_SETTINGS)
// and have none.
#include <Arduino.h>
#include <WiFi.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <functional>
#include <memory>

#include "about_qr.h"
#include "app/czero_app.h"
#include "config_store.h"
#include "core_thread.h"
#include "global/gc_chat.h"
#include "gps.h"
#include "mc/mc_backup_json.h"
#include "mc/mc_cfg_text.h"
#include "mc/mc_channel_util.h"
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"
#include "ui_theme_presets.h"
#include "web_config.h"

#ifndef APP_VERSION
#define APP_VERSION "unknown"
#endif

namespace {

using corehost::ChannelSetting;
using corehost::Setting;
using corehost::SettingChange;
using Kind = Setting::Kind;

constexpr uint32_t kPollMs = 1000;

// One row: how it is now, and what a change does, returning why not.
struct Row {
    Setting s;
    std::function<std::string(const SettingChange &)> set;
};
std::vector<Row>     s_rows;
std::vector<Setting> s_told;
std::vector<ChannelSetting> s_toldChannels;
corehost::ThemeChanged s_toldTheme;
corehost::HomeState    s_toldHome;
bool     s_sent = false, s_themeSent = false;
uint32_t s_polledAt = 0;

constexpr const char *kRefused = "That was refused.";

std::string fmt(const char *f, double v) {
    char b[32];
    snprintf(b, sizeof b, f, v);
    return b;
}

std::string trimmed(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

bool number(const std::string &text, double lo, double hi, double &out) {
    const std::string t = trimmed(text);
    char *end = nullptr;
    const double v = strtod(t.c_str(), &end);
    if (t.empty() || *end || !(v >= lo && v <= hi)) return false;
    out = v;
    return true;
}

[[noreturn]] void restart() {
    persistConfigToPrefs();
    flushPersistentState();
    if (s_radioReady) {
        the_mesh.saveNow();
        gcSaveNow();
    }
    czeroRestart();
}

// ── Themes ───────────────────────────────────────────────────────────────────

struct Theme {
    uint8_t     theme, mode;
    std::string name;
};
std::vector<Theme> themes() {
    std::vector<Theme> out;
    for (const UiThemePresetLite &p : kUiThemePresets) out.push_back({p.theme, p.mode, p.name});
    for (int i = 0; i < UI_CUSTOM_THEME_SLOTS; i++) {
        if (const UiCustomTheme *t = uiCustomThemeGet(i)) out.push_back({uiThemeFromCustomSlot(i), t->mode, t->name});
    }
    return out;
}

int themeIndex(const std::vector<Theme> &list) {
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].theme == s_cfg.uiTheme &&
            (list[i].mode == s_cfg.uiMode || uiThemeForcesDark(list[i].theme) || uiThemeIsCustom(list[i].theme)))
            return (int)i;
    }
    return 0;
}

// ── The rows ─────────────────────────────────────────────────────────────────

constexpr int kChannelIds = 1000;   // and up, apart from the rest: channels come and go

// Builds the rows in order. An id is its row's place among those that stay.
class Table {
public:
    std::string page, group;
    int         rows = 0, channels = 0;

    Row &add(Kind kind, const char *title, const char *subtitle) {
        Row r;
        r.s.id = page == "Channels" ? kChannelIds + channels++ : ++rows;
        r.s.page = page;
        r.s.group = group;
        r.s.title = title;
        r.s.subtitle = subtitle;
        r.s.kind = kind;
        s_rows.push_back(std::move(r));
        return s_rows.back();
    }
    void toggle(const char *title, const char *subtitle, bool on, std::function<std::string(bool)> set) {
        Row &r = add(Kind::Toggle, title, subtitle);
        r.s.on = on;
        r.set = [set = std::move(set)](const SettingChange &c) { return set(c.on); };
    }
    Row &choice(const char *title, const char *subtitle, std::vector<std::string> options, int index,
                std::function<std::string(int)> set) {
        Row &r = add(Kind::Choice, title, subtitle);
        const int n = (int)options.size();
        r.s.options = std::move(options);
        r.s.index = index;
        r.set = [set = std::move(set), n](const SettingChange &c) {
            return c.index >= 0 && c.index < n ? set(c.index) : std::string(kRefused);
        };
        return r;
    }
    Row &text(const char *title, const char *subtitle, std::string value, size_t maxBytes,
              std::function<std::string(const std::string &)> set) {
        Row &r = add(Kind::Text, title, subtitle);
        r.s.value = std::move(value);
        r.s.maxBytes = maxBytes;
        r.set = [set = std::move(set)](const SettingChange &c) { return set(c.text); };
        return r;
    }
    // An https:// value shows as a link.
    void info(const char *title, std::string value, const char *subtitle = "") {
        add(Kind::Info, title, subtitle).s.value = std::move(value);
    }
    Row &action(const char *title, const char *subtitle, const char *button,
                std::function<std::string(const SettingChange &)> set) {
        Row &r = add(Kind::Action, title, subtitle);
        r.s.action = button;
        r.set = std::move(set);
        return r;
    }
};

std::string setRadio(const std::function<void(McRadioParams &)> &edit) {
    McRadioParams p;
    the_mesh.radioParams(p);
    edit(p);
    return the_mesh.setRadio(p) ? "" : kRefused;
}

std::string setOpts(const std::function<void(McMeshOpts &)> &edit) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    edit(o);
    return the_mesh.setMeshOpts(o) ? "" : kRefused;
}

std::string saved() {
    markConfigDirty();
    return {};
}

// commitManualPos().
std::string setPosition(const std::string &typed) {
    const std::string text = trimmed(typed);
    if (text.empty()) return the_mesh.setManualPosition(0, 0) ? "" : kRefused;
    const size_t cut = text.find_first_of(", ");
    double lat = 0, lon = 0;
    if (cut == std::string::npos || !number(text.substr(0, cut), -90, 90, lat)) return "Latitude, longitude, as in 51.5, -0.12";
    const size_t rest = text.find_first_not_of(", ", cut);
    if (rest == std::string::npos || !number(text.substr(rest), -180, 180, lon)) return "Latitude, longitude, as in 51.5, -0.12";
    return the_mesh.setManualPosition((int32_t)lround(lat * 1e6), (int32_t)lround(lon * 1e6)) ? "" : kRefused;
}

std::string exportTo(const std::string &path, bool withKey);
std::string importFrom(const std::string &path);

void channelRows(Table &t);

void meshRows(Table &t) {
    McRadioParams rp;
    the_mesh.radioParams(rp);
    McMeshOpts o;
    the_mesh.meshOpts(o);
    char name[40];
    the_mesh.nodeName(name, sizeof name);

    t.page = "Radio";
    t.group = "This node";
    t.text("Name", "What other nodes call this one. The next advert carries it.", name, 31, [](const std::string &v) {
        const std::string n = trimmed(v);
        if (n.empty()) return std::string("A node needs a name.");
        return std::string(the_mesh.setNodeName(n.c_str()) ? "" : kRefused);
    });
    t.group = "LoRa";
    std::vector<std::string> presets;
    for (int i = 0; i < kMcRadioPresetCount; i++) presets.push_back(kMcRadioPresets[i].label);
    t.choice("Preset", "Nodes hear each other only on the same radio settings.", presets, mcRadioPresetMatch(rp),
             [](int i) { return setRadio([i](McRadioParams &p) { mcRadioApplyPreset(i, p); }); })
        .s.value = "Custom";
    t.text("Frequency (MHz)", "", fmt("%.3f", rp.freq), 8, [](const std::string &v) {
        double f = 0;
        if (!number(v, kMcFreqMin, kMcFreqMax, f)) return std::string("MHz, from 150 to 960.");
        return setRadio([f](McRadioParams &p) { p.freq = (float)f; });
    });
    std::vector<std::string> bws, sfs, crs;
    for (int i = 0; i < kMcRadioBandwidthCount; i++) bws.push_back(fmt("%g kHz", kMcRadioBandwidths[i]));
    for (int i = kMcSfMin; i <= kMcSfMax; i++) sfs.push_back("SF" + std::to_string(i));
    for (int i = kMcCrMin; i <= kMcCrMax; i++) crs.push_back("4/" + std::to_string(i));
    t.choice("Bandwidth", "", bws, mcRadioBwIndex(rp.bw),
             [](int i) { return setRadio([i](McRadioParams &p) { p.bw = kMcRadioBandwidths[i]; }); });
    t.choice("Spreading factor", "", sfs, rp.sf - kMcSfMin,
             [](int i) { return setRadio([i](McRadioParams &p) { p.sf = (uint8_t)(kMcSfMin + i); }); });
    t.choice("Coding rate", "", crs, rp.cr - kMcCrMin,
             [](int i) { return setRadio([i](McRadioParams &p) { p.cr = (uint8_t)(kMcCrMin + i); }); });
    const McTxStage st = the_mesh.txStage();
    const int lo = kMcTxPowerMin + st.gain_db, hi = st.chip_max + st.gain_db;
    t.text("TX power (dBm)", "", std::to_string(rp.tx_power + st.gain_db), 3, [lo, hi, st](const std::string &v) {
        double d = 0;
        if (!number(v, lo, hi, d) || d != floor(d))
            return "A whole number from " + std::to_string(lo) + " to " + std::to_string(hi) + ".";
        return setRadio([&](McRadioParams &p) { p.tx_power = (int8_t)(d - st.gain_db); });
    });

    channelRows(t);

    t.page = "Connections";
    t.group = "Global";
    t.toggle("Global channel", "One channel over the internet, shared with Camillia for Meshtastic.",
             the_mesh.globalEnabled(), [](bool on) {
                 const bool ok = the_mesh.setGlobalEnabled(on);
                 chatstore::dirty();
                 return std::string(ok ? "" : kRefused);
             });
    t.group = "Web config";
    char url[40] = "";
    if (webCfgRunning()) webCfgUrl(url, sizeof url);
    t.toggle("Web config",
             !webCfgRunning() ? "Settings, messages and nodes from a browser on the same network. Off when Camillia starts."
             : url[0]         ? "Open the address below, then allow the browser here."
                              : "Waiting for a network connection.",
             webCfgRunning(), [](bool on) {
                 const char *why = webhost::setEnabled(on);
                 return std::string(why ? why : "");
             });
    t.info("Address", url[0] ? url : "\u2013");
    t.action("Allowed browsers", "Every browser will have to be allowed again.", "Forget\u2026",
             [](const SettingChange &) {
                 webCfgForgetBrowsers();
                 corehost::note("Every browser will have to be allowed again.");
                 return std::string();
             })
        .s.warning = "Browsers you chose to always allow will have to ask again.";

    t.page = "Location";
    t.group = "Location";
    t.toggle("Share location", "Adverts carry this node's position.", the_mesh.shareLocation(),
             [](bool on) { return std::string(the_mesh.setShareLocation(on) ? "" : kRefused); });
    char pos[40] = "";
    if (o.manual_lat || o.manual_lon) snprintf(pos, sizeof pos, "%.5f, %.5f", o.manual_lat / 1e6, o.manual_lon / 1e6);
    t.text("Manual position", "Used while the GPS has no fix.", pos, 30, setPosition).s.placeholder = "51.5, -0.12";

    t.page = "Contacts";
    t.group = "Adding contacts";
    t.choice("Auto-add", "Which nodes become contacts when their advert is heard.", {"All", "Selected types"},
             o.manual_add ? 1 : 0, [](int i) { return setOpts([i](McMeshOpts &m) { m.manual_add = (uint8_t)i; }); });
    static const struct { const char *name; uint8_t bit; } kTypes[] = {{"Chat nodes", MC_AUTOADD_CHAT},
                                                                       {"Repeaters", MC_AUTOADD_REPEATER},
                                                                       {"Rooms", MC_AUTOADD_ROOM},
                                                                       {"Sensors", MC_AUTOADD_SENSOR}};
    const auto autoAdd = [](uint8_t b) {
        return [b](bool on) {
            return setOpts([b, on](McMeshOpts &m) {
                m.autoadd_config = (uint8_t)(on ? m.autoadd_config | b : m.autoadd_config & ~b);
            });
        };
    };
    for (const auto &k : kTypes) {
        t.toggle(k.name, "", !o.manual_add || (o.autoadd_config & k.bit), autoAdd(k.bit));
        s_rows.back().s.enabled = o.manual_add != 0;
        s_rows.back().s.disabledWhy = "Every type is added.";
    }
    t.toggle("Overwrite oldest", "A new contact replaces the oldest once the list is full; favourites stay.",
             (o.autoadd_config & MC_AUTOADD_OVERWRITE) != 0, autoAdd(MC_AUTOADD_OVERWRITE));
    std::vector<std::string> hops = {"No limit", "Direct only"};
    for (int i = 2; i <= kMcAutoAddHopsMax; i++)
        hops.push_back("Up to " + std::to_string(i - 1) + (i == 2 ? " hop" : " hops"));
    t.choice("Maximum hops", "", hops, o.autoadd_max_hops,
             [](int i) { return setOpts([i](McMeshOpts &m) { m.autoadd_max_hops = (uint8_t)i; }); });
    t.group = "Telemetry others may request";
    const std::vector<std::string> who = {"No one", "Per contact", "Everyone"};
    t.choice("Battery", "", who, o.telem_base,
             [](int i) { return setOpts([i](McMeshOpts &m) { m.telem_base = (uint8_t)i; }); });
    t.choice("Location", "", who, o.telem_loc,
             [](int i) { return setOpts([i](McMeshOpts &m) { m.telem_loc = (uint8_t)i; }); });
    t.choice("Environment", "", who, o.telem_env,
             [](int i) { return setOpts([i](McMeshOpts &m) { m.telem_env = (uint8_t)i; }); });

    t.page = "Advanced";
    t.group = "MeshCore";
    t.text("Airtime factor", "How long the radio rests after sending, in times the packet's own airtime.",
           fmt("%.1f", o.airtime_factor), 4, [](const std::string &v) {
               double d = 0;
               if (!number(v, 0, kMcAirtimeMax, d)) return std::string("A number from 0 to 9.");
               return setOpts([d](McMeshOpts &m) { m.airtime_factor = (float)d; });
           });
    t.text("RX delay base", "Waits longer on weak packets, so better copies go first. 0 for none.",
           fmt("%.1f", o.rx_delay_base), 4, [](const std::string &v) {
               double d = 0;
               if (!number(v, 0, kMcRxDelayMax, d)) return std::string("A number from 0 to 20.");
               return setOpts([d](McMeshOpts &m) { m.rx_delay_base = (float)d; });
           });
    t.choice("Extra ACKs", "", {"0", "1", "2"}, o.multi_acks,
             [](int i) { return setOpts([i](McMeshOpts &m) { m.multi_acks = (uint8_t)i; }); });
    t.toggle("RX boosted gain", "Hears weaker signals for a little more power.", o.rx_boost,
             [](bool on) { return setOpts([on](McMeshOpts &m) { m.rx_boost = on; }); });
    t.toggle("Client repeat", "This node passes on others' packets.", o.client_repeat,
             [](bool on) { return setOpts([on](McMeshOpts &m) { m.client_repeat = on; }); });
    if (!o.client_repeat && !the_mesh.repeatAllowedHere()) {
        s_rows.back().s.enabled = false;
        s_rows.back().s.disabledWhy = "Not allowed on this frequency.";
    }
    t.choice("Path hash size", "", {"1 byte", "2 bytes", "3 bytes"}, o.path_hash_mode,
             [](int i) { return setOpts([i](McMeshOpts &m) { m.path_hash_mode = (uint8_t)i; }); });
    t.text("Flood scope", "Keeps this node's floods to repeaters in the scope.", o.scope_name, kMcScopeNameMax,
           [](const std::string &v) {
               const std::string s = trimmed(v);
               return setOpts([&s](McMeshOpts &m) {
                   snprintf(m.scope_name, sizeof m.scope_name, "%s", s.c_str());
               });
           })
        .s.placeholder = "None";
}

void channelRows(Table &t) {
    t.page = "Channels";
    t.group = "Channels";
    ChannelDetails d;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        if (!the_mesh.channelAt(i, d) || !d.name[0]) continue;
        const McChanKind kind = mcChannelKind(d.channel.secret, d.name);
        const std::string name(d.name, strnlen(d.name, sizeof d.name));
        Row &r = t.action(name.c_str(),
                          kind == McChanKind::Public    ? "Public"
                          : kind == McChanKind::Hashtag ? "Hashtag: open to anyone who knows the name"
                                                        : "Private",
                          "Edit\u2026", nullptr);
        r.s.opens = Setting::Opens::Channel;
        r.s.slot = i;
    }
    Row &r = t.action("New channel", "", "Add\u2026", nullptr);
    r.s.opens = Setting::Opens::Channel;
}

void build() {
    s_rows.clear();
    Table t;
    if (s_radioReady) meshRows(t);

    t.page = "Appearance";
    t.group = "Appearance";
    const auto list = themes();
    std::vector<std::string> names;
    for (const Theme &th : list) names.push_back(th.name);
    t.choice("Theme", "", names, themeIndex(list), [list](int i) {
        s_cfg.uiTheme = list[i].theme;
        s_cfg.uiMode = list[i].mode;
        return saved();
    });
    t.choice("Clock", "", {"24-hour", "12-hour"}, s_cfg.clockFormat == CLOCK_FORMAT_12H ? 1 : 0, [](int i) {
        s_cfg.clockFormat = i ? CLOCK_FORMAT_12H : CLOCK_FORMAT_24H;
        if (s_radioReady) chatstore::dirty();
        return saved();
    });
    t.choice("Units", "", {"Metric", "Imperial"}, s_cfg.displayUnits ? 1 : 0, [](int i) {
        s_cfg.displayUnits = (uint8_t)i;
        if (s_radioReady) nodestore::dirty();
        return saved();
    });
    t.group = "Messages";
    t.toggle("Message alerts", "A notification here, a sound in the launcher app.",
             !cfgAlertMuted(s_cfg.msgAlertSound), [](bool on) {
                 s_cfg.msgAlertSound = cfgAlertSoundPack(cfgAlertStyle(s_cfg.msgAlertSound), !on);
                 return saved();
             });

    t.page = "Data";
    if (s_radioReady) {
        t.group = "Settings file";
        t.action("Export settings", "To a file any Camillia for MeshCore can import.", "Export\u2026",
                 [](const SettingChange &c) { return exportTo(c.text, c.withKey); })
            .s.opens = Setting::Opens::ExportConfig;
        Row &imp = t.action("Import settings", "From that file, or a MeshCore app's JSON backup.", "Import\u2026",
                            [](const SettingChange &c) { return importFrom(c.text); });
        imp.s.opens = Setting::Opens::ImportConfig;
        imp.s.restarts = true;
        imp.s.warning = "The file's settings replace these. A private key in it replaces this node's identity.";
        t.group = "Reset";
        Row &reset = t.action("Factory reset", "Erases the identity, contacts, channels, messages and settings.",
                              "Erase\u2026", [](const SettingChange &) -> std::string {
                                  webCfgStop();
                                  s_configDirty = false;   // nothing debounced may write back after the erase
                                  the_mesh.factoryErase();
                                  cfgFactoryEraseNvs();
                                  czeroRestart();
                              });
        reset.s.restarts = true;
        reset.s.warning = "This cannot be undone. Export the settings with the private key first to keep this node's identity.";
    }
    t.group = "About";
    t.info(kAboutName, APP_VERSION);
    t.info("Hardware", mcBoardName());
    t.info("Website", kAboutUrlSite);
    t.info(kAboutThanksTitle, kAboutUrlWadamesh, kAboutThanks);
}

std::vector<ChannelSetting> channelSettings() {
    std::vector<ChannelSetting> out;
    ChannelDetails d;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        if (!the_mesh.channelAt(i, d) || !d.name[0]) continue;
        ChannelSetting c;
        c.slot = i;
        c.name = std::string(d.name, strnlen(d.name, sizeof d.name));
        c.kind = (ChannelSetting::Kind)(int)mcChannelKind(d.channel.secret, d.name);
        char b64[48] = "";
        mcBase64Encode(d.channel.secret, (size_t)mcChannelKeyLen(d.channel.secret), b64, sizeof b64);
        c.key = b64;
        out.push_back(std::move(c));
    }
    return out;
}

bool same(const std::vector<ChannelSetting> &a, const std::vector<ChannelSetting> &b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto &x, const auto &y) {
        return x.slot == y.slot && x.name == y.name && x.kind == y.kind && x.key == y.key;
    });
}

void sendSettings() {
    build();
    std::vector<Setting> now;
    for (const Row &r : s_rows) now.push_back(r.s);
    if (s_radioReady) {
        auto channels = channelSettings();
        if (!s_sent || !same(channels, s_toldChannels)) {
            s_toldChannels = channels;
            corehost::push(corehost::ChannelSettingsChanged{std::move(channels)});
        }
    }
    if (s_sent && now == s_told) return;
    s_told = now;
    s_sent = true;
    corehost::push(corehost::SettingsChanged{std::move(now)});
}

void sendTheme() {
    const corehost::ThemeChanged t = settingsstore::theme();
    if (s_themeSent && t == s_toldTheme) return;
    s_themeSent = true;
    s_toldTheme = t;
    corehost::push(corehost::ThemeChanged(t));
}

void sendHome() {
    corehost::HomeState h;
    h.version = APP_VERSION;
    h.radioReady = s_radioReady;
    h.network = WiFi.status() == WL_CONNECTED;
    if (webCfgRunning()) {
        char url[40] = "";
        webCfgUrl(url, sizeof url);
        h.webConfig = url;
    }
    if (gpsHasFix()) h.gps = "Fix, " + std::to_string((int)gpsSats()) + " satellites";
    else h.gps = gpsHasNmeaStream() ? "Searching for satellites" : "No receiver";
    if (s_radioReady) {
        char name[40];
        the_mesh.nodeName(name, sizeof name);
        h.name = name;
        char hex[2 * PUB_KEY_SIZE + 1];
        for (int i = 0; i < PUB_KEY_SIZE; i++) snprintf(hex + 2 * i, 3, "%02x", the_mesh.identity().pub_key[i]);
        h.key = hex;
        McRadioParams p;
        the_mesh.radioParams(p);
        char radio[80];
        snprintf(radio, sizeof radio, "%.3f MHz, %g kHz, SF%u, 4/%u, %d dBm", (double)p.freq, (double)p.bw,
                 (unsigned)p.sf, (unsigned)p.cr, p.tx_power + the_mesh.txStage().gain_db);
        h.radio = radio;
        const int preset = mcRadioPresetMatch(p);
        h.preset = preset >= 0 ? kMcRadioPresets[preset].label : "Custom";
        h.globalOn = gcEnabled();
        h.globalConnected = h.globalOn && gcConnected();
        h.sharing = the_mesh.shareLocation();
        ContactInfo ci;
        const int n = the_mesh.contactCount();
        for (int i = 0; i < n; i++) {
            if (!the_mesh.contactAt(i, ci)) continue;
            h.contacts++;
            if (ci.type == MC_TYPE_REPEATER) h.repeaters++;
        }
        h.unread = chatstore::unread();
        toolstore::last(WEBCFG_CHART_CHUTIL, h.chUtil);
        toolstore::last(WEBCFG_CHART_AIRTX, h.airTx);
    }
    if (h == s_toldHome) return;
    s_toldHome = h;
    corehost::push(std::move(h));
}

// ── Export and import (src/ui/22_settings.inc) ───────────────────────────────

// What is the system's is left out of a file, and ignored in one.
constexpr uint64_t kSystemFields = MC_CFG_GPS | MC_CFG_WIFI_ON | MC_CFG_WIFI_SSID | MC_CFG_WIFI_PASS |
                                   MC_CFG_BRIGHTNESS | MC_CFG_SCREEN_ON | MC_CFG_TZ | MC_CFG_NTP | MC_CFG_BLE |
                                   MC_CFG_BLE_PIN | MC_CFG_USB_COMP | MC_CFG_VOLUME |
                                   MC_CFG_WIFI_AP | MC_CFG_WIFI_SAVED | MC_CFG_OTA_CHANNEL | MC_CFG_OTA_BOOT;
constexpr size_t kJsonCap = 512 * 1024;

std::string exportTo(const std::string &path, bool withKey) {
    auto s = std::make_unique<McCfgSnapshot>();
    memset(s.get(), 0, sizeof *s);
    the_mesh.nodeName(s->node_name, sizeof s->node_name);
    the_mesh.radioParams(s->radio);
    s->share_loc = the_mesh.shareLocation();
    s->global_on = the_mesh.globalEnabled();
    s->ui_theme = s_cfg.uiTheme;
    s->ui_mode = s_cfg.uiMode;
    s->clock_format = s_cfg.clockFormat;
    s->display_units = s_cfg.displayUnits;
    s->text_size = s_cfg.fontSize;
    s->chat_style = s_cfg.chatStyle;
    s->alert_sound = cfgAlertStyle(s_cfg.msgAlertSound);
    s->alert_muted = cfgAlertMuted(s_cfg.msgAlertSound);
    s->startup_sound = s_cfg.splashMelodyEnabled;
    memcpy(s->quick_tiles, s_cfg.quickToggles, sizeof s->quick_tiles);
    s->has = MC_CFG_NAME | MC_CFG_RADIO | MC_CFG_SHARE_LOC | MC_CFG_THEME | MC_CFG_UI_MODE | MC_CFG_CLOCK |
             MC_CFG_UNITS | MC_CFG_TEXT_SIZE | MC_CFG_GLOBAL | MC_CFG_CHAT_STYLE | MC_CFG_ALERT_SOUND |
             MC_CFG_ALERT_MUTE | MC_CFG_STARTUP_SOUND | MC_CFG_QUICK;
    the_mesh.meshOpts(s->opts);
    s->opts_has = MC_OPT_MANUAL_ADD | MC_OPT_AUTOADD_TYPES | MC_OPT_OVERWRITE | MC_OPT_MAX_HOPS | MC_OPT_TELEM_BASE |
                  MC_OPT_TELEM_LOC | MC_OPT_TELEM_ENV | MC_OPT_MULTI_ACKS | MC_OPT_AIRTIME | MC_OPT_RX_DELAY |
                  MC_OPT_RX_BOOST | MC_OPT_REPEAT | MC_OPT_PATH_HASH | MC_OPT_SCOPE | MC_OPT_POSITION;
    for (int slot = 0; slot < MESH_CHANNELS && s->channel_count < kMcCfgMaxChannels; slot++) {
        ChannelDetails d;
        if (!the_mesh.channelAt(slot, d) || !d.name[0]) continue;
        McCfgChannel &c = s->channels[s->channel_count++];
        snprintf(c.name, sizeof c.name, "%s", d.name);
        memcpy(c.secret, d.channel.secret, sizeof c.secret);
        c.secret_len = (uint8_t)mcChannelKeyLen(c.secret);
    }
    ContactInfo ct;
    for (int i = 0; the_mesh.contactAt(i, ct) && s->contact_count < kMcCfgMaxContacts; i++) {
        if (!ct.type) continue;   // a guest's login, not a contact
        McCfgContact &c = s->contacts[s->contact_count++];
        memcpy(c.pub_key, ct.id.pub_key, sizeof c.pub_key);
        snprintf(c.name, sizeof c.name, "%s", ct.name);
        c.type = ct.type;
        c.flags = ct.flags;
        c.lat = ct.gps_lat;
        c.lon = ct.gps_lon;
        c.last_advert = ct.last_advert_timestamp;
        c.lastmod = ct.lastmod;
    }
    if (withKey) {
        const size_t n = the_mesh.exportIdentity(s->identity, sizeof s->identity);
        if (!mcIdentityLenValid(n)) return "The private key could not be read.";
        s->identity_len = (uint8_t)n;
        s->has |= MC_CFG_IDENTITY;
    }
    std::vector<char> text(kMcCfgTextCap);
    const size_t n = mcCfgWrite(*s, withKey, text.data(), text.size());
    memset(s.get(), 0, sizeof *s);
    std::string error;
    if (!n) {
        error = "The settings did not fit the file.";
    } else {
        // It holds channel keys, and maybe the private key: this user's alone.
        const mode_t was = umask(0077);
        FILE *f = fopen(path.c_str(), "wb");
        umask(was);
        // One already there keeps its mode, so it is set too.
        const bool priv = f && fchmod(fileno(f), 0600) == 0;
        const bool wrote = f && priv && fwrite(text.data(), 1, n, f) == n;
        const bool closed = f && fclose(f) == 0;
        if (!wrote || !closed) error = "The file could not be written.";
    }
    memset(text.data(), 0, text.size());
    if (error.empty())
        corehost::note(withKey ? "Settings exported. The file holds this node's private key: keep it safe."
                               : "Settings exported.");
    return error;
}

// applyImportChannels() and applyImportContacts(): the file's channels into free
// slots and its contacts, adding only the ones not already here.
void applyLists(const McCfgSnapshot &s) {
    for (int i = 0; i < s.channel_count; i++) {
        const McCfgChannel &bc = s.channels[i];
        int freeSlot = -1;
        bool known = false;
        for (int slot = 0; slot < MESH_CHANNELS && !known; slot++) {
            ChannelDetails cur;
            if (!the_mesh.channelAt(slot, cur) || !cur.name[0]) {
                if (freeSlot < 0) freeSlot = slot;
                continue;
            }
            uint8_t want[sizeof cur.channel.secret] = {};
            memcpy(want, bc.secret, bc.secret_len);
            known = memcmp(want, cur.channel.secret, sizeof want) == 0;
        }
        char b64[48];
        if (known || freeSlot < 0 || mcBase64Encode(bc.secret, bc.secret_len, b64, sizeof b64) < 0) continue;
        the_mesh.setChannel(freeSlot, bc.name, b64);
    }
    const uint32_t now = the_mesh.rtcNow();
    for (int i = 0; i < s.contact_count; i++) {
        const McCfgContact &bk = s.contacts[i];
        ContactInfo c{};
        if (the_mesh.contactByKey(bk.pub_key, c)) {
            // One heard again since keeps what it has, and gets back its star and permissions.
            the_mesh.setContactFlags(bk.pub_key, c.flags | bk.flags);
            continue;
        }
        c = ContactInfo{};
        c.id = mesh::Identity(bk.pub_key);
        memcpy(c.name, bk.name, sizeof c.name);
        c.type = bk.type;
        c.flags = bk.flags;
        c.out_path_len = MC_OUT_PATH_UNKNOWN;
        c.last_advert_timestamp = bk.last_advert;
        c.lastmod = bk.lastmod ? bk.lastmod : now;
        c.gps_lat = bk.lat;
        c.gps_lon = bk.lon;
        the_mesh.addOrUpdateContact(c);   // refused when the table is full
    }
}

std::string importFrom(const std::string &path) {
    std::vector<char> text(kJsonCap);
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return "The file could not be read.";
    const size_t n = fread(text.data(), 1, text.size(), f);
    fclose(f);
    if (n == text.size()) return "The file is too large.";
    text[n] = '\0';

    auto backup = std::make_unique<McBackup>();
    memset(static_cast<void *>(backup.get()), 0, sizeof *backup);
    McCfgSnapshot &s = backup->cfg;
    const bool json = mcBackupJsonLooksLike(text.data(), n);
    const bool parsed = json ? mcBackupJsonParse(text.data(), n, *backup) : mcCfgParse(text.data(), n, s);
    memset(text.data(), 0, n);
    if (!parsed) return "Not a complete Camillia for MeshCore settings file, or a MeshCore backup.";
    s.has &= ~kSystemFields;

    // applyImport(). A setting refused does not stop the rest; the restart is
    // the one path that reads every setting.
    if (s.has & MC_CFG_NAME) the_mesh.setNodeName(s.node_name);
    if (s.has & MC_CFG_RADIO) the_mesh.setRadio(s.radio);
    if (s.has & MC_CFG_GLOBAL) the_mesh.setGlobalEnabled(s.global_on);
    if (s.has & MC_CFG_SHARE_LOC) the_mesh.setShareLocation(s.share_loc);
    if (s.opts_has) {
        McMeshOpts o;
        the_mesh.meshOpts(o);
        mcOptsMerge(o, s.opts, s.opts_has);
        if (o.client_repeat && !the_mesh.repeatAllowedHere()) o.client_repeat = false;
        the_mesh.setMeshOpts(o);
    }
    if (s.has & (MC_CFG_ALERT_SOUND | MC_CFG_ALERT_MUTE)) {
        s_cfg.msgAlertSound = cfgAlertSoundPack(
            (s.has & MC_CFG_ALERT_SOUND) ? s.alert_sound : cfgAlertStyle(s_cfg.msgAlertSound),
            (s.has & MC_CFG_ALERT_MUTE) ? s.alert_muted : cfgAlertMuted(s_cfg.msgAlertSound));
    }
    if (s.has & MC_CFG_STARTUP_SOUND) s_cfg.splashMelodyEnabled = s.startup_sound;
    if (s.has & MC_CFG_QUICK) memcpy(s_cfg.quickToggles, s.quick_tiles, sizeof s_cfg.quickToggles);
    if ((s.has & MC_CFG_THEME) && uiThemeIdValid(s.ui_theme)) s_cfg.uiTheme = s.ui_theme;
    if ((s.has & MC_CFG_UI_MODE) && s.ui_mode <= UI_MODE_LIGHT) s_cfg.uiMode = s.ui_mode;
    if (s.has & MC_CFG_CLOCK) s_cfg.clockFormat = cfgCoerceClockFormat(s.clock_format);
    if (s.has & MC_CFG_UNITS) s_cfg.displayUnits = s.display_units ? 1 : 0;
    if ((s.has & MC_CFG_TEXT_SIZE) && s.text_size <= FONT_SIZE_MAX) s_cfg.fontSize = s.text_size;
    if (s.has & MC_CFG_CHAT_STYLE) s_cfg.chatStyle = cfgCoerceChatStyle(s.chat_style);
    applyLists(s);
    const bool badKey = (s.has & MC_CFG_IDENTITY) && !the_mesh.importIdentity(s.identity, s.identity_len);
    memset(static_cast<void *>(backup.get()), 0, sizeof *backup);
    if (badKey) {
        markConfigDirty();
        return "The settings were imported, but not the private key: it is not a valid one.";
    }
    restart();
}

}  // namespace

corehost::ThemeChanged settingsstore::theme() {
    // applyUiThemePalette() (src/ui/02_theme_alerts.inc), without putting the
    // result back into the settings.
    corehost::ThemeChanged t;
    uint8_t theme = s_cfg.uiTheme;
    if (const UiCustomTheme *c = uiThemeIsCustom(theme) ? uiCustomThemeGet(uiThemeCustomSlot(theme)) : nullptr) {
        t.bgMain = c->bgMain;
        t.panelBg = c->panelBg;
        t.panelAlt = c->panelAlt;
        t.accent = c->accent;
        t.light = c->mode == UI_MODE_LIGHT;
        return t;
    }
    if (!uiThemeIdValid(theme)) theme = UI_THEME_CAMELLIA;
    const uint8_t mode = !uiThemeForcesDark(theme) && s_cfg.uiMode == UI_MODE_LIGHT ? UI_MODE_LIGHT : UI_MODE_DARK;
    const UiThemePresetLite *preset = &kUiThemePresets[0];
    for (const UiThemePresetLite &p : kUiThemePresets) {
        if (p.theme == theme && p.mode == mode) preset = &p;
    }
    t.bgMain = preset->bgMain;
    t.panelBg = preset->panelBg;
    t.panelAlt = preset->panelAlt;
    t.accent = preset->accent;
    t.light = preset->mode == UI_MODE_LIGHT;
    return t;
}

void settingsstore::set(const SettingChange &change) {
    corehost::SettingResult r;
    r.id = change.id;
    const auto it = std::find_if(s_rows.begin(), s_rows.end(), [&](const Row &w) { return w.s.id == change.id; });
    if (it == s_rows.end() || !it->set) {
        r.error = kRefused;
    } else if (!it->s.enabled) {
        r.error = it->s.disabledWhy;
    } else {
        const auto apply = it->set;   // build() replaces the rows
        r.error = apply(change);
    }
    // The settings that show it go before the answer.
    sendTheme();
    sendSettings();
    corehost::push(std::move(r));
}

// handleApiChannelSet() (src/web_config.cpp).
void settingsstore::saveChannel(const ChannelSetting &c) {
    corehost::ChannelResult r;
    r.slot = c.slot;
    int slot = c.slot;
    ChannelDetails cur;
    const bool have = slot >= 0 && slot < MESH_CHANNELS && the_mesh.channelAt(slot, cur) && cur.name[0];
    if (slot >= 0 && !have) {
        r.error = "That channel is no longer there.";
    } else {
        for (int i = 0; slot < 0 && i < MESH_CHANNELS; i++) {
            ChannelDetails d;
            if (!the_mesh.channelAt(i, d)) slot = i;
        }
        McChannelEdit edit;
        const char *err = slot < 0 ? "Every channel slot is in use."
                                   : mcChannelResolve((McChanKind)(int)c.kind, trimmed(c.name).c_str(),
                                                      trimmed(c.key).c_str(), have ? cur.name : nullptr,
                                                      have ? cur.channel.secret : nullptr, edit);
        if (err) r.error = err;
        // A slot set to what it holds is left alone, so its history survives.
        else if (!(have && mcChannelMatches(cur.name, cur.channel.secret, edit.name, edit.psk)) &&
                 !the_mesh.setChannel(slot, edit.name, edit.psk))
            r.error = "The channel could not be saved.";
    }
    chatstore::dirty();
    sendSettings();
    corehost::push(std::move(r));
}

void settingsstore::deleteChannel(int slot) {
    corehost::ChannelResult r;
    r.slot = slot;
    if (channelSettings().size() <= 1) r.error = "The last channel cannot be deleted.";
    else if (!the_mesh.setChannel(slot, "", "")) r.error = "The channel could not be deleted.";
    chatstore::dirty();
    sendSettings();
    corehost::push(std::move(r));
}

void settingsstore::service(uint32_t now) {
    if (s_sent && now - s_polledAt < kPollMs) return;
    s_polledAt = now;
    sendTheme();
    sendSettings();
    sendHome();
}
