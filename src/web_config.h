// SPDX-License-Identifier: GPL-3.0-or-later
// Web config: the device's settings as a page in a browser.
// Adapted from camillia-mt's web_config (same author, GPL-3.0): a themed page
// with a rail -- Config (every MeshCore setting, Wi-Fi, display, theme), Live
// (radio stats and charts), Chat, Nodes (list and map) and Utilities (advert,
// discovery, reboot). The private key is never offered over the web.
//
// Runs on loopTask: webCfgLoop() is pumped from loop(), so every handler runs
// there, beside the UI and the mesh, and may call them directly.
//
// There is no password. A browser without a valid cookie triggers
// approvalRequested(); the device answers with webCfgDecide(). "Allow" lasts
// until web config stops; "Always allow" is remembered (NVS namespace cmc)
// until webCfgForgetBrowsers(). Unanswered requests are denied after 30 s.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "web_theme.h"

// What the page changes outside McMesh and s_cfg, supplied by the UI.
struct WebCfgHooks {
    // s_cfg's display fields changed (brightness, screen timeout, text size): apply them.
    void (*displayChanged)() = nullptr;
    void (*kbLightChanged)() = nullptr;
    // A new station network from the form; empty pass keeps the old one when
    // the SSID is unchanged.
    void (*setWifi)(const char *ssid, const char *pass) = nullptr;
    // s_cfg.wifiEnabled changed.
    void (*wifiEnabledChanged)() = nullptr;
    // McMesh's GPS switch changed: start or stop the receiver.
    void (*gpsChanged)(bool on) = nullptr;
    // McMesh's Global channel switch changed: show or hide its tab.
    void (*globalChanged)() = nullptr;
    // A browser at ip asks to connect: show the prompt.
    void (*approvalRequested)(const char *ip) = nullptr;
    // The request was dropped (timed out, or web config stopped): close it.
    void (*approvalEnded)() = nullptr;
    // The palette in use, for the page to wear; false before one is applied.
    bool (*themeColors)(WebThemeColors *out) = nullptr;
    // s_cfg.uiTheme / uiMode changed: apply the palette and redraw.
    void (*themeChanged)() = nullptr;
    // One of the Tools charts' sample history (WEBCFG_CHART_*), oldest first.
    // Returns how many samples were written (at most cap).
    int (*chartSnapshot)(int which, float *out, int cap) = nullptr;
    // The screen as a PNG the caller free()s, its size in *len; nullptr on
    // failure.
    uint8_t *(*screenshotPng)(size_t *len) = nullptr;
};

enum : int {
    WEBCFG_CHART_CHUTIL = 0,
    WEBCFG_CHART_AIRTX,
    WEBCFG_CHART_SNR,
    WEBCFG_CHART_RSSI,
    WEBCFG_CHART_COUNT,
};

enum WebCfgDecision : uint8_t {
    WEBCFG_PENDING = 0,
    WEBCFG_ALLOW,
    WEBCFG_ALWAYS,
    WEBCFG_DENY,
};

void webCfgSetHooks(const WebCfgHooks &hooks);

// Screen timeout choices, shared with the Settings screen. 0 is "never".
static constexpr uint32_t kCfgScreenTimeouts[] = {0, 15, 30, 60, 120, 300, 600, 1800};
static constexpr int kCfgScreenTimeoutCount =
    (int)(sizeof(kCfgScreenTimeouts) / sizeof(kCfgScreenTimeouts[0]));
// "Never", "30 s", "5 min"; any other value as seconds.
void cfgScreenTimeoutLabel(uint32_t secs, char *out, size_t cap);

// apMode hosts the device's own open network ("Camillia-XXXX"); otherwise the
// page is served on the station address once Wi-Fi is up.
bool webCfgStart(bool apMode);
void webCfgStop();
void webCfgLoop();
bool webCfgRunning();
bool webCfgApMode();

// A browser is waiting for the device's answer.
bool webCfgApprovalPending();
// Answers the waiting browser; ignored when none is waiting.
void webCfgDecide(WebCfgDecision d);
// Drops every allowed browser, remembered or not.
void webCfgForgetBrowsers();
// "http://192.168.4.1", or "" while the station has no address.
void webCfgUrl(char *out, size_t cap);
// The SoftAP's SSID; "" when not in AP mode.
const char *webCfgApSsid();
