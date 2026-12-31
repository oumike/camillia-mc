// SPDX-License-Identifier: GPL-3.0-or-later
// Web config for Camillia for MeshCore. Adapted from camillia-mt's web_config
// (same author, GPL-3.0): the same idea -- a settings page served by the
// device, on its station address or its own SoftAP, with a rail of pages:
// Config (every setting the Settings screen has, and the theme), Live, Chat,
// Nodes and Utilities. There is no password: a new browser is let in only
// once someone allows it on the device. See web_config.h.
#include "web_config.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#if !defined(MC_BLE_COMPANION) || MC_BLE_COMPANION
#include <esp_bt.h>
#endif
#include <esp_random.h>

#include "about_qr.h"
#include "battery_util.h"
#include "config.h"
#include "config_io.h"
#include "config_store.h"
#include "hal/mesh_deck_pager.h"
#include "keyboard.h"
#include "global/gc_chat.h"
#include "gps.h"
#include "mc/mc_channel_util.h"
#include "mc/mc_companion.h"
#include "mc/mc_mesh.h"
#include "mc/mc_opts.h"
#include "mc/mc_radio.h"
#include "tz_options.h"
#include "ui_theme_presets.h"
#include "web_assets.h"
#include "web_theme.h"

#ifndef APP_VERSION
#define APP_VERSION "unknown"
#endif

#if HAS_SYSTEM_SETTINGS
// Port 80 is the system's to give out; camillia-mt's port there.
static constexpr uint16_t kWebCfgPort = 18765;
#else
static constexpr uint16_t kWebCfgPort = 80;
#endif
static WebServer sServer(kWebCfgPort);
static WebCfgHooks sHooks;
static bool sRunning = false;
static bool sApMode = false;
static char sApSsid[20] = "";
// Sent with the form and checked on save, so another site cannot make the
// browser post to the page with its approval cookie.
static char sFormToken[17] = "";

// ── Approval ─────────────────────────────────────────────────────────────────
// A browser is let in by a cookie holding a random token. It gets one only by
// asking: GET / without a valid cookie opens a prompt on the device, and the
// waiting page polls /approve with a nonce until the device answers. "Allow"
// tokens live in RAM until web config stops; "Always allow" tokens are kept in
// NVS (namespace cmc) until the user forgets them all.
static constexpr const char *kCookieName = "cmcweb";
static constexpr size_t kTokenHex = 32;
static constexpr int kSessionTokens = 4;
static constexpr int kAlwaysTokens = 8;
static constexpr uint32_t kApprovalTimeoutMs = 30000;   // unanswered: denied
static constexpr uint32_t kPickupTimeoutMs = 30000;     // answered, never collected
static constexpr uint32_t kDenyHoldMs = 60000;          // no new prompt from a denied IP
static constexpr const char *kNvsNs = "cmc";
static constexpr const char *kNvsAlwaysKey = "webTok";

static char sSessionTok[kSessionTokens][kTokenHex + 1] = {};
static int sSessionNext = 0;
static char sAlwaysTok[kAlwaysTokens][kTokenHex + 1] = {};

struct PendingApproval {
    bool active = false;
    IPAddress ip;
    char nonce[17] = "";
    WebCfgDecision decision = WEBCFG_PENDING;
    uint32_t sinceMs = 0;
    uint32_t decidedMs = 0;
};
static PendingApproval sPending;
static IPAddress sDeniedIp;
static uint32_t sDeniedUntilMs = 0;

static void makeToken(char *out) {
    for (size_t i = 0; i < kTokenHex; i += 8) {
        snprintf(out + i, 9, "%08lx", (unsigned long)esp_random());
    }
    out[kTokenHex] = '\0';
}

static void loadAlwaysTokens() {
    memset(sAlwaysTok, 0, sizeof sAlwaysTok);
    Preferences p;
    if (!p.begin(kNvsNs, true)) return;
    if (p.isKey(kNvsAlwaysKey)) {
        const size_t len = p.getBytesLength(kNvsAlwaysKey);
        if (len == sizeof sAlwaysTok) p.getBytes(kNvsAlwaysKey, sAlwaysTok, sizeof sAlwaysTok);
    }
    p.end();
    for (int i = 0; i < kAlwaysTokens; i++) {
        sAlwaysTok[i][kTokenHex] = '\0';
        if (strlen(sAlwaysTok[i]) != kTokenHex) sAlwaysTok[i][0] = '\0';
    }
}

static bool saveAlwaysTokens() {
    Preferences p;
    if (!p.begin(kNvsNs, false)) return false;
    bool any = false;
    for (int i = 0; i < kAlwaysTokens; i++) any = any || sAlwaysTok[i][0];
    const bool ok = any ? p.putBytes(kNvsAlwaysKey, sAlwaysTok, sizeof sAlwaysTok) == sizeof sAlwaysTok
                        : (!p.isKey(kNvsAlwaysKey) || p.remove(kNvsAlwaysKey));
    p.end();
    return ok;
}

static void addAlwaysToken(const char *tok) {
    // Newest first; the oldest falls off the end when all slots are taken.
    memmove(sAlwaysTok[1], sAlwaysTok[0], sizeof(sAlwaysTok[0]) * (kAlwaysTokens - 1));
    snprintf(sAlwaysTok[0], sizeof sAlwaysTok[0], "%s", tok);
    if (!saveAlwaysTokens()) Serial.println("[webcfg] could not save the allowed browser");
}

static void addSessionToken(const char *tok) {
    snprintf(sSessionTok[sSessionNext], sizeof sSessionTok[0], "%s", tok);
    sSessionNext = (sSessionNext + 1) % kSessionTokens;
}

// The token from the request's cookie, or "" when there is none of the right shape.
static void requestToken(char *out) {
    out[0] = '\0';
    const String cookie = sServer.header("Cookie");
    const int at = cookie.indexOf(String(kCookieName) + "=");
    if (at < 0) return;
    const char *v = cookie.c_str() + at + strlen(kCookieName) + 1;
    size_t n = 0;
    while (n < kTokenHex && isxdigit((unsigned char)v[n])) n++;
    if (n != kTokenHex || (v[n] && v[n] != ';' && v[n] != ' ')) return;
    memcpy(out, v, kTokenHex);
    out[kTokenHex] = '\0';
}

static bool tokenKnown(const char *tok) {
    if (!tok[0]) return false;
    for (int i = 0; i < kSessionTokens; i++) {
        if (sSessionTok[i][0] && strcmp(sSessionTok[i], tok) == 0) return true;
    }
    for (int i = 0; i < kAlwaysTokens; i++) {
        if (sAlwaysTok[i][0] && strcmp(sAlwaysTok[i], tok) == 0) return true;
    }
    return false;
}

static void endPending() {
    const bool wasAsking = sPending.active && sPending.decision == WEBCFG_PENDING;
    sPending = PendingApproval{};
    if (wasAsking && sHooks.approvalEnded) sHooks.approvalEnded();
}

static void denyPending() {
    sDeniedIp = sPending.ip;
    sDeniedUntilMs = millis() + kDenyHoldMs;
    sPending.decision = WEBCFG_DENY;
    sPending.decidedMs = millis();
    Serial.printf("[webcfg] denied %s\n", sDeniedIp.toString().c_str());
}

void cfgScreenTimeoutLabel(uint32_t secs, char *out, size_t cap) {
    if (!out || !cap) return;
    if (secs == 0)               snprintf(out, cap, "Never");
    else if (secs % 60 == 0)     snprintf(out, cap, "%lu min", (unsigned long)(secs / 60));
    else                         snprintf(out, cap, "%lu s", (unsigned long)secs);
}

void webCfgSetHooks(const WebCfgHooks &hooks) { sHooks = hooks; }
bool webCfgRunning() { return sRunning; }
bool webCfgApMode() { return sRunning && sApMode; }
bool webCfgApprovalPending() { return sPending.active && sPending.decision == WEBCFG_PENDING; }

void webCfgDecide(WebCfgDecision d) {
    if (!webCfgApprovalPending() || d == WEBCFG_PENDING) return;
    if (d == WEBCFG_DENY) {
        denyPending();
    } else {
        sPending.decision = d;
        sPending.decidedMs = millis();
        Serial.printf("[webcfg] %s %s\n", d == WEBCFG_ALWAYS ? "always allowed" : "allowed",
                      sPending.ip.toString().c_str());
    }
}

void webCfgForgetBrowsers() {
    memset(sSessionTok, 0, sizeof sSessionTok);
    memset(sAlwaysTok, 0, sizeof sAlwaysTok);
    saveAlwaysTokens();
    Serial.println("[webcfg] forgot every allowed browser");
}
const char *webCfgApSsid() { return (sRunning && sApMode) ? sApSsid : ""; }

void webCfgUrl(char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = '\0';
    if (!sRunning) return;
    IPAddress ip;
    if (sApMode) {
        ip = WiFi.softAPIP();
    } else {
        if (WiFi.status() != WL_CONNECTED) return;
        ip = WiFi.localIP();
    }
    if (kWebCfgPort == 80) snprintf(out, cap, "http://%s", ip.toString().c_str());
    else snprintf(out, cap, "http://%s:%u", ip.toString().c_str(), (unsigned)kWebCfgPort);
}

// ── Page ─────────────────────────────────────────────────────────────────────
static void appendEscaped(String &out, const char *s) {
    for (; s && *s; s++) {
        switch (*s) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default:   out += *s; break;
        }
    }
}

// A JSON string, quotes included. Names and messages come off the air, so
// control bytes are escaped, and <, > and & too: the same helper writes into
// a <script> block, where "</script>" in a node name would end it.
static void appendJsonStr(String &out, const char *s) {
    out += '"';
    for (; s && *s; s++) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            out += '\\';
            out += (char)c;
        } else if (c < 0x20 || c == '<' || c == '>' || c == '&') {
            char esc[8];
            snprintf(esc, sizeof esc, "\\u%04x", c);
            out += esc;
        } else {
            out += (char)c;
        }
    }
    out += '"';
}

static void appendOption(String &out, const char *value, const char *label, bool selected) {
    out += "<option value=\"";
    appendEscaped(out, value);
    out += selected ? "\" selected>" : "\">";
    appendEscaped(out, label);
    out += "</option>";
}

static void appendCheckbox(String &out, const char *name, const char *label, bool on) {
    out += "<label><input type=checkbox name=";
    out += name;
    out += " value=1";
    out += on ? " checked>" : ">";
    out += label;
    out += "</label>";
}

static void appendTelemSelect(String &out, const char *name, const char *label, uint8_t mode) {
    out += "<label>";
    out += label;
    out += "<select name=";
    out += name;
    out += ">";
    appendOption(out, "0", "Deny", mode == MC_TELEM_DENY);
    appendOption(out, "1", "Per contact", mode == MC_TELEM_FLAGS);
    appendOption(out, "2", "Everyone", mode == MC_TELEM_ALL);
    out += "</select></label>";
}

static void sectionOpen(String &out, const char *id, const char *title, const char *desc) {
    out += "<section class=cfg-sec id=sec-";
    out += id;
    out += "><h2>";
    out += title;
    out += "</h2>";
    if (desc) {
        out += "<p class=sec-desc>";
        out += desc;
        out += "</p>";
    }
}

static void hex565(char *out, size_t cap, uint16_t c) {
    snprintf(out, cap, "#%02x%02x%02x", (unsigned)(((c >> 11) & 0x1F) * 255 / 31),
             (unsigned)(((c >> 5) & 0x3F) * 255 / 63), (unsigned)((c & 0x1F) * 255 / 31));
}

static uint32_t sCssHash = 0, sJsHash = 0;

