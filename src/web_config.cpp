// SPDX-License-Identifier: GPL-3.0-or-later
// Web config for Camillia for MeshCore. Adapted from camillia-mt's web_config
// (same author, GPL-3.0): the same idea -- a password-protected settings page
// served by the device, on its station address or its own SoftAP -- reduced
// to the fields the Settings screen has. See web_config.h.
#include "web_config.h"

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>

#include "config_io.h"
#include "config_store.h"
#include "mc/mc_mesh.h"
#include "mc/mc_radio.h"

static WebServer sServer(80);
static WebCfgHooks sHooks;
static bool sRunning = false;
static bool sApMode = false;
static char sPin[9] = "";
static char sApSsid[20] = "";
// Sent with the form and checked on save, so another site cannot post to the
// page with the browser's cached password.
static char sFormToken[17] = "";

void cfgScreenTimeoutLabel(uint32_t secs, char *out, size_t cap) {
    if (!out || !cap) return;
    if (secs == 0)               snprintf(out, cap, "Never");
    else if (secs % 60 == 0)     snprintf(out, cap, "%lu min", (unsigned long)(secs / 60));
    else                         snprintf(out, cap, "%lu s", (unsigned long)secs);
}

void webCfgSetHooks(const WebCfgHooks &hooks) { sHooks = hooks; }
bool webCfgRunning() { return sRunning; }
bool webCfgApMode() { return sRunning && sApMode; }
const char *webCfgPin() { return sPin; }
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
    page.reserve(9000);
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
    page += "</fieldset>";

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

static bool authorised() {
    if (sServer.authenticate("admin", sPin)) return true;
    sServer.requestAuthentication(BASIC_AUTH, "Camillia");
    return false;
}

static void handleRoot() {
    if (!authorised()) return;
    sendPage(nullptr, false);
}

static bool argInt(const char *name, long &out) {
    if (!sServer.hasArg(name)) return false;
    const String &v = sServer.arg(name);
    char *end = nullptr;
    out = strtol(v.c_str(), &end, 10);
    return end && end != v.c_str() && *end == '\0';
}

static void handleSave() {
    if (!authorised()) return;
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

    snprintf(sPin, sizeof sPin, "%08lu", (unsigned long)(esp_random() % 100000000UL));
    snprintf(sFormToken, sizeof sFormToken, "%08lx%08lx", (unsigned long)esp_random(),
             (unsigned long)esp_random());

    sApMode = apMode;
    if (apMode) {
        uint8_t mac[6] = {};
        WiFi.macAddress(mac);
        snprintf(sApSsid, sizeof sApSsid, "Camillia-%02X%02X", mac[4], mac[5]);
        const wifi_mode_t mode = WiFi.getMode();
        WiFi.mode((mode == WIFI_STA || mode == WIFI_AP_STA) ? WIFI_AP_STA : WIFI_AP);
        if (!WiFi.softAP(sApSsid, sPin)) {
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
    sServer.onNotFound(handleNotFound);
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
    sPin[0] = '\0';
    Serial.println("[webcfg] stopped");
}

void webCfgLoop() {
    if (sRunning) sServer.handleClient();
}
