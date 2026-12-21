// SPDX-License-Identifier: GPL-3.0-or-later
// Web config: the device's settings as a page in a browser.
// Adapted from camillia-mt's web_config (same author, GPL-3.0), cut down to
// the fields the on-device Settings screen has: node name, radio, location,
// Wi-Fi and display. The private key is never offered over the web.
//
// Runs on loopTask: webCfgLoop() is pumped from loop(), so every handler runs
// there, beside the UI and the mesh, and may call them directly.
#pragma once

#include <stddef.h>
#include <stdint.h>

// What the page changes outside McMesh and s_cfg, supplied by the UI.
struct WebCfgHooks {
    // s_cfg's display fields changed (brightness, screen timeout): apply them.
    void (*displayChanged)() = nullptr;
    // A new station network from the form; empty pass keeps the old one when
    // the SSID is unchanged.
    void (*setWifi)(const char *ssid, const char *pass) = nullptr;
    // s_cfg.wifiEnabled changed.
    void (*wifiEnabledChanged)() = nullptr;
    // McMesh's GPS switch changed: start or stop the receiver.
    void (*gpsChanged)(bool on) = nullptr;
};

void webCfgSetHooks(const WebCfgHooks &hooks);

// Screen timeout choices, shared with the Settings screen. 0 is "never".
static constexpr uint32_t kCfgScreenTimeouts[] = {0, 15, 30, 60, 120, 300, 600, 1800};
static constexpr int kCfgScreenTimeoutCount =
    (int)(sizeof(kCfgScreenTimeouts) / sizeof(kCfgScreenTimeouts[0]));
// "Never", "30 s", "5 min"; any other value as seconds.
void cfgScreenTimeoutLabel(uint32_t secs, char *out, size_t cap);

// apMode hosts the device's own network ("Camillia-XXXX", WPA2 with the PIN);
// otherwise the page is served on the station address once Wi-Fi is up.
// A new random PIN is drawn on every start.
bool webCfgStart(bool apMode);
void webCfgStop();
void webCfgLoop();
bool webCfgRunning();
bool webCfgApMode();

// The 8-digit PIN: the page's password (user "admin") and, in AP mode, the
// Wi-Fi password too.
const char *webCfgPin();
// "http://192.168.4.1", or "" while the station has no address.
void webCfgUrl(char *out, size_t cap);
// The SoftAP's SSID; "" when not in AP mode.
const char *webCfgApSsid();