// Doctype through the stylesheet link: the device's palette inline, so the
// first paint already wears it, then the cached sheet.
static void appendHead(String &out) {
    out += "<!doctype html><html><head><meta charset=utf-8>"
           "<meta name=viewport content='width=device-width,initial-scale=1'>"
           "<title>Camillia for MeshCore</title>";
    out += kAppFontsLink;
    WebThemeColors c;
    char vars[640];
    if (sHooks.themeColors && sHooks.themeColors(&c) && webThemeCssVars(c, vars, sizeof vars)) {
        out += "<style>";
        out += vars;
        out += "</style>";
    }
    char link[64];
    snprintf(link, sizeof link, "<link rel=stylesheet href='/app.css?v=%08lx'>", (unsigned long)sCssHash);
    out += link;
    out += "</head>";
}

// The theme in use as the picker's key: "p<preset>" or "c<custom slot>".
static void currentThemeKey(char *out, size_t cap) {
    if (uiThemeIsCustom(s_cfg.uiTheme)) {
        snprintf(out, cap, "c%d", uiThemeCustomSlot(s_cfg.uiTheme));
        return;
    }
    for (int i = 0; i < kUiThemePresetCount; i++) {
        if (kUiThemePresets[i].theme == s_cfg.uiTheme && kUiThemePresets[i].mode == s_cfg.uiMode) {
            snprintf(out, cap, "p%d", i);
            return;
        }
    }
    snprintf(out, cap, "p0");
}

static void appendThemeRow(String &out, bool first, const char *key, const char *name, uint16_t bg,
                           uint16_t panel, uint16_t panelAlt, uint16_t accent, bool light) {
    char hx[4][8];
    hex565(hx[0], sizeof hx[0], bg);
    hex565(hx[1], sizeof hx[1], panel);
    hex565(hx[2], sizeof hx[2], panelAlt);
    hex565(hx[3], sizeof hx[3], accent);
    if (!first) out += ',';
    out += "[\"";
    out += key;
    out += "\",";
    appendJsonStr(out, name);
    for (int i = 0; i < 4; i++) {
        out += ",\"";
        out += hx[i];
        out += '"';
    }
    out += light ? ",1]" : ",0]";
}

static void appendThemeTable(String &out) {
    out += "<script>var THEMES=[";
    char key[8];
    bool first = true;
    for (int i = 0; i < kUiThemePresetCount; i++) {
        const UiThemePresetLite &p = kUiThemePresets[i];
        snprintf(key, sizeof key, "p%d", i);
        appendThemeRow(out, first, key, p.name, p.bgMain, p.panelBg, p.panelAlt, p.accent,
                       p.mode == UI_MODE_LIGHT);
        first = false;
    }
    for (int s = 0; s < UI_CUSTOM_THEME_SLOTS; s++) {
        const UiCustomTheme *t = uiCustomThemeGet(s);
        if (!t) continue;
        char name[UI_CUSTOM_THEME_NAME_MAX + 1];
        snprintf(name, sizeof name, "%s", t->name);
        snprintf(key, sizeof key, "c%d", s);
        appendThemeRow(out, false, key, name, t->bgMain, t->panelBg, t->panelAlt, t->accent,
                       t->mode == UI_MODE_LIGHT);
    }
    out += "];</script>";
}

static const char kTabIcons[] =
    "<a data-tab=config href='#config'><svg viewBox='0 0 24 24'><circle cx='12' cy='12' r='3'/>"
    "<path d='M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M4.9 19.1L7 17M17 7l2.1-2.1'/>"
    "</svg>Config</a>"
    "<a data-tab=live href='#live'><svg viewBox='0 0 24 24'><path d='M3 12h4l3-7 4 14 3-7h4'/></svg>Live</a>"
    "<a data-tab=chat href='#chat'><svg viewBox='0 0 24 24'><path d='M4 5h16v11H9l-5 4z'/></svg>Chat</a>"
    "<a data-tab=map href='#map'><svg viewBox='0 0 24 24'><circle cx='12' cy='12' r='8'/>"
    "<circle cx='12' cy='12' r='2'/></svg>Nodes</a>"
    "<a data-tab=utils href='#utils'><svg viewBox='0 0 24 24'><path d='M14 6a4 4 0 0 0 5 5l-8 8a2 2 0 0 1-3-3z'/>"
    "</svg>Utilities</a>"
    "<a data-tab=about href='#about'><svg viewBox='0 0 24 24'><circle cx='12' cy='12' r='9'/>"
    "<path d='M12 11v6M12 7v.5'/></svg>About</a>";

static void appendHeader(String &out, const char *nodeName) {
    out += "<header class=app-hd><span class=nm>";
    appendEscaped(out, nodeName);
    out += "</span><span class=ln>Camillia for MeshCore</span><span class=chips>";

    const uint8_t *pk = the_mesh.identity().pub_key;
    char hex[PUB_KEY_SIZE * 2 + 1];
    for (int i = 0; i < PUB_KEY_SIZE; i++) snprintf(hex + i * 2, 3, "%02x", pk[i]);
    out += "<button type=button class='chip key-chip' onclick='copyKey(this)' "
           "title='Copy the public key' data-key=";
    out += hex;
    out += ">KEY ";
    out.concat(hex, 8);
    out += "&hellip;</button>";

    char buf[32];
    const uint8_t pct = batteryReadPercent();
    bool known = false;
    const bool ext = batteryExternalPowerPresent(&known) && known;
    snprintf(buf, sizeof buf, "%s%u%%", ext ? "&#9889;" : "", (unsigned)pct);
    out += "<span class='chip ";
    out += pct > 50 ? "chip-good" : (pct > 20 ? "chip-warn" : "chip-bad");
    out += "'>BAT <b>";
    out += buf;
    out += "</b></span><span class='chip ";
    if (!gpsIsEnabled())   out += "'>GPS off";
    else if (gpsHasFix())  out += "chip-good'>GPS fix";
    else                   out += "chip-warn'>GPS no fix";
    out += "</span></span></header>";
}

