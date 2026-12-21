// SPDX-License-Identifier: GPL-3.0-or-later
// Web config for Camillia for MeshCore. Adapted from camillia-mt's web_config
// (same author, GPL-3.0): the same idea -- a settings page served by the
// device, on its station address or its own SoftAP -- reduced to the fields
// the Settings screen has. There is no password: a new browser is let in only
// once someone allows it on the device. See web_config.h.
#include "web_config.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>

#include "config_io.h"
#include "config_store.h"
#include "mc/mc_companion.h"
#include "mc/mc_mesh.h"
#include "mc/mc_opts.h"
#include "mc/mc_radio.h"

static WebServer sServer(80);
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
    snprintf(out, cap, "http://%s", ip.toString().c_str());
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

static void appendOption(String &out, const char *value, const char *label, bool selected) {
    out += "<option value=\"";
    appendEscaped(out, value);
    out += selected ? "\" selected>" : "\">";
    appendEscaped(out, label);
    out += "</option>";
}

static void appendCheckbox(String &out, const char *name, const char *label, bool on) {
    out += "<label class=chk><input type=checkbox name=";
    out += name;
    out += " value=1";
    out += on ? " checked>" : ">";
    out += label;
    out += "</label>";
}

static void appendTelemSelect(String &out, const char *name, const char *label, uint8_t mode) {
    out += "<label>";
    out += label;
    out += "</label><select name=";
    out += name;
    out += ">";
    appendOption(out, "0", "Deny", mode == MC_TELEM_DENY);
    appendOption(out, "1", "Per contact", mode == MC_TELEM_FLAGS);
    appendOption(out, "2", "Everyone", mode == MC_TELEM_ALL);
    out += "</select>";
}

static const char kPageHead[] PROGMEM =
    "<!doctype html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Camillia for MeshCore</title><style>"
    "body{font-family:system-ui,sans-serif;background:#0b1d42;color:#e6eefc;margin:0;padding:12px}"
    "main{max-width:520px;margin:auto}h1{font-size:1.3em;color:#ff9db8}"
    "fieldset{border:1px solid #3a5f9e;border-radius:8px;margin:12px 0;padding:10px}"
    "legend{color:#9fc2ff;padding:0 6px}label{display:block;margin:8px 0 2px}"
    "input,select{width:100%;box-sizing:border-box;padding:6px;border-radius:5px;"
    "border:1px solid #4c76ba;background:#102b61;color:#e6eefc}"
    ".chk{display:flex;gap:8px;align-items:center}.chk input{width:auto}"
    "button{margin-top:12px;padding:10px 18px;border:0;border-radius:6px;background:#d0457a;"
    "color:#fff;font-size:1em}.msg{padding:8px;border-radius:6px;background:#1d4a2c}"
    ".err{background:#5a1d2a}small{color:#9fb6dc}"
    "</style></head><body><main><h1>Camillia for MeshCore</h1>";