static void appendConfigForm(String &out) {
    char buf[96];
    out += "<form id=cfg-form method=post action=/save><input type=hidden name=tok value=";
    out += sFormToken;
    out += ">";

    // Radio & identity
    char nodeName[32] = "";
    the_mesh.nodeName(nodeName, sizeof nodeName);
    McRadioParams rp;
    the_mesh.radioParams(rp);
    const int preset = mcRadioPresetMatch(rp);

    sectionOpen(out, "radio", "Radio &amp; identity",
                "The radio settings must match the mesh you want to talk to.");
    out += "<label>Node name<input type=text name=name maxlength=31 required value=\"";
    appendEscaped(out, nodeName);
    out += "\"></label><label>Preset<select id=preset onchange=pick()>";
    appendOption(out, "-1", "Custom", preset < 0);
    for (int i = 0; i < kMcRadioPresetCount; i++) {
        snprintf(buf, sizeof buf, "%d", i);
        appendOption(out, buf, kMcRadioPresets[i].label, i == preset);
    }
    out += "</select></label>";
    snprintf(buf, sizeof buf, "%.3f", (double)rp.freq);
    out += "<label>Frequency (MHz)<input id=freq name=freq type=number step=0.001 min=150 max=960 value=";
    out += buf;
    out += "></label><div class=row2><label>Bandwidth (kHz)<select id=bw name=bw>";
    const int bwIdx = mcRadioBwIndex(rp.bw);
    for (int i = 0; i < kMcRadioBandwidthCount; i++) {
        char val[8];
        snprintf(val, sizeof val, "%d", i);
        snprintf(buf, sizeof buf, "%g", (double)kMcRadioBandwidths[i]);
        appendOption(out, val, buf, i == bwIdx);
    }
    out += "</select></label><label>Spreading factor<select id=sf name=sf>";
    for (int sf = kMcSfMin; sf <= kMcSfMax; sf++) {
        snprintf(buf, sizeof buf, "%d", sf);
        appendOption(out, buf, buf, sf == rp.sf);
    }
    out += "</select></label><label>Coding rate<select id=cr name=cr>";
    for (int cr = kMcCrMin; cr <= kMcCrMax; cr++) {
        char val[4];
        snprintf(val, sizeof val, "%d", cr);
        snprintf(buf, sizeof buf, "4/%d", cr);
        appendOption(out, val, buf, cr == rp.cr);
    }
    // Output power: the chip's setting plus any amplifier.
    const McTxStage st = the_mesh.txStage();
    out += "</select></label><label>TX power (dBm)<input name=tx type=number min=";
    out += (int)kMcTxPowerMin + st.gain_db;
    out += " max=";
    out += (int)st.chip_max + st.gain_db;
    out += " value=";
    out += (int)rp.tx_power + st.gain_db;
    out += "></label></div>";
#if defined(DEVICE_MESH_DECK)
    if (meshDeckPagerPresent()) {
        out += "<label>LoRa module<select name=pager>";
        appendOption(out, "0", "LoRa Pager", !the_mesh.pager1w());
        appendOption(out, "1", "LoRa Pager 1W", the_mesh.pager1w());
        out += "</select></label><p class=hint>Which Pager is fitted; the device cannot tell. The 1W "
               "adds an amplifier, so the same radio setting then reads about 8 dB higher.</p>";
        appendCheckbox(out, "pagerhp", "High power (Pager 1W)", the_mesh.pagerHighPower());
        out += "<p class=hint>Off holds the 1W to the standard Pager's 22 dBm.</p>";
    }
#endif
#if defined(DEVICE_TDISPLAY_P4)
    // Going to external asks, as on the device; Cancel puts the choice back.
    // data-cur is the saved value, so picking it again asks nothing.
    {
        const bool ext = the_mesh.externalAntenna();
        out += "<label>Antenna<select name=antenna data-cur=";
        out += ext ? "1" : "0";
        out += " onchange=\"if(this.value=='1'&&this.dataset.cur!='1'&&!confirm('Switching to "
               "external can damage the radio if the antenna is not attached. Attach the external "
               "antenna before pressing OK.'))this.value='0'\">";
        appendOption(out, "0", "Internal", !ext);
        appendOption(out, "1", "External", ext);
        out += "</select></label><p class=hint>Transmitting with nothing in the external socket can "
               "damage the radio.</p>";
    }
#endif
    out += "</section>";

    // Channels: listed and saved by the script (/api/channels), one at a time and
    // apart from this form, so none of these controls has a name.
    sectionOpen(out, "channels", "Channels",
                "Each channel saves on its own. Changing or deleting one clears its messages on this device.");
    out += "<div class=list id=ch-list></div><button type=button class=btn-2 id=ch-add>Add channel</button>"
           "<div class=map-wrap id=ch-edit hidden><h3 id=ch-title></h3>"
           "<label>Type<select id=ch-type><option value=0>Public</option><option value=1>Hashtag</option>"
           "<option value=2>Private</option></select></label>"
           "<label>Name<input type=text id=ch-name maxlength=31 autocomplete=off></label>"
           "<div id=ch-keyrow><label>Key (hex or base64)<input type=text id=ch-key maxlength=64 autocomplete=off "
           "autocapitalize=off spellcheck=false></label>"
           "<button type=button class=btn-2 id=ch-gen>Generate key</button></div>"
           "<p class=hint id=ch-hint></p>"
           "<button type=button id=ch-save>Save channel</button> "
           "<button type=button class=btn-2 id=ch-cancel>Cancel</button> "
           "<button type=button class=btn-danger id=ch-del>Delete</button></div>"
           "<p class=note id=ch-status role=status></p></section>";

    // Location
    sectionOpen(out, "location", "Location", nullptr);
#if !HAS_SYSTEM_SETTINGS   // the system's GPS: always on
    appendCheckbox(out, "gps", "GPS on", the_mesh.gpsEnabled());
#endif
    appendCheckbox(out, "share", "Share location in adverts", the_mesh.shareLocation());
    McMeshOpts o;
    the_mesh.meshOpts(o);
    const bool hasPos = o.manual_lat != 0 || o.manual_lon != 0;
    out += "<div class=row2><label>Manual latitude<input name=mlat type=number step=any min=-90 max=90 value=\"";
    if (hasPos) { snprintf(buf, sizeof buf, "%.6f", o.manual_lat / 1e6); out += buf; }
    out += "\"></label><label>Manual longitude<input name=mlon type=number step=any min=-180 max=180 value=\"";
    if (hasPos) { snprintf(buf, sizeof buf, "%.6f", o.manual_lon / 1e6); out += buf; }
    out += "\"></label></div><p class=hint>Used when GPS has no fix. Leave both empty for none.</p>"
           "<button type=button class=btn-2 id=pick-go aria-expanded=false aria-controls=pick-box>Pick on map</button>"
           "<div class=map-wrap id=pick-box hidden><div class=map-canvas id=pick-map></div>"
           "<p class=note id=pick-note></p></div></section>";

    // Contacts
    sectionOpen(out, "contacts", "Contacts", nullptr);
    out += "<label>Auto-add<select name=aa_mode>";
    appendOption(out, "0", "All", !o.manual_add);
    appendOption(out, "1", "Selected types", o.manual_add);
    out += "</select></label>";
    appendCheckbox(out, "aa_chat", "Chat", o.autoadd_config & MC_AUTOADD_CHAT);
    appendCheckbox(out, "aa_rptr", "Repeater", o.autoadd_config & MC_AUTOADD_REPEATER);
    appendCheckbox(out, "aa_room", "Room", o.autoadd_config & MC_AUTOADD_ROOM);
    appendCheckbox(out, "aa_sens", "Sensor", o.autoadd_config & MC_AUTOADD_SENSOR);
    appendCheckbox(out, "aa_over", "Overwrite the oldest when full", o.autoadd_config & MC_AUTOADD_OVERWRITE);
    out += "<label>Auto-add max hops<select name=aa_hops>";
    for (int h = 0; h <= kMcAutoAddHopsMax; h++) {
        char val[4];
        snprintf(val, sizeof val, "%d", h);
        if (h == 0) snprintf(buf, sizeof buf, "No limit");
        else if (h == 1) snprintf(buf, sizeof buf, "Direct only");
        else snprintf(buf, sizeof buf, "Up to %d hops", h - 1);
        appendOption(out, val, buf, h == o.autoadd_max_hops);
    }
    out += "</select></label><p class=hint>Types apply when auto-add is set to selected types.</p></section>";

    // Telemetry
    sectionOpen(out, "telemetry", "Telemetry", "Per contact: only contacts you allow on the device.");
    appendTelemSelect(out, "tm_base", "Battery", o.telem_base);
    appendTelemSelect(out, "tm_loc", "Location", o.telem_loc);
    appendTelemSelect(out, "tm_env", "Environment", o.telem_env);
    out += "</section>";

    // Companion: it only runs with a working radio.
    if (mcCompanionPin() != 0) {
        sectionOpen(out, "companion", "Companion", "The MeshCore phone app, over Bluetooth or USB.");
        appendCheckbox(out, "ble", "Bluetooth", mcCompanionBleOn());
        snprintf(buf, sizeof buf, "%06lu", (unsigned long)mcCompanionPin());
        out += "<label>Bluetooth PIN<input type=text name=pin inputmode=numeric pattern='[1-9][0-9]{5}' maxlength=6 value=";
        out += buf;
        out += "></label>";
        appendCheckbox(out, "usb", "USB companion", mcCompanionUsbOn());
        out += "</section>";
    }

    // Advanced
    sectionOpen(out, "advanced", "MeshCore advanced", "Leave these alone unless your mesh asks for them.");
    snprintf(buf, sizeof buf, "%.1f", (double)o.airtime_factor);
    out += "<label>Airtime factor (0 to 9)<input name=af type=number step=0.1 min=0 max=9 value=";
    out += buf;
    snprintf(buf, sizeof buf, "%.1f", (double)o.rx_delay_base);
    out += "></label><label>RX delay base (0 to 20, 0 off)<input name=rxd type=number step=0.1 min=0 max=20 value=";
    out += buf;
    out += "></label><label>Extra ACKs<select name=acks>";
    for (int i = 0; i <= kMcMultiAcksMax; i++) {
        snprintf(buf, sizeof buf, "%d", i);
        appendOption(out, buf, buf, i == o.multi_acks);
    }
    out += "</select></label><label>Path hash size<select name=ph>";
    for (int i = 0; i <= kMcPathHashModeMax; i++) {
        char val[4];
        snprintf(val, sizeof val, "%d", i);
        snprintf(buf, sizeof buf, "%d byte%s", i + 1, i ? "s" : "");
        appendOption(out, val, buf, i == o.path_hash_mode);
    }
    out += "</select></label>";
    appendCheckbox(out, "rxb", "RX boosted gain", o.rx_boost);
    appendCheckbox(out, "crep", "Client repeat", o.client_repeat);
    out += "<p class=hint>Client repeat works only on ";
    for (int i = 0; i < kMcRepeatFreqCount; i++) {
        snprintf(buf, sizeof buf, "%s%.3f", i ? ", " : "", kMcRepeatFreqs[i].lo_khz / 1000.0);
        out += buf;
    }
    out += " MHz.</p><label>Flood scope<input type=text name=scope maxlength=30 placeholder='none' value=\"";
    appendEscaped(out, o.scope_name);
    out += "\"></label></section>";

    // Wi-Fi
#if HAS_SYSTEM_SETTINGS   // the system's network: only what we use it for
    sectionOpen(out, "wifi", "Connections", nullptr);
#else
    sectionOpen(out, "wifi", "Wi-Fi", nullptr);
    appendCheckbox(out, "wifi", "Wi-Fi on", s_cfg.wifiEnabled);
#endif
    appendCheckbox(out, "global", "Global channel", the_mesh.globalEnabled());
    out += "<p class=hint>A public chat over the internet, shared with Camillia for Meshtastic. "
           "It never uses the radio. While on, your node name is announced there.</p>";
#if HAS_SYSTEM_SETTINGS
    out += "</section>";
#else
    out += "<label>Network (SSID)<input type=text name=ssid maxlength=32 value=\"";
    appendEscaped(out, s_cfg.wifiSsid);
    out += "\"></label><label>Password<input name=pass type=password maxlength=63 "
           "placeholder='unchanged'></label><p class=hint>Leave the password empty to keep the "
           "saved one.</p></section>";
#endif

    // Display
    sectionOpen(out, "display", "Display", nullptr);
#if HAS_RUNTIME_ORIENTATION
    out += "<label>Screen orientation<select name=orient>";
    {
        static const char *const kNames[UI_ORIENT_COUNT] = {"Landscape", "Portrait", "Portrait 180",
                                                            "Landscape 180"};
        for (uint8_t i = 0; i < UI_ORIENT_COUNT; i++) {
            char val[4];
            snprintf(val, sizeof val, "%u", (unsigned)i);
            appendOption(out, val, kNames[i], i == s_cfg.uiOrientation);
        }
    }
    out += "</select></label><p class=hint>Changing it restarts the device.</p>";
#endif
#if !HAS_SYSTEM_SETTINGS   // the system's display settings
    out += "<label>Brightness<select name=bright>";
    for (int pct = BRIGHTNESS_PCT_MIN; pct <= BRIGHTNESS_PCT_MAX; pct += BRIGHTNESS_PCT_STEP) {
        char val[8];
        snprintf(val, sizeof val, "%d", pct);
        snprintf(buf, sizeof buf, "%d%%", pct);
        appendOption(out, val, buf, pct == s_cfg.brightness);
    }
    out += "</select></label><label>Screen timeout<select name=scr>";
    for (int i = 0; i < kCfgScreenTimeoutCount; i++) {
        char val[12];
        snprintf(val, sizeof val, "%lu", (unsigned long)kCfgScreenTimeouts[i]);
        cfgScreenTimeoutLabel(kCfgScreenTimeouts[i], buf, sizeof buf);
        appendOption(out, val, buf, kCfgScreenTimeouts[i] == s_cfg.screenOnSecs);
    }
    out += "</select></label><label>Time zone<select name=tz>";
    {
        const int cur = tzOptionIndex(s_cfg.tzDef);
        if (cur < 0) appendOption(out, "", "Custom (keep)", true);   // from an imported file
        for (int i = 0; i < kTzOptionCount; i++)
            appendOption(out, kTzOptions[i].posix, kTzOptions[i].label, i == cur);
    }
    out += "</select></label>";
#endif
    out += "<label>Text size<select name=tsize>";
    {
        static const char *const kNames[] = {"Small", "Medium", "Large", "X-Large"};
        for (uint8_t i = 0; i <= FONT_SIZE_MAX; i++) {
            char val[4];
            snprintf(val, sizeof val, "%u", (unsigned)i);
            appendOption(out, val, kNames[i], i == s_cfg.fontSize);
        }
    }
    out += "</select></label><label>Chat style<select name=cstyle>";
    {
        static const char *const kNames[CHAT_STYLE_MAX + 1] = {"Classic", "Bubbles", "Outline", "IRC"};
        for (uint8_t i = 0; i <= CHAT_STYLE_MAX; i++) {
            if (!cfgChatStyleAllowed(i)) continue;
            char val[4];
            snprintf(val, sizeof val, "%u", (unsigned)i);
            appendOption(out, val, kNames[i], i == s_cfg.chatStyle);
        }
    }
    out += "</select></label>";
#if HAS_UI_THEMES
    char key[8];
    currentThemeKey(key, sizeof key);
    out += "<h3>Theme</h3><input type=hidden id=theme-in name=theme value=";
    out += key;
    out += "><div class=theme-filter><input type=search id=theme-filter placeholder='Filter themes' "
           "autocomplete=off><span id=theme-count></span></div><div id=theme-grid class=theme-grid>"
           "</div><p class=hint>A pick previews here; Save applies it to the device.</p>";
#endif
    out += "</section>";

#if HAS_AUDIO_ALERTS || HAS_KB_BLINK
    // Sound & Alerts. The T-Deck Pro has no speaker, only the keyboard blink.
    if (HAS_KB_BLINK || boardAudioPresent()) {
    sectionOpen(out, "sound", "Sound &amp; Alerts", nullptr);
#if HAS_AUDIO_ALERTS
    appendCheckbox(out, "amute", "Mute alerts", cfgAlertMuted(s_cfg.msgAlertSound));
    appendCheckbox(out, "ssnd", "Startup sound", s_cfg.splashMelodyEnabled);
    out += "<label>Alert sound<select name=asound>";
    {
        static const char *const kNames[] = {"Default", "Chirpy", "Bass"};
        const uint8_t cur = cfgAlertStyle(s_cfg.msgAlertSound);
        for (uint8_t i = 0; i < MSG_ALERT_SOUND_OFF; i++) {
            char val[4];
            snprintf(val, sizeof val, "%u", (unsigned)i);
            appendOption(out, val, kNames[i], i == cur);
        }
    }
    out += "</select></label>";
#if HAS_VOLUME_CONTROL
    out += "<label>Volume<select name=vol>";
    for (int pct = VOLUME_PCT_MIN; pct <= VOLUME_PCT_MAX; pct += VOLUME_PCT_STEP) {
        char val[8];
        snprintf(val, sizeof val, "%d", pct);
        snprintf(buf, sizeof buf, "%d%%", pct);
        appendOption(out, val, buf, pct == s_cfg.volumePct);
    }
    out += "</select></label>";
#endif
#if HAS_HAPTIC
    out += "<label>Vibration<select name=vib>";
    {
        static const char *const kStyles[HAPTIC_CFG_COUNT] = {"Off", "Pulse", "Gentle", "Long", "Heartbeat"};
        for (uint8_t i = 0; i < HAPTIC_CFG_COUNT; i++) {
            char val[4];
            snprintf(val, sizeof val, "%u", (unsigned)i);
            appendOption(out, val, kStyles[i], i == cfgHapticStyle(s_cfg));
        }
    }
    out += "</select></label>";
#endif
#endif
#if HAS_KB_BLINK
    appendCheckbox(out, "kblink",
#if defined(DEVICE_TDECK_PRO)
                   "Blink the keyboard for unread messages",
#else
                   "Blink the keyboard for unread messages while the screen is off",
#endif
                   s_cfg.kbBlinkEnabled);
    out += "<label>Blink timeout<select name=blto>";
    for (int i = 0; i < kNotifyLightTimeoutCount; i++) {
        char val[8];
        snprintf(val, sizeof val, "%u", (unsigned)kNotifyLightTimeouts[i].secs);
        appendOption(out, val, kNotifyLightTimeouts[i].label,
                     kNotifyLightTimeouts[i].secs == s_cfg.notifyLightTimeoutS);
    }
    out += "</select></label>";
#endif
    out += "</section>";
    }
#endif

#if HAS_KB_LIGHT_TIMEOUT
    // The T-Display P4's keyboard is an attachment.
    if (keyboardAttached()) {
    sectionOpen(out, "kblight", "Keyboard light", nullptr);
#if HAS_KB_BACKLIGHT_LEVEL
    out += "<label>Brightness<select name=kblvl>";
    {
        bool listed = false;
        char val[8];
        for (int i = 0; i < kKbBacklightLevelCount; i++) {
            const bool sel = kKbBacklightLevels[i].level == s_cfg.kbBacklightLevel;
            listed = listed || sel;
            snprintf(val, sizeof val, "%u", (unsigned)kKbBacklightLevels[i].level);
            appendOption(out, val, kKbBacklightLevels[i].label, sel);
        }
        if (!listed) {
            snprintf(val, sizeof val, "%u", (unsigned)s_cfg.kbBacklightLevel);
            appendOption(out, val, "Custom", true);
        }
    }
    out += "</select></label>";
#endif
    out += "<label>Light timeout<select name=kbto>";
    for (int i = 0; i < kKbLightTimeoutCount; i++) {
        char val[8];
        snprintf(val, sizeof val, "%u", (unsigned)kKbLightTimeouts[i].secs);
        appendOption(out, val, kKbLightTimeouts[i].label, kKbLightTimeouts[i].secs == s_cfg.kbLightTimeoutS);
    }
    out += "</select></label>";
    out += "</section>";
    }
#endif

    out += "<button type=submit>Save</button></form>";
}

static const char kOtherTabs[] =
    "<div class=tab-panel id=tab-live><div class=page-head><h2>Live</h2>"
    "<span class=note>Updates every 2 s</span></div>"
    "<div class=stat-grid id=live-stats></div><div class=chart-wrap>"
    "<div class=chart-box><div class=chart-head><b>Channel utilisation</b><span class=chart-stats id=st-util></span></div>"
    "<canvas class=chart-canvas id=cv-util></canvas><div class=chart-legend>"
    "<span class='swatch sw-chutil'></span>ChUtil (RX+TX) <span class='swatch sw-airutil'></span>Air TX</div></div>"
    "<div class=chart-box><div class=chart-head><b>SNR (dB)</b><span class=chart-stats id=st-sig></span></div>"
    "<canvas class=chart-canvas id=cv-sig></canvas></div>"
    "<div class=chart-box><div class=chart-head><b>RSSI (dBm)</b><span class=chart-stats id=st-rssi></span></div>"
    "<canvas class=chart-canvas id=cv-rssi></canvas></div></div>"
    "<h3>Recently heard</h3><div class=list id=live-heard></div></div>"

    "<div class=tab-panel id=tab-chat><div class=page-head><h2>Chat</h2></div>"
    "<div class=chat-top><select id=chat-sel aria-label='Conversation'></select></div>"
    "<div class=chat-feed id=chat-feed></div><div class=chat-compose>"
    "<textarea id=chat-text placeholder='Message' rows=3></textarea><div class=chat-compose-foot>"
    "<span class=chat-char-count id=chat-cap data-cap=0></span><span class=note id=chat-status></span>"
    "<button type=button id=chat-send>Send</button></div></div></div>"

    "<div class=tab-panel id=tab-map><div class=page-head><h2>Nodes</h2>"
    "<span class=note id=node-count></span><button type=button class=btn-2 id=node-refresh>Refresh</button></div>"
    "<input type=search id=nf-q placeholder='Search by name or key' autocomplete=off>"
    "<div class=node-filters>"
    "<label><input type=checkbox class=nf-type value=1 checked>Chat</label>"
    "<label><input type=checkbox class=nf-type value=2 checked>Repeater</label>"
    "<label><input type=checkbox class=nf-type value=3 checked>Room</label>"
    "<label><input type=checkbox class=nf-type value=4 checked>Sensor</label>"
    "<label><input type=checkbox class=nf-type value=0 checked>Other</label>"
    "<label><input type=checkbox id=nf-fav>Favourites</label>"
    "<label><input type=checkbox id=nf-loc>With location</label>"
    "<label><input type=checkbox id=nf-heard checked>Heard, not added</label></div>"
    "<div class=map-wrap><div class=map-canvas id=node-map></div>"
    "<p class=note id=map-note>Loading the map&hellip;</p></div>"
    "<div class=node-list id=node-list></div></div>"

    "<div class=tab-panel id=tab-utils><div class=page-head><h2>Utilities</h2></div>"
    "<div class=tool-card><h3>Advert</h3><p class=note>Tell nodes nearby (zero-hop) or the whole "
    "mesh (flood) that this node is here.</p>"
    "<button type=button data-advert=0>Zero-hop advert</button>"
    "<button type=button class=btn-2 data-advert=1>Flood advert</button>"
    "<p class=note id=advert-status></p></div>"
    "<div class=tool-card><h3>Discovery</h3><p class=note>Ask the nodes in range to answer, and "
    "see how well each side hears the other.</p>"
    "<button type=button id=disc-go>Discover</button><p class=note id=disc-status></p>"
    "<div class=list id=disc-list></div></div>"
    "<div class=tool-card><h3>Screenshot</h3><p class=note>Save what the device screen shows "
    "now as a PNG.</p><a class=btn href='/api/screenshot' target=_blank>Take screenshot</a></div>"
    "<div class=tool-card><h3>Restart</h3><p class=note>Restart the device. Settings are saved first.</p>"
    "<button type=button class=btn-danger id=reboot-go>Restart</button><p class=note id=reboot-status></p></div>"
    "</div>";

// The About page: who made this and where to find more, with the same QR codes
// the device shows, as inline SVG so they work on the device's own
// hotspot with no internet.
static void appendAboutQr(String &out, const AboutQrCode &q) {
    out += "<figure style='margin:0;text-align:center'><a href='";
    out += q.url;
    out += "' target=_blank rel=noopener style='display:block;width:180px;max-width:42vw;margin:auto'>";
    const size_t cap = 256 + (size_t)q.size * q.size * 16;
    char *svg = (char *)malloc(cap);
    if (svg && aboutQrSvg(q, svg, cap)) out += svg;
    free(svg);
    out += "</a><figcaption class=note><a href='";
    out += q.url;
    out += "' target=_blank rel=noopener>";
    out += q.url;
    out += "</a></figcaption></figure>";
}

static void appendAboutTab(String &out) {
    char madeBy[96];
    snprintf(madeBy, sizeof madeBy, kAboutMadeBy, kAboutAuthor);
    out += "<div class=tab-panel id=tab-about><div class=page-head><h2>About</h2></div>"
           "<div class=tool-card><h3>";
    out += kAboutName;
    out += "</h3><p class=note>Version ";
    out += APP_VERSION;
    out += "<br>Hardware ";
    out += mcBoardName();
    out += "</p><p>";
    appendEscaped(out, madeBy);
    out += "</p><p>";
    out += kAboutBio;
    out += "</p></div><div style='display:flex;flex-wrap:wrap;gap:24px;justify-content:center'>";
    appendAboutQr(out, kAboutQrSite);
    appendAboutQr(out, kAboutQrGithub);
    out += "</div><div class=tool-card style='margin-top:24px'><h3>";
    out += kAboutThanksTitle;
    out += "</h3><p>";
    out += kAboutThanks;
    out += "</p>";
    appendAboutQr(out, kAboutQrWadamesh);
    out += "</div></div>";
}

static void sendPage(const char *message, bool isError) {
    char buf[96];
    String page;
    page.reserve(22000);
    appendHead(page);

    char nodeName[32] = "";
    the_mesh.nodeName(nodeName, sizeof nodeName);
    page += "<body data-tab=config>";
    appendHeader(page, nodeName);
    page += "<div class=app><nav class=app-rail aria-label=Pages>"
            "<a data-tab=config href='#config' class=active>Config</a><div id=rail-secs></div>"
            "<a data-tab=live href='#live'>Live</a><a data-tab=chat href='#chat'>Chat</a>"
            "<a data-tab=map href='#map'>Nodes</a><a data-tab=utils href='#utils'>Utilities</a>"
            "<a data-tab=about href='#about'>About</a>"
            "</nav><main class=app-main>";
    page += "<p class=notice-err id=gone hidden>This browser is no longer allowed. Reload the page "
            "to ask the device.</p>";
    if (message && message[0]) {
        page += isError ? "<p class=notice-err>" : "<p class=notice>";
        appendEscaped(page, message);
        page += "</p>";
    }
    if (sApMode) {
        page += "<p class=notice>Connected to the device's own network: the map needs the "
                "device on your Wi-Fi.</p>";
    }
    page += "<div class=secbar><b id=sec-current>Config</b><button type=button class=btn-2 "
            "onclick=\"appOpenSheet('sheet-secs')\">Sections &#9662;</button></div>"
            "<div class='tab-panel active' id=tab-config>";
    appendConfigForm(page);
    page += "</div>";
    page += kOtherTabs;
    appendAboutTab(page);
    page += "</main></div><nav class=tabbar aria-label=Pages>";
    page += kTabIcons;
    page += "</nav><div class=scrim id=scrim></div><div class=sheet id=sheet-secs></div>"
            "<div class=savebar id=savebar><span id=save-count></span>"
            "<button type=button class=btn-2 id=save-discard>Discard</button>"
            "<button type=submit form=cfg-form>Save</button></div>";

    appendThemeTable(page);
    // The preset picker fills in the four link fields; the device decides
    // what they amount to when the form comes back.
    page += "<script>const P=[";
    for (int i = 0; i < kMcRadioPresetCount; i++) {
        const McRadioPreset &p = kMcRadioPresets[i];
        snprintf(buf, sizeof buf, "%s[%.3f,%d,%u,%u]", i ? "," : "", (double)p.freq,
                 mcRadioBwIndex(p.bw), (unsigned)p.sf, (unsigned)p.cr);
        page += buf;
    }
    page += "];function pick(){const i=+document.getElementById('preset').value;if(i<0)return;"
            "const p=P[i];document.getElementById('freq').value=p[0];"
            "document.getElementById('bw').value=p[1];document.getElementById('sf').value=p[2];"
            "document.getElementById('cr').value=p[3];}</script>";
    snprintf(buf, sizeof buf, "<script src='/app.js?v=%08lx'></script>", (unsigned long)sJsHash);
    page += buf;
    page += "</body></html>";

    sServer.sendHeader("Cache-Control", "no-store");
    sServer.send(200, "text/html; charset=utf-8", page);
}

static void sendGate(int code, const String &body) {
    String page;
    appendHead(page);
    page += "<body><div class=gate><h2>Camillia for MeshCore</h2>";
    page += body;
    page += "</div></body></html>";
    sServer.sendHeader("Cache-Control", "no-store");
    sServer.send(code, "text/html; charset=utf-8", page);
}

static void sendNotice(int code, const char *text) {
    String body = "<p class=notice-err>";
    appendEscaped(body, text);
    body += "</p>";
    sendGate(code, body);
}