static void sendPage(const char *message, bool isError) {
    char buf[96];
    String page;
    page.reserve(16000);
    page += FPSTR(kPageHead);
    if (message && message[0]) {
        page += isError ? "<p class='msg err'>" : "<p class=msg>";
        appendEscaped(page, message);
        page += "</p>";
    }

    page += "<form method=post action=/save><input type=hidden name=tok value=";
    page += sFormToken;
    page += ">";

    // Radio & identity
    char nodeName[32] = "";
    the_mesh.nodeName(nodeName, sizeof nodeName);
    McRadioParams rp;
    the_mesh.radioParams(rp);
    const int preset = mcRadioPresetMatch(rp);

    page += "<fieldset><legend>Radio &amp; identity</legend>";
    page += "<label>Node name</label><input name=name maxlength=31 required value=\"";
    appendEscaped(page, nodeName);
    page += "\"><label>Preset</label><select id=preset onchange=pick()>";
    appendOption(page, "-1", "Custom", preset < 0);
    for (int i = 0; i < kMcRadioPresetCount; i++) {
        snprintf(buf, sizeof buf, "%d", i);
        appendOption(page, buf, kMcRadioPresets[i].label, i == preset);
    }
    page += "</select>";
    snprintf(buf, sizeof buf, "%.3f", (double)rp.freq);
    page += "<label>Frequency (MHz)</label><input id=freq name=freq type=number step=0.001 min=150 max=960 value=";
    page += buf;
    page += "><label>Bandwidth (kHz)</label><select id=bw name=bw>";
    const int bwIdx = mcRadioBwIndex(rp.bw);
    for (int i = 0; i < kMcRadioBandwidthCount; i++) {
        char val[8];
        snprintf(val, sizeof val, "%d", i);
        snprintf(buf, sizeof buf, "%g", (double)kMcRadioBandwidths[i]);
        appendOption(page, val, buf, i == bwIdx);
    }
    page += "</select><label>Spreading factor</label><select id=sf name=sf>";
    for (int sf = kMcSfMin; sf <= kMcSfMax; sf++) {
        snprintf(buf, sizeof buf, "%d", sf);
        appendOption(page, buf, buf, sf == rp.sf);
    }
    page += "</select><label>Coding rate</label><select id=cr name=cr>";
    for (int cr = kMcCrMin; cr <= kMcCrMax; cr++) {
        char val[4];
        snprintf(val, sizeof val, "%d", cr);
        snprintf(buf, sizeof buf, "4/%d", cr);
        appendOption(page, val, buf, cr == rp.cr);
    }
    snprintf(buf, sizeof buf, "%d", (int)rp.tx_power);
    page += "</select><label>TX power (dBm, -9 to 22)</label>"
            "<input name=tx type=number min=-9 max=22 value=";
    page += buf;
    page += "></fieldset>";

    // Location
    page += "<fieldset><legend>Location</legend>";
    appendCheckbox(page, "gps", "GPS on", the_mesh.gpsEnabled());
    appendCheckbox(page, "share", "Share location in adverts", the_mesh.shareLocation());
    McMeshOpts o;
    the_mesh.meshOpts(o);
    const bool hasPos = o.manual_lat != 0 || o.manual_lon != 0;
    page += "<label>Manual latitude</label><input name=mlat type=number step=any min=-90 max=90 value=\"";
    if (hasPos) { snprintf(buf, sizeof buf, "%.6f", o.manual_lat / 1e6); page += buf; }
    page += "\"><label>Manual longitude</label><input name=mlon type=number step=any min=-180 max=180 value=\"";
    if (hasPos) { snprintf(buf, sizeof buf, "%.6f", o.manual_lon / 1e6); page += buf; }
    page += "\"><small>Used when GPS has no fix. Leave both empty for none.</small></fieldset>";

    // Contacts
    page += "<fieldset><legend>Contacts</legend><label>Auto-add</label><select name=aa_mode>";
    appendOption(page, "0", "All", !o.manual_add);
    appendOption(page, "1", "Selected types", o.manual_add);
    page += "</select>";
    appendCheckbox(page, "aa_chat", "Chat", o.autoadd_config & MC_AUTOADD_CHAT);
    appendCheckbox(page, "aa_rptr", "Repeater", o.autoadd_config & MC_AUTOADD_REPEATER);
    appendCheckbox(page, "aa_room", "Room", o.autoadd_config & MC_AUTOADD_ROOM);
    appendCheckbox(page, "aa_sens", "Sensor", o.autoadd_config & MC_AUTOADD_SENSOR);
    appendCheckbox(page, "aa_over", "Overwrite the oldest when full", o.autoadd_config & MC_AUTOADD_OVERWRITE);
    page += "<label>Auto-add max hops</label><select name=aa_hops>";
    for (int h = 0; h <= kMcAutoAddHopsMax; h++) {
        char val[4];
        snprintf(val, sizeof val, "%d", h);
        if (h == 0) snprintf(buf, sizeof buf, "No limit");
        else if (h == 1) snprintf(buf, sizeof buf, "Direct only");
        else snprintf(buf, sizeof buf, "Up to %d hops", h - 1);
        appendOption(page, val, buf, h == o.autoadd_max_hops);
    }
    page += "</select><small>Types apply when auto-add is set to selected types.</small></fieldset>";

    // Telemetry
    page += "<fieldset><legend>Telemetry</legend>";
    appendTelemSelect(page, "tm_base", "Battery", o.telem_base);
    appendTelemSelect(page, "tm_loc", "Location", o.telem_loc);
    appendTelemSelect(page, "tm_env", "Environment", o.telem_env);
    page += "<small>Per contact: only contacts you allow on the device.</small></fieldset>";

    // Companion: it only runs with a working radio.
    if (mcCompanionPin() != 0) {
        page += "<fieldset><legend>Companion (phone app)</legend>";
        appendCheckbox(page, "ble", "Bluetooth", mcCompanionBleOn());
        snprintf(buf, sizeof buf, "%06lu", (unsigned long)mcCompanionPin());
        page += "<label>Bluetooth PIN</label><input name=pin inputmode=numeric pattern='[1-9][0-9]{5}' maxlength=6 value=";
        page += buf;
        page += ">";
        appendCheckbox(page, "usb", "USB companion", mcCompanionUsbOn());
        page += "</fieldset>";
    }

    // Advanced
    page += "<fieldset><details><summary>MeshCore advanced</summary>";
    snprintf(buf, sizeof buf, "%.1f", (double)o.airtime_factor);
    page += "<label>Airtime factor (0 to 9)</label><input name=af type=number step=0.1 min=0 max=9 value=";
    page += buf;
    snprintf(buf, sizeof buf, "%.1f", (double)o.rx_delay_base);
    page += "><label>RX delay base (0 to 20, 0 off)</label><input name=rxd type=number step=0.1 min=0 max=20 value=";
    page += buf;
    page += "><label>Extra ACKs</label><select name=acks>";
    for (int i = 0; i <= kMcMultiAcksMax; i++) {
        snprintf(buf, sizeof buf, "%d", i);
        appendOption(page, buf, buf, i == o.multi_acks);
    }
    page += "</select><label>Path hash size</label><select name=ph>";
    for (int i = 0; i <= kMcPathHashModeMax; i++) {
        char val[4];
        snprintf(val, sizeof val, "%d", i);
        snprintf(buf, sizeof buf, "%d byte%s", i + 1, i ? "s" : "");
        appendOption(page, val, buf, i == o.path_hash_mode);
    }
    page += "</select>";
    appendCheckbox(page, "rxb", "RX boosted gain", o.rx_boost);
    appendCheckbox(page, "crep", "Client repeat", o.client_repeat);
    page += "<small>Client repeat works only on ";
    for (int i = 0; i < kMcRepeatFreqCount; i++) {
        snprintf(buf, sizeof buf, "%s%.3f", i ? ", " : "", kMcRepeatFreqs[i].lo_khz / 1000.0);
        page += buf;
    }
    page += " MHz.</small><label>Flood scope</label><input name=scope maxlength=30 placeholder='none' value=\"";
    appendEscaped(page, o.scope_name);
    page += "\"></details></fieldset>";

    // Wi-Fi
    page += "<fieldset><legend>Wi-Fi</legend>";
    appendCheckbox(page, "wifi", "Wi-Fi on", s_cfg.wifiEnabled);
    page += "<label>Network (SSID)</label><input name=ssid maxlength=32 value=\"";
    appendEscaped(page, s_cfg.wifiSsid);
    page += "\"><label>Password</label><input name=pass type=password maxlength=63 "
            "placeholder='unchanged'><small>Leave the password empty to keep the saved one."
            "</small></fieldset>";

    // Display
    page += "<fieldset><legend>Display</legend><label>Brightness</label><select name=bright>";
    for (int pct = BRIGHTNESS_PCT_MIN; pct <= BRIGHTNESS_PCT_MAX; pct += BRIGHTNESS_PCT_STEP) {
        char val[8];
        snprintf(val, sizeof val, "%d", pct);
        snprintf(buf, sizeof buf, "%d%%", pct);
        appendOption(page, val, buf, pct == s_cfg.brightness);
    }
    page += "</select><label>Screen timeout</label><select name=scr>";
    for (int i = 0; i < kCfgScreenTimeoutCount; i++) {
        char val[12];
        snprintf(val, sizeof val, "%lu", (unsigned long)kCfgScreenTimeouts[i]);
        cfgScreenTimeoutLabel(kCfgScreenTimeouts[i], buf, sizeof buf);
        appendOption(page, val, buf, kCfgScreenTimeouts[i] == s_cfg.screenOnSecs);
    }
    page += "</select></fieldset><button type=submit>Save</button></form>";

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
    page += "<p><small>Changes apply at once. The radio settings must match the mesh you "
            "want to talk to.</small></p></main></body></html>";

    sServer.sendHeader("Cache-Control", "no-store");
    sServer.send(200, "text/html", page);
}