static void sendWaitingPage() {
    String body = "<p class=notice id=m>Waiting for approval on the device...</p><script>const n='";
    body += sPending.nonce;
    body += "',m=document.getElementById('m');"
            "function poll(){fetch('/approve?n='+n,{cache:'no-store'}).then(r=>r.text()).then(t=>{"
            "if(t=='ok')location.reload();"
            "else if(t=='wait')setTimeout(poll,1500);"
            "else{m.className='notice-err';m.textContent=t=='denied'?'Denied on the device.'"
            ":'The request expired. Reload the page to ask again.';}"
            "}).catch(()=>setTimeout(poll,3000));}poll();</script>";
    sendGate(200, body);
}

// True when the browser holds a valid token. Otherwise answers the request:
// for a page load, by asking the device; for anything else, with a refusal.
static bool authorised(bool mayAsk) {
    char tok[kTokenHex + 1];
    requestToken(tok);
    if (tokenKnown(tok)) return true;
    if (!mayAsk) {
        sendNotice(403, "Not allowed. Reload the page to ask the device.");
        return false;
    }

    const IPAddress ip = sServer.client().remoteIP();
    if (sDeniedUntilMs && ip == sDeniedIp && (int32_t)(millis() - sDeniedUntilMs) < 0) {
        sendNotice(403, "Denied on the device.");
        return false;
    }
    if (sPending.active && sPending.ip != ip) {
        sendNotice(503, "Another device is waiting for approval. Try again in a moment.");
        return false;
    }
    if (!sPending.active) {
        sPending = PendingApproval{};
        sPending.active = true;
        sPending.ip = ip;
        sPending.sinceMs = millis();
        snprintf(sPending.nonce, sizeof sPending.nonce, "%08lx%08lx",
                 (unsigned long)esp_random(), (unsigned long)esp_random());
        Serial.printf("[webcfg] %s asks to connect\n", ip.toString().c_str());
        if (sHooks.approvalRequested) sHooks.approvalRequested(ip.toString().c_str());
    }
    sendWaitingPage();
    return false;
}

static void handleRoot() {
    if (!authorised(/*mayAsk=*/true)) return;
    sendPage(nullptr, false);
}

// Polled by the waiting page. Answers "wait", "ok" (with the cookie),
// "denied" or "gone".
static void handleApprove() {
    sServer.sendHeader("Cache-Control", "no-store");
    const IPAddress ip = sServer.client().remoteIP();
    if (!sPending.active || ip != sPending.ip || sServer.arg("n") != sPending.nonce) {
        sServer.send(200, "text/plain", "gone");
        return;
    }
    switch (sPending.decision) {
        case WEBCFG_PENDING:
            sServer.send(200, "text/plain", "wait");
            return;
        case WEBCFG_DENY:
            endPending();
            sServer.send(200, "text/plain", "denied");
            return;
        default: break;
    }
    char tok[kTokenHex + 1];
    makeToken(tok);
    const bool always = sPending.decision == WEBCFG_ALWAYS;
    if (always) addAlwaysToken(tok);
    else        addSessionToken(tok);
    String cookie = String(kCookieName) + "=" + tok + "; Path=/; HttpOnly; SameSite=Strict";
    if (always) cookie += "; Max-Age=31536000";
    sServer.sendHeader("Set-Cookie", cookie);
    endPending();
    sServer.send(200, "text/plain", "ok");
}

static bool argInt(const char *name, long &out) {
    if (!sServer.hasArg(name)) return false;
    const String &v = sServer.arg(name);
    char *end = nullptr;
    out = strtol(v.c_str(), &end, 10);
    return end && end != v.c_str() && *end == '\0';
}

// Restarts from webCfgLoop(), once the answer being sent has gone out.
static uint32_t sRebootAtMs = 0;

static void rebootSoon(uint32_t inMs) {
    sRebootAtMs = millis() + inMs;
    if (!sRebootAtMs) sRebootAtMs = 1;
}

static void handleSave() {
    if (!authorised(/*mayAsk=*/false)) return;
    if (sServer.arg("tok") != sFormToken) {
        sendPage("The form had expired; nothing was saved. Try again.", true);
        return;
    }

    // Everything is checked before anything is applied, so a bad field saves
    // nothing rather than half the form.
    const String name = sServer.arg("name");
    String trimmed = name;
    trimmed.trim();
    if (trimmed.isEmpty() || trimmed.length() > 31) {
        sendPage("Node name must be 1 to 31 bytes.", true);
        return;
    }

    McRadioParams rp;
    the_mesh.radioParams(rp);
    long bwIdx = -1, sf = 0, cr = 0, tx = 0;
    char *end = nullptr;
    const String &freqText = sServer.arg("freq");
    const double freq = strtod(freqText.c_str(), &end);
    if (!end || end == freqText.c_str() || !argInt("bw", bwIdx) || !argInt("sf", sf)
        || !argInt("cr", cr) || !argInt("tx", tx) || bwIdx < 0
        || bwIdx >= kMcRadioBandwidthCount) {
        sendPage("Radio settings incomplete; nothing was saved.", true);
        return;
    }
    rp.freq = (float)freq;
    rp.bw = kMcRadioBandwidths[bwIdx];
    rp.sf = (uint8_t)constrain(sf, 0L, 255L);
    rp.cr = (uint8_t)constrain(cr, 0L, 255L);
    // The form was drawn with the current module's gain, so it is read with it too.
    const McTxStage st = the_mesh.txStage();
    tx = constrain(tx, -128L, 127L) - st.gain_db;
    rp.tx_power = (int8_t)constrain(tx, -128L, 127L);
    if (!mcRadioValid(rp) || sf != rp.sf || cr != rp.cr || tx > st.chip_max) {
        sendPage("Radio settings out of range; nothing was saved.", true);
        return;
    }

    const String ssid = sServer.arg("ssid");
    const String pass = sServer.arg("pass");
    if (ssid.length() >= sizeof(s_cfg.wifiSsid) || pass.length() >= sizeof(s_cfg.wifiPass)) {
        sendPage("Wi-Fi name or password too long; nothing was saved.", true);
        return;
    }
    long bright = s_cfg.brightness, scr = (long)s_cfg.screenOnSecs;
#if !HAS_SYSTEM_SETTINGS
    argInt("bright", bright);
    argInt("scr", scr);
#endif
    bool scrKnown = false;
    for (int i = 0; i < kCfgScreenTimeoutCount; i++) {
        if ((long)kCfgScreenTimeouts[i] == scr) scrKnown = true;
    }
    if (!scrKnown) scr = (long)s_cfg.screenOnSecs;

    McMeshOpts o;
    the_mesh.meshOpts(o);
    long aaMode = 0, aaHops = 0, tmB = 0, tmL = 0, tmE = 0, acks = 0, ph = 0;
    if (!argInt("aa_mode", aaMode) || !argInt("aa_hops", aaHops) || !argInt("tm_base", tmB)
        || !argInt("tm_loc", tmL) || !argInt("tm_env", tmE) || !argInt("acks", acks)
        || !argInt("ph", ph) || aaMode < 0 || aaMode > 1 || aaHops < 0
        || aaHops > kMcAutoAddHopsMax || tmB < 0 || tmB > MC_TELEM_ALL || tmL < 0
        || tmL > MC_TELEM_ALL || tmE < 0 || tmE > MC_TELEM_ALL || acks < 0
        || acks > kMcMultiAcksMax || ph < 0 || ph > kMcPathHashModeMax) {
        sendPage("MeshCore settings incomplete; nothing was saved.", true);
        return;
    }
    o.manual_add = (uint8_t)aaMode;
    o.autoadd_config = (sServer.hasArg("aa_chat") ? MC_AUTOADD_CHAT : 0)
                     | (sServer.hasArg("aa_rptr") ? MC_AUTOADD_REPEATER : 0)
                     | (sServer.hasArg("aa_room") ? MC_AUTOADD_ROOM : 0)
                     | (sServer.hasArg("aa_sens") ? MC_AUTOADD_SENSOR : 0)
                     | (sServer.hasArg("aa_over") ? MC_AUTOADD_OVERWRITE : 0);
    o.autoadd_max_hops = (uint8_t)aaHops;
    o.telem_base = (uint8_t)tmB;
    o.telem_loc = (uint8_t)tmL;
    o.telem_env = (uint8_t)tmE;
    o.multi_acks = (uint8_t)acks;
    o.path_hash_mode = (uint8_t)ph;
    o.rx_boost = sServer.hasArg("rxb");
    o.client_repeat = sServer.hasArg("crep");
    {
        const String &af = sServer.arg("af");
        const String &rxd = sServer.arg("rxd");
        char *e1 = nullptr, *e2 = nullptr;
        const double afv = strtod(af.c_str(), &e1);
        const double rxv = strtod(rxd.c_str(), &e2);
        if (!e1 || e1 == af.c_str() || *e1 || !e2 || e2 == rxd.c_str() || *e2
            || !(afv >= 0 && afv <= kMcAirtimeMax) || !(rxv >= 0 && rxv <= kMcRxDelayMax)) {
            sendPage("Airtime factor or RX delay out of range; nothing was saved.", true);
            return;
        }
        o.airtime_factor = (float)afv;
        o.rx_delay_base = (float)rxv;
    }
    String scope = sServer.arg("scope");
    scope.trim();
    if (scope.length() > kMcScopeNameMax) {
        sendPage("Flood scope is at most 30 bytes; nothing was saved.", true);
        return;
    }
    snprintf(o.scope_name, sizeof o.scope_name, "%s", scope.c_str());
    {
        String la = sServer.arg("mlat"), lo = sServer.arg("mlon");
        la.trim();
        lo.trim();
        if (la.isEmpty() && lo.isEmpty()) {
            o.manual_lat = o.manual_lon = 0;
        } else {
            char *e1 = nullptr, *e2 = nullptr;
            const double lat = strtod(la.c_str(), &e1);
            const double lon = strtod(lo.c_str(), &e2);
            if (!e1 || e1 == la.c_str() || *e1 || !e2 || e2 == lo.c_str() || *e2
                || !(lat >= -90 && lat <= 90) || !(lon >= -180 && lon <= 180)) {
                sendPage("Manual position needs both latitude and longitude; nothing was saved.", true);
                return;
            }
            o.manual_lat = (int32_t)lround(lat * 1e6);
            o.manual_lon = (int32_t)lround(lon * 1e6);
        }
    }
    if (!mcOptsValid(o)) {
        sendPage("MeshCore settings out of range; nothing was saved.", true);
        return;
    }
    if (o.client_repeat && !mcRepeatFreqAllowed((uint32_t)lround(rp.freq * 1000.0))) {
        sendPage("Client repeat is not allowed on this frequency; nothing was saved.", true);
        return;
    }
    // The theme: "p<preset>" or "c<custom slot>"; anything else keeps the current one.
    uint8_t newTheme = s_cfg.uiTheme, newMode = s_cfg.uiMode;
#if HAS_UI_THEMES
    {
        const String &t = sServer.arg("theme");
        char *e = nullptr;
        const long n = t.length() > 1 ? strtol(t.c_str() + 1, &e, 10) : -1;
        if (e && !*e && t[0] == 'p' && n >= 0 && n < kUiThemePresetCount) {
            newTheme = kUiThemePresets[n].theme;
            newMode = kUiThemePresets[n].mode;
        } else if (e && !*e && t[0] == 'c' && n >= 0 && n < UI_CUSTOM_THEME_SLOTS && uiCustomThemeGet((int)n)) {
            newTheme = uiThemeFromCustomSlot((int)n);
            newMode = uiCustomThemeGet((int)n)->mode;
        }
    }
#endif
    long pin = mcCompanionPin();
    const String &pinText = sServer.arg("pin");
    if (pin != 0 && pinText.length() && (!argInt("pin", pin) || pinText.length() != 6 || pin < 100000)) {
        sendPage("Bluetooth PIN must be six digits, not starting with 0; nothing was saved.", true);
        return;
    }

    // Apply.
    bool ok = the_mesh.setNodeName(trimmed.c_str());
#if defined(DEVICE_MESH_DECK)
    if (meshDeckPagerPresent()) {
        const bool is1w = sServer.arg("pager") == "1";
        const bool high = sServer.hasArg("pagerhp");
        if (is1w != the_mesh.pager1w() || high != the_mesh.pagerHighPower()) {
            ok = the_mesh.setPager(is1w, high) && ok;
            rp.tx_power = mcTxChipDbm(the_mesh.txStage(), rp.tx_power);
        }
    }
#endif
#if defined(DEVICE_TDISPLAY_P4)
    // A form without the field (an old page left open) changes nothing.
    if (sServer.hasArg("antenna")) {
        ok = the_mesh.setExternalAntenna(sServer.arg("antenna") == "1") && ok;
    }
#endif
    McRadioParams cur;
    the_mesh.radioParams(cur);
    if (cur.freq != rp.freq || cur.bw != rp.bw || cur.sf != rp.sf || cur.cr != rp.cr
        || cur.tx_power != rp.tx_power) {
        ok = the_mesh.setRadio(rp) && ok;
    }

#if !HAS_SYSTEM_SETTINGS   // not on the page
    const bool gpsOn = sServer.hasArg("gps");
    if (gpsOn != the_mesh.gpsEnabled()) {
        ok = the_mesh.setGpsEnabled(gpsOn) && ok;
        if (sHooks.gpsChanged) sHooks.gpsChanged(gpsOn);
    }
#endif
    const bool globalOn = sServer.hasArg("global");
    if (globalOn != the_mesh.globalEnabled()) {
        ok = the_mesh.setGlobalEnabled(globalOn) && ok;
        if (sHooks.globalChanged) sHooks.globalChanged();
    }
    const bool shareOn = sServer.hasArg("share");
    if (shareOn != the_mesh.shareLocation()) ok = the_mesh.setShareLocation(shareOn) && ok;
    ok = the_mesh.setMeshOpts(o) && ok;
    if (mcCompanionPin() != 0) {   // the companion only exists with a working radio
        if ((uint32_t)pin != mcCompanionPin()) ok = mcCompanionSetPin((uint32_t)pin) && ok;
        const bool bleOn = sServer.hasArg("ble");
        if (bleOn != mcCompanionBleOn()) ok = mcCompanionSetBle(bleOn) && ok;
        const bool usbOn = sServer.hasArg("usb");
        if (usbOn != mcCompanionUsbOn()) mcCompanionSetUsb(usbOn);
    }

    bool uiDirty = false;
    const uint8_t brightPct = cfgCoerceBrightness((int)bright);
    long tsize = s_cfg.fontSize;
    argInt("tsize", tsize);
    if (tsize < 0 || tsize > FONT_SIZE_MAX) tsize = s_cfg.fontSize;
    long cstyle = s_cfg.chatStyle;
    argInt("cstyle", cstyle);
    if (!cfgChatStyleAllowed((int)cstyle)) cstyle = s_cfg.chatStyle;
    if (brightPct != s_cfg.brightness || (uint32_t)scr != s_cfg.screenOnSecs
        || (uint8_t)tsize != s_cfg.fontSize || (uint8_t)cstyle != s_cfg.chatStyle) {
        s_cfg.brightness = brightPct;
        s_cfg.screenOnSecs = (uint32_t)scr;
        s_cfg.fontSize = (uint8_t)tsize;
        s_cfg.chatStyle = (uint8_t)cstyle;
        uiDirty = true;
        if (sHooks.displayChanged) sHooks.displayChanged();
    }

#if !HAS_SYSTEM_SETTINGS   // not on the page
    // Only a zone from the list: anything else keeps the current one.
    const String &tz = sServer.arg("tz");
    const int tzIdx = tz.isEmpty() ? -1 : tzOptionIndex(tz.c_str());
    if (tzIdx >= 0 && strcmp(s_cfg.tzDef, kTzOptions[tzIdx].posix) != 0) {
        snprintf(s_cfg.tzDef, sizeof s_cfg.tzDef, "%s", kTzOptions[tzIdx].posix);
        setenv("TZ", s_cfg.tzDef, 1);
        tzset();
        uiDirty = true;
    }
#endif

#if HAS_KB_LIGHT_TIMEOUT
    {
        long lvl = s_cfg.kbBacklightLevel, kbTo = s_cfg.kbLightTimeoutS;
        argInt("kbto", kbTo);
        bool lightChanged = false;
#if HAS_KB_BACKLIGHT_LEVEL
        argInt("kblvl", lvl);
#endif
        const uint8_t newLvl = cfgCoerceKbBacklightLevel((int)lvl);
        const uint16_t newTo = cfgCoerceKbLightTimeout(kbTo);
        if (newLvl != s_cfg.kbBacklightLevel || newTo != s_cfg.kbLightTimeoutS) {
            s_cfg.kbBacklightLevel = newLvl;
            s_cfg.kbLightTimeoutS = newTo;
            lightChanged = true;
        }
#if HAS_KB_BLINK
        long blTo = s_cfg.notifyLightTimeoutS;
        argInt("blto", blTo);
        const uint16_t newBlTo = cfgCoerceNotifyLightTimeout(blTo);
        const bool blink = sServer.hasArg("kblink");
        if (blink != s_cfg.kbBlinkEnabled || newBlTo != s_cfg.notifyLightTimeoutS) {
            s_cfg.kbBlinkEnabled = blink;
            s_cfg.notifyLightTimeoutS = newBlTo;
            lightChanged = true;
        }
#endif
        if (lightChanged) {
            uiDirty = true;
            if (sHooks.kbLightChanged) sHooks.kbLightChanged();
        }
    }
#endif

#if HAS_AUDIO_ALERTS
    if (boardAudioPresent()) {   // the form has these fields only then
#if HAS_HAPTIC
        long vib = cfgHapticStyle(s_cfg);
        argInt("vib", vib);
        if (vib >= 0 && vib < HAPTIC_CFG_COUNT && vib != cfgHapticStyle(s_cfg)) {
            cfgSetHapticStyle(s_cfg, (uint8_t)vib);
            uiDirty = true;
        }
#endif
        long style = cfgAlertStyle(s_cfg.msgAlertSound);
        argInt("asound", style);
        if (style < 0 || style >= MSG_ALERT_SOUND_OFF) style = cfgAlertStyle(s_cfg.msgAlertSound);
        if (sServer.hasArg("ssnd") != s_cfg.splashMelodyEnabled) {
            s_cfg.splashMelodyEnabled = !s_cfg.splashMelodyEnabled;
            uiDirty = true;
        }
        const uint8_t packed = cfgAlertSoundPack((uint8_t)style, sServer.hasArg("amute"));
        if (packed != s_cfg.msgAlertSound) {
            s_cfg.msgAlertSound = packed;
            uiDirty = true;
        }
#if HAS_VOLUME_CONTROL
        long vol = s_cfg.volumePct;
        argInt("vol", vol);
        const uint8_t volPct = cfgCoerceVolume((int)vol);
        if (volPct != s_cfg.volumePct) {
            s_cfg.volumePct = volPct;
            uiDirty = true;
        }
#endif
    }
#endif

    const bool themeChanged = newTheme != s_cfg.uiTheme || newMode != s_cfg.uiMode;
    bool restart = themeChanged;
#if HAS_RUNTIME_ORIENTATION
    long orient = s_cfg.uiOrientation;
    argInt("orient", orient);
    if (orient >= 0 && orient < UI_ORIENT_COUNT && orient != s_cfg.uiOrientation) {
        s_cfg.uiOrientation = (uint8_t)orient;
        uiDirty = true;
        restart = true;
    }
#endif
    if (themeChanged) {
        s_cfg.uiTheme = newTheme;
        s_cfg.uiMode = newMode;
        uiDirty = true;
    }
    if (restart && sHooks.themeChanged) sHooks.themeChanged();

    // Wi-Fi last: in station mode, changing it may end this very connection.
    const bool wifiOn = HAS_SYSTEM_SETTINGS || sServer.hasArg("wifi");
    const bool ssidChanged = !HAS_SYSTEM_SETTINGS && ssid.length() && strcmp(ssid.c_str(), s_cfg.wifiSsid) != 0;
    const bool passChanged = !HAS_SYSTEM_SETTINGS && pass.length() > 0;
    if (wifiOn != s_cfg.wifiEnabled) {
        s_cfg.wifiEnabled = wifiOn;
        uiDirty = true;
    }
    if (uiDirty) markConfigDirty();

    if (restart) {
        sendPage(ok ? "Saved. The device is restarting to apply it. Turn Web config on again "
                      "on the device, then reload this page."
                    : "Some settings could not be saved. The device is restarting to apply it; "
                      "turn Web config on again there, then reload this page.", !ok);
        rebootSoon(2500);   // the page still has its script and styles to fetch
    } else {
        sendPage(ok ? "Saved." : "Some settings could not be saved.", !ok);
    }

    if ((ssidChanged || passChanged) && sHooks.setWifi) {
        sHooks.setWifi(ssid.length() ? ssid.c_str() : s_cfg.wifiSsid,
                       passChanged ? pass.c_str() : (ssidChanged ? "" : s_cfg.wifiPass));
    }
    if (uiDirty && sHooks.wifiEnabledChanged) sHooks.wifiEnabledChanged();
}

// ── Static assets ────────────────────────────────────────────────────────────
// Public, like the page's first paint needs; nothing in them is private. The
// hash in the URL changes with the bytes, so they cache for a year.
static void sendAsset(const char *type, const char *data) {
    sServer.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
    sServer.send_P(200, type, data, strlen(data));
}
static void handleCss() { sendAsset("text/css; charset=utf-8", kAppCss); }
static void handleJs() { sendAsset("application/javascript; charset=utf-8", kAppJs); }

// ── JSON API ─────────────────────────────────────────────────────────────────
// The same approval as the page, and, for anything that acts, the page's
// form token, so another site cannot drive it through the browser's cookie.
static bool apiAllowed(bool acts) {
    if (!authorised(/*mayAsk=*/false)) return false;
    if (acts && sServer.arg("tok") != sFormToken) {
        sServer.send(403, "text/plain", "The page has expired; reload it.");
        return false;
    }
    return true;
}

static void sendJson(const String &body) {
    sServer.sendHeader("Cache-Control", "no-store");
    sServer.send(200, "application/json", body);
}

// Long answers go out in pieces rather than as one heap string.
class JsonStream {
public:
    JsonStream() {
        sServer.sendHeader("Cache-Control", "no-store");
        sServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
        sServer.send(200, "application/json", "");
        buf_.reserve(kChunk + 256);
    }
    String &out() { return buf_; }
    void maybeFlush() {
        if (buf_.length() >= kChunk) flush();
    }
    void end() {
        flush();
        sServer.sendContent("");
    }

private:
    static constexpr unsigned kChunk = 1400;
    void flush() {
        if (buf_.length()) sServer.sendContent(buf_);
        buf_ = "";
    }
    String buf_;
};

static void appendPrefixHex(String &out, const uint8_t *p, int n) {
    char hx[3];
    for (int i = 0; i < n; i++) {
        snprintf(hx, sizeof hx, "%02x", p[i]);
        out += hx;
    }
}

// "c<channel>" or "d<12 hex digits of the public-key prefix>".
static bool parseThreadKey(const String &k, McThreadKey &out) {
    memset(&out, 0, sizeof out);
    if (k.length() >= 2 && k[0] == 'c') {
        char *end = nullptr;
        const long idx = strtol(k.c_str() + 1, &end, 10);
        ChannelDetails ch;
        if (!end || *end || idx < 0) return false;
        const bool global = idx == CHAN_GLOBAL && gcEnabled();
        if (!global && (idx >= MESH_CHANNELS || !the_mesh.channelAt((int)idx, ch) || !ch.name[0])) {
            return false;
        }
        out.is_channel = true;
        out.channel_idx = (uint8_t)idx;
        return true;
    }
    if (k.length() == 13 && k[0] == 'd') {
        for (int i = 0; i < 6; i++) {
            const char pair[3] = {k[1 + i * 2], k[2 + i * 2], 0};
            if (!isxdigit((unsigned char)pair[0]) || !isxdigit((unsigned char)pair[1])) return false;
            out.pub_prefix[i] = (uint8_t)strtoul(pair, nullptr, 16);
        }
        out.is_channel = false;
        return true;
    }
    return false;
}