static void sendNotice(int code, const char *text) {
    String page;
    page += FPSTR(kPageHead);
    page += "<p class='msg err'>";
    appendEscaped(page, text);
    page += "</p></main></body></html>";
    sServer.sendHeader("Cache-Control", "no-store");
    sServer.send(code, "text/html", page);
}

static void sendWaitingPage() {
    String page;
    page += FPSTR(kPageHead);
    page += "<p class=msg id=m>Waiting for approval on the device...</p><script>"
            "const n='";
    page += sPending.nonce;
    page += "',m=document.getElementById('m');"
            "function poll(){fetch('/approve?n='+n,{cache:'no-store'}).then(r=>r.text()).then(t=>{"
            "if(t=='ok')location.reload();"
            "else if(t=='wait')setTimeout(poll,1500);"
            "else{m.className='msg err';m.textContent=t=='denied'?'Denied on the device.'"
            ":'The request expired. Reload the page to ask again.';}"
            "}).catch(()=>setTimeout(poll,3000));}poll();</script></main></body></html>";
    sServer.sendHeader("Cache-Control", "no-store");
    sServer.send(200, "text/html", page);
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
    rp.tx_power = (int8_t)constrain(tx, -128L, 127L);
    if (!mcRadioValid(rp) || sf != rp.sf || cr != rp.cr || tx != rp.tx_power) {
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
    argInt("bright", bright);
    argInt("scr", scr);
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
    long pin = mcCompanionPin();
    const String &pinText = sServer.arg("pin");
    if (pin != 0 && pinText.length() && (!argInt("pin", pin) || pinText.length() != 6 || pin < 100000)) {
        sendPage("Bluetooth PIN must be six digits, not starting with 0; nothing was saved.", true);
        return;
    }

    // Apply.
    bool ok = the_mesh.setNodeName(trimmed.c_str());
    McRadioParams cur;
    the_mesh.radioParams(cur);
    if (cur.freq != rp.freq || cur.bw != rp.bw || cur.sf != rp.sf || cur.cr != rp.cr
        || cur.tx_power != rp.tx_power) {
        ok = the_mesh.setRadio(rp) && ok;
    }

    const bool gpsOn = sServer.hasArg("gps");
    if (gpsOn != the_mesh.gpsEnabled()) {
        ok = the_mesh.setGpsEnabled(gpsOn) && ok;
        if (sHooks.gpsChanged) sHooks.gpsChanged(gpsOn);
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
    if (brightPct != s_cfg.brightness || (uint32_t)scr != s_cfg.screenOnSecs) {
        s_cfg.brightness = brightPct;
        s_cfg.screenOnSecs = (uint32_t)scr;
        uiDirty = true;
        if (sHooks.displayChanged) sHooks.displayChanged();
    }

    // Wi-Fi last: in station mode, changing it may end this very connection.
    const bool wifiOn = sServer.hasArg("wifi");
    const bool ssidChanged = ssid.length() && strcmp(ssid.c_str(), s_cfg.wifiSsid) != 0;
    const bool passChanged = pass.length() > 0;
    if (wifiOn != s_cfg.wifiEnabled) {
        s_cfg.wifiEnabled = wifiOn;
        uiDirty = true;
    }
    if (uiDirty) markConfigDirty();

    sendPage(ok ? "Saved." : "Some settings could not be saved.", !ok);

    if ((ssidChanged || passChanged) && sHooks.setWifi) {
        sHooks.setWifi(ssid.length() ? ssid.c_str() : s_cfg.wifiSsid,
                       passChanged ? pass.c_str() : (ssidChanged ? "" : s_cfg.wifiPass));
    }
    if (uiDirty && sHooks.wifiEnabledChanged) sHooks.wifiEnabledChanged();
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
    WiFi.setSleep(false);

    sServer.on("/", HTTP_GET, handleRoot);
    sServer.on("/save", HTTP_POST, handleSave);
    sServer.on("/approve", HTTP_GET, handleApprove);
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