static void appendFloat(String &out, float v, int decimals) {
    char b[16];
    snprintf(b, sizeof b, "%.*f", decimals, isfinite(v) ? (double)v : 0.0);
    out += b;
}

static void appendChart(String &out, const char *name, int which) {
    float v[64];
    const int n = sHooks.chartSnapshot ? sHooks.chartSnapshot(which, v, 64) : 0;
    out += ",\"";
    out += name;
    out += "\":[";
    for (int i = 0; i < n; i++) {
        if (i) out += ',';
        appendFloat(out, v[i], 1);
    }
    out += ']';
}

struct HeardRow {
    char name[32];
    uint8_t type;
    uint8_t hops;
    bool added;
    uint32_t lastmod;
};

static void considerHeard(HeardRow *rows, int &n, int cap, const ContactInfo &c, bool added) {
    if (!c.lastmod) return;
    int at = n;
    while (at > 0 && rows[at - 1].lastmod < c.lastmod) at--;
    if (at >= cap) return;
    if (n < cap) n++;
    memmove(&rows[at + 1], &rows[at], sizeof(HeardRow) * (n - 1 - at));
    snprintf(rows[at].name, sizeof rows[at].name, "%s", c.name);
    rows[at].type = c.type;
    rows[at].hops = c.out_path_len;
    rows[at].added = added;
    rows[at].lastmod = c.lastmod;
}

static void handleApiLive() {
    if (!apiAllowed(false)) return;
    McRadioStats s;
    the_mesh.radioStats(s);
    String j;
    j.reserve(2600);
    char b[200];
    snprintf(b, sizeof b,
             "{\"s\":{\"rx\":%lu,\"tx\":%lu,\"err\":%lu,\"frx\":%lu,\"drx\":%lu,\"ftx\":%lu,"
             "\"dtx\":%lu,\"nf\":%d,\"txair\":%lu,\"rxair\":%lu,\"rssi\":",
             (unsigned long)s.pktsRecv, (unsigned long)s.pktsSent, (unsigned long)s.recvErrors,
             (unsigned long)s.recvFlood, (unsigned long)s.recvDirect, (unsigned long)s.sentFlood,
             (unsigned long)s.sentDirect, (int)s.noiseFloor, (unsigned long)s.txAirMs,
             (unsigned long)s.rxAirMs);
    j += b;
    appendFloat(j, s.lastRssi, 0);
    j += ",\"snr\":";
    appendFloat(j, s.lastSnr, 2);
    j += '}';
    appendChart(j, "ch", WEBCFG_CHART_CHUTIL);
    appendChart(j, "air", WEBCFG_CHART_AIRTX);
    appendChart(j, "snr", WEBCFG_CHART_SNR);
    appendChart(j, "rssi", WEBCFG_CHART_RSSI);

    static constexpr int kHeardMax = 15;
    HeardRow rows[kHeardMax];
    int n = 0;
    ContactInfo c;
    for (int i = 0, cnt = the_mesh.contactCount(); i < cnt; i++) {
        if (the_mesh.contactAt(i, c)) considerHeard(rows, n, kHeardMax, c, true);
    }
    for (int i = 0, cnt = the_mesh.heardCount(); i < cnt; i++) {
        if (the_mesh.heardAt(i, c)) considerHeard(rows, n, kHeardMax, c, false);
    }
    const uint32_t now = the_mesh.rtcNow();
    j += ",\"h\":[";
    for (int i = 0; i < n; i++) {
        if (i) j += ',';
        j += "{\"n\":";
        appendJsonStr(j, rows[i].name);
        snprintf(b, sizeof b, ",\"t\":%u,\"hp\":%d,\"a\":%d,\"ago\":%ld}", rows[i].type,
                 rows[i].hops == 0xFF ? -1 : (int)rows[i].hops, rows[i].added ? 1 : 0,
                 now >= rows[i].lastmod ? (long)(now - rows[i].lastmod) : -1L);
        j += b;
    }
    j += "]}";
    sendJson(j);
}

static void handleApiThreads() {
    if (!apiAllowed(false)) return;
    String j = "[";
    bool first = true;
    char b[48];
    for (int i = 0; i < MESH_CHANNELS; i++) {
        ChannelDetails ch;
        if (!the_mesh.channelAt(i, ch) || !ch.name[0]) continue;
        McThreadKey k = {};
        k.is_channel = true;
        k.channel_idx = (uint8_t)i;
        snprintf(b, sizeof b, "%s{\"k\":\"c%d\",\"c\":1,\"u\":%d,\"n\":", first ? "" : ",", i,
                 the_mesh.unread(k));
        j += b;
        appendJsonStr(j, ch.name);
        j += '}';
        first = false;
    }
    // After the channels: the page opens on the first one listed.
    if (gcEnabled()) {
        snprintf(b, sizeof b, "%s{\"k\":\"c%d\",\"c\":1,\"u\":%d,", first ? "" : ",", CHAN_GLOBAL,
                 chatUnread(McMesh::channelKey((uint8_t)CHAN_GLOBAL)));
        j += b;
        j += "\"n\":\"Global (internet)\"}";
        first = false;
    }
    static constexpr int kDmMax = 48;
    McThreadKey *dms = (McThreadKey *)malloc(sizeof(McThreadKey) * kDmMax);
    const int nd = dms ? the_mesh.dmThreads(dms, kDmMax) : 0;
    for (int i = 0; i < nd; i++) {
        ContactInfo c;
        const bool known = the_mesh.contactByPrefix(dms[i].pub_prefix, c);
        j += first ? "{\"k\":\"d" : ",{\"k\":\"d";
        appendPrefixHex(j, dms[i].pub_prefix, 6);
        // x: a repeater's terminal rather than a conversation.
        snprintf(b, sizeof b, "\",\"c\":0,\"x\":%d,\"u\":%d,\"n\":",
                 known && c.type == MC_TYPE_REPEATER ? 1 : 0, the_mesh.unread(dms[i]));
        j += b;
        if (known) {
            appendJsonStr(j, c.name);
        } else {
            j += "\"";
            appendPrefixHex(j, dms[i].pub_prefix, 6);
            j += "\"";
        }
        j += '}';
        first = false;
    }
    free(dms);
    j += ']';
    sendJson(j);
}

static void handleApiMsgs() {
    if (!apiAllowed(false)) return;
    McThreadKey k;
    if (!parseThreadKey(sServer.arg("k"), k)) {
        sServer.send(400, "text/plain", "Unknown conversation.");
        return;
    }
    static constexpr int kMsgMax = 100;
    const int count = chatMsgCount(k);
    const int from = count > kMsgMax ? count - kMsgMax : 0;
    JsonStream js;
    char b[96];
    snprintf(b, sizeof b, "{\"cap\":%u,\"m\":[",
             (unsigned)(k.is_channel ? chatTextCap(k) : the_mesh.directTextCap()));
    js.out() += b;
    ChatMsg m;
    bool first = true;
    for (int i = from; i < count; i++) {
        if (!chatMsgAt(k, i, m)) continue;
        m.sender[sizeof m.sender - 1] = '\0';
        m.text[sizeof m.text - 1] = '\0';
        snprintf(b, sizeof b, "%s{\"ts\":%lu,\"q\":%lu,\"o\":%d,\"a\":%d,\"h\":%d,\"s\":", first ? "" : ",",
                 (unsigned long)m.ts, (unsigned long)m.seq, m.outgoing ? 1 : 0, (int)m.ack,
                 m.hops == 0xFF ? -1 : (int)m.hops);
        js.out() += b;
        appendJsonStr(js.out(), m.sender);
        js.out() += ",\"t\":";
        appendJsonStr(js.out(), m.body());
        if (m.outgoing && m.rpt_n > 0) {
            // Repeaters heard passing it on, and the names of those kept.
            snprintf(b, sizeof b, ",\"r\":%u,\"rn\":[", (unsigned)m.rpt_n);
            js.out() += b;
            const int kept = m.rpt_n < McStore::kMaxRepeaterIds ? m.rpt_n : McStore::kMaxRepeaterIds;
            for (int r = 0; r < kept; r++) {
                char name[40];
                the_mesh.hopName(m.rpt[r], m.rpt_sz, name, sizeof name);
                if (r) js.out() += ',';
                appendJsonStr(js.out(), name);
            }
            js.out() += ']';
        }
        if (m.reaction_n > 0) {
            js.out() += ",\"x\":[";
            for (int r = 0; r < m.reaction_n; r++) {
                js.out() += r ? ",[" : "[";
                appendJsonStr(js.out(), m.reaction[r].emoji);
                snprintf(b, sizeof b, ",%u]", (unsigned)m.reaction[r].n);
                js.out() += b;
            }
            js.out() += ']';
        }
        js.out() += '}';
        first = false;
        js.maybeFlush();
    }
    js.out() += "]}";
    js.end();
    // Reading it here counts as reading it on the device.
    chatMarkRead(k);
}

static void handleApiSend() {
    if (!apiAllowed(true)) return;
    McThreadKey k;
    if (!parseThreadKey(sServer.arg("k"), k)) {
        sServer.send(400, "text/plain", "Unknown conversation.");
        return;
    }
    String text = sServer.arg("t");
    text.trim();
    const size_t cap = k.is_channel ? chatTextCap(k) : the_mesh.directTextCap();
    if (text.isEmpty() || text.length() > cap) {
        sServer.send(400, "text/plain", "The message is empty or too long.");
        return;
    }
    bool sent;
    if (k.is_channel) {
        sent = chatSend(k, text.c_str());
    } else {
        ContactInfo c;
        if (!the_mesh.contactByPrefix(k.pub_prefix, c)) {
            sServer.send(400, "text/plain", "That contact is gone.");
            return;
        }
        sent = c.type == MC_TYPE_ROOM ? the_mesh.sendRoomPost(k.pub_prefix, text.c_str())
                                      : the_mesh.sendDirectText(k.pub_prefix, text.c_str());
    }
    if (!sent) {
        sServer.send(500, "text/plain", chatIsGlobal(k) ? "Global is offline or busy. Try again."
                                                      : "The radio could not send it.");
        return;
    }
    sendJson("{\"ok\":1}");
}

static void appendNode(String &out, const ContactInfo &c, bool added, uint32_t now) {
    out += "{\"k\":\"";
    appendPrefixHex(out, c.id.pub_key, 6);
    out += "\",\"n\":";
    appendJsonStr(out, c.name);
    char b[128];
    snprintf(b, sizeof b, ",\"t\":%u,\"f\":%d,\"a\":%d,\"hp\":%d,\"lat\":%ld,\"lon\":%ld,\"ago\":",
             c.type, (c.flags & 0x01) ? 1 : 0, added ? 1 : 0,
             c.out_path_len == 0xFF ? -1 : (int)c.out_path_len, (long)c.gps_lat, (long)c.gps_lon);
    out += b;
    if (c.lastmod && now >= c.lastmod) out += String((unsigned long)(now - c.lastmod));
    else                               out += "null";
    out += '}';
}

static void handleApiNodes() {
    if (!apiAllowed(false)) return;
    JsonStream js;
    int32_t lat = 0, lon = 0;
    const bool hasSelf = the_mesh.selfPosition(lat, lon);
    char b[64];
    snprintf(b, sizeof b, "{\"self\":{\"lat\":%ld,\"lon\":%ld},\"c\":[", hasSelf ? (long)lat : 0L,
             hasSelf ? (long)lon : 0L);
    js.out() += b;
    const uint32_t now = the_mesh.rtcNow();
    ContactInfo c;
    bool first = true;
    for (int i = 0, n = the_mesh.contactCount(); i < n; i++) {
        if (!the_mesh.contactAt(i, c)) continue;
        if (!first) js.out() += ',';
        appendNode(js.out(), c, true, now);
        first = false;
        js.maybeFlush();
    }
    js.out() += "],\"h\":[";
    first = true;
    for (int i = 0, n = the_mesh.heardCount(); i < n; i++) {
        if (!the_mesh.heardAt(i, c)) continue;
        if (!first) js.out() += ',';
        appendNode(js.out(), c, false, now);
        first = false;
        js.maybeFlush();
    }
    js.out() += "]}";
    js.end();
}

// The channel slots in use. Keys stay on the device: a private channel says only
// how long its key is.
static void handleApiChannels() {
    if (!apiAllowed(false)) return;
    JsonStream js;
    String &j = js.out();
    char b[56];
    snprintf(b, sizeof b, "{\"max\":%d,\"c\":[", (int)MESH_CHANNELS);
    j += b;
    bool first = true;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        ChannelDetails ch;
        if (!the_mesh.channelAt(i, ch) || !ch.name[0]) continue;
        snprintf(b, sizeof b, "%s{\"i\":%d,\"t\":%d,\"b\":%d,\"n\":", first ? "" : ",", i,
                 (int)mcChannelKind(ch.channel.secret, ch.name),
                 mcChannelKeyLen(ch.channel.secret) * 8);
        j += b;
        appendJsonStr(j, ch.name);
        j += '}';
        first = false;
        js.maybeFlush();
    }
    j += "]}";
    js.end();
}

// Saves (t, n, k) or deletes (del) one slot; i is -1 to add one.
static void handleApiChannelSet() {
    if (!apiAllowed(true)) return;
    long slot = -1, kind = -1;
    if (!argInt("i", slot) || slot < -1 || slot >= MESH_CHANNELS) {
        sServer.send(400, "text/plain", "No such channel.");
        return;
    }
    int used = 0, empty = -1;
    ChannelDetails ch;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        if (the_mesh.channelAt(i, ch)) used++;
        else if (empty < 0) empty = i;
    }
    const bool adding = slot < 0;
    const bool have = !adding && the_mesh.channelAt((int)slot, ch) && ch.name[0];
    if (!adding && !have) {
        sServer.send(409, "text/plain", "That channel is no longer there.");
        return;
    }
    if (sServer.arg("del") == "1") {
        if (adding || used <= 1) {   // the chat needs somewhere to land
            sServer.send(400, "text/plain", "The last channel cannot be deleted.");
            return;
        }
        if (!the_mesh.setChannel((int)slot, "", "")) {
            sServer.send(500, "text/plain", "The channel could not be deleted.");
            return;
        }
        sendJson("{\"ok\":1}");
        return;
    }
    if (adding && empty < 0) {
        sServer.send(400, "text/plain", "Every channel slot is in use.");
        return;
    }
    if (!argInt("t", kind) || kind < 0 || kind > (long)McChanKind::Private) {
        sServer.send(400, "text/plain", "Unknown channel type.");
        return;
    }
    String name = sServer.arg("n"), key = sServer.arg("k");
    name.trim();
    key.trim();
    McChannelEdit edit;
    const char *err = mcChannelResolve((McChanKind)kind, name.c_str(), key.c_str(),
                                       have ? ch.name : nullptr,
                                       have ? ch.channel.secret : nullptr, edit);
    if (err) {
        sServer.send(400, "text/plain", err);
        return;
    }
    if (adding) slot = empty;
    if (!(have && mcChannelMatches(ch.name, ch.channel.secret, edit.name, edit.psk))
        && !the_mesh.setChannel((int)slot, edit.name, edit.psk)) {
        sServer.send(500, "text/plain", "The channel could not be saved.");
        return;
    }
    sendJson("{\"ok\":1}");
}

static void handleApiAdvert() {
    if (!apiAllowed(true)) return;
    const bool flood = sServer.arg("f") == "1";
    if (!the_mesh.sendAdvert(flood)) {
        sServer.send(500, "text/plain", "The radio could not send it.");
        return;
    }
    sendJson("{\"ok\":1}");
}

static void handleApiDiscoverStart() {
    if (!apiAllowed(true)) return;
    if (!the_mesh.startDiscovery()) {
        sServer.send(500, "text/plain", "The radio is not ready.");
        return;
    }
    sendJson("{\"ok\":1}");
}

static void handleApiDiscover() {
    if (!apiAllowed(false)) return;
    String j = "{\"r\":[";
    McDiscovered d;
    char b[64];
    bool first = true;
    for (int i = 0, n = the_mesh.discoveredCount(); i < n; i++) {
        if (!the_mesh.discoveredAt(i, d)) continue;
        if (!first) j += ',';
        first = false;
        j += "{\"k\":\"";
        appendPrefixHex(j, d.prefix, 6);
        j += "\",\"n\":";
        ContactInfo c;
        appendJsonStr(j, the_mesh.contactByPrefix(d.prefix, c) ? c.name : "");
        snprintf(b, sizeof b, ",\"t\":%u,\"them\":%.2f,\"us\":%.2f}", d.type, d.snrThemX4 / 4.0,
                 d.snrUsX4 / 4.0);
        j += b;
    }
    j += "]}";
    sendJson(j);
}

static void handleApiReboot() {
    if (!apiAllowed(true)) return;
    sendJson("{\"ok\":1}");
    rebootSoon(500);
}

static void handleApiScreenshot() {
    if (!apiAllowed(false)) return;
    size_t len = 0;
    uint8_t *png = sHooks.screenshotPng ? sHooks.screenshotPng(&len) : nullptr;
    if (!png) {
        sServer.send(503, "text/plain", "Screenshot capture failed.");
        return;
    }
    char name[48];
    char node[32] = "";
    the_mesh.nodeName(node, sizeof node);
    size_t j = 0;
    char clean[24] = "";
    for (size_t i = 0; node[i] && j < sizeof clean - 1; i++) {
        const unsigned char c = (unsigned char)node[i];
        if (isalnum(c) || c == '-' || c == '_') clean[j++] = (char)c;
        else if (c == ' ' || c == '.') clean[j++] = '_';
    }
    clean[j] = '\0';
    snprintf(name, sizeof name, "inline; filename=\"%s_screen.png\"", j ? clean : "camillia");
    sServer.sendHeader("Cache-Control", "no-store");
    sServer.sendHeader("Content-Disposition", name);
    sServer.setContentLength(len);
    sServer.send(200, "image/png", "");
    sServer.sendContent((const char *)png, len);
    free(png);
}

static void handleNotFound() {
    sServer.sendHeader("Location", "/");
    sServer.send(302, "text/plain", "");
}

// ── Lifecycle ────────────────────────────────────────────────────────────────
bool webCfgStart(bool apMode) {
    if (sRunning) webCfgStop();

    snprintf(sFormToken, sizeof sFormToken, "%08lx%08lx", (unsigned long)esp_random(),
             (unsigned long)esp_random());

    sApMode = apMode;
    if (apMode) {
        uint8_t mac[6] = {};
        WiFi.macAddress(mac);
        snprintf(sApSsid, sizeof sApSsid, "Camillia-%02X%02X", mac[4], mac[5]);
        const wifi_mode_t mode = WiFi.getMode();
        WiFi.mode((mode == WIFI_STA || mode == WIFI_AP_STA) ? WIFI_AP_STA : WIFI_AP);
        // Open: a browser still has to be allowed on the device.
        if (!WiFi.softAP(sApSsid)) {
            Serial.println("[webcfg] SoftAP failed");
            if (mode == WIFI_OFF) WiFi.mode(WIFI_OFF);
            return false;
        }
    } else {
        sApSsid[0] = '\0';
        const wifi_mode_t mode = WiFi.getMode();
        if (mode == WIFI_OFF) WiFi.mode(WIFI_STA);
    }
    // Power save makes the page crawl: every request waits a beacon interval.
    // But once the BT controller is up (it stays up after Bluetooth is turned
    // off), ESP-IDF's coexistence needs modem sleep, so it stays on.
#if !defined(MC_BLE_COMPANION) || MC_BLE_COMPANION
    if (esp_bt_controller_get_status() != ESP_BT_CONTROLLER_STATUS_ENABLED) WiFi.setSleep(false);
#else
    WiFi.setSleep(false);
#endif

    sServer.on("/", HTTP_GET, handleRoot);
    sServer.on("/save", HTTP_POST, handleSave);
    sServer.on("/approve", HTTP_GET, handleApprove);
    sServer.on("/app.css", HTTP_GET, handleCss);
    sServer.on("/app.js", HTTP_GET, handleJs);
    sServer.on("/api/live", HTTP_GET, handleApiLive);
    sServer.on("/api/threads", HTTP_GET, handleApiThreads);
    sServer.on("/api/msgs", HTTP_GET, handleApiMsgs);
    sServer.on("/api/send", HTTP_POST, handleApiSend);
    sServer.on("/api/nodes", HTTP_GET, handleApiNodes);
    sServer.on("/api/channels", HTTP_GET, handleApiChannels);
    sServer.on("/api/channels", HTTP_POST, handleApiChannelSet);
    sServer.on("/api/advert", HTTP_POST, handleApiAdvert);
    sServer.on("/api/discover", HTTP_GET, handleApiDiscover);
    sServer.on("/api/discover", HTTP_POST, handleApiDiscoverStart);
    sServer.on("/api/reboot", HTTP_POST, handleApiReboot);
    sServer.on("/api/screenshot", HTTP_GET, handleApiScreenshot);
    if (!sCssHash) {
        sCssHash = webAssetHash(kAppCss);
        sJsHash = webAssetHash(kAppJs);
    }
    sServer.onNotFound(handleNotFound);
    static const char *kHeaders[] = {"Cookie"};
    sServer.collectHeaders(kHeaders, 1);
    memset(sSessionTok, 0, sizeof sSessionTok);
    loadAlwaysTokens();
    sPending = PendingApproval{};
    sDeniedUntilMs = 0;
    sServer.begin();
    sRunning = true;
    Serial.printf("[webcfg] started (%s)\n", apMode ? sApSsid : "station");
    return true;
}

void webCfgStop() {
    if (!sRunning) return;
    sServer.stop();
    sRunning = false;
    if (sApMode) {
        WiFi.softAPdisconnect(true);
        const wifi_mode_t mode = WiFi.getMode();
        if (mode == WIFI_AP_STA) WiFi.mode(WIFI_STA);
        else if (mode == WIFI_AP) WiFi.mode(WIFI_OFF);
    }
    WiFi.setSleep(true);
    sApMode = false;
    sApSsid[0] = '\0';
    endPending();
    memset(sSessionTok, 0, sizeof sSessionTok);
    Serial.println("[webcfg] stopped");
}

void webCfgLoop() {
    // Ahead of the running check: a Wi-Fi change saved with it may have stopped us.
    if (sRebootAtMs && (int32_t)(millis() - sRebootAtMs) >= 0) {
        Serial.println("[webcfg] restart asked for");
        flushPersistentState();
        the_mesh.saveNow();
        gcSaveNow();
        delay(100);
        ESP.restart();
    }
    if (!sRunning) return;
    sServer.handleClient();
    if (sPending.active) {
        const uint32_t now = millis();
        if (sPending.decision == WEBCFG_PENDING) {
            if (now - sPending.sinceMs >= kApprovalTimeoutMs) {
                denyPending();
                if (sHooks.approvalEnded) sHooks.approvalEnded();
            }
        } else if (now - sPending.decidedMs >= kPickupTimeoutMs) {
            endPending();
        }
    }
}
