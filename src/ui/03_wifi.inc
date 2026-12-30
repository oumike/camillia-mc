// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: known Wi-Fi networks and the Wi-Fi station.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

static void populateKnownWifiEntries() {
    s_cfgKnownWifiCount = 0;

    // Slot 0 mirrors configured credentials from web/onboarding config.
    if (s_cfgKnownWifiCount < kKnownWifiMaxCount) {
        KnownWifiEntry &entry = s_cfgKnownWifi[s_cfgKnownWifiCount++];
        memset(&entry, 0, sizeof(entry));
        strncpy(entry.ssid, s_cfg.wifiSsid, sizeof(entry.ssid) - 1);
        strncpy(entry.pass, s_cfg.wifiPass, sizeof(entry.pass) - 1);
    }

    // Slot 1 is not a network: picking it forces the device's own SoftAP, so
    // web config stays reachable when the configured network is out of range
    // or the user simply wants to connect to the device directly.
    if (s_cfgKnownWifiCount < kKnownWifiMaxCount) {
        KnownWifiEntry &entry = s_cfgKnownWifi[s_cfgKnownWifiCount++];
        memset(&entry, 0, sizeof(entry));
        strncpy(entry.ssid, kForceApSsid, sizeof(entry.ssid) - 1);
    }

    // Add known networks created by successful scan/connect attempts.
    for (int i = 0; i < s_cfgKnownWifiAddedCount && s_cfgKnownWifiCount < kKnownWifiMaxCount; i++) {
        KnownWifiEntry &entry = s_cfgKnownWifi[s_cfgKnownWifiCount++];
        entry = s_cfgKnownWifiAdded[i];
    }

    // Keep picker selection anchored to the currently active network source.
    int selected = 0;
    if (s_wifiUsingKnownOverride && s_wifiSelectedSsid[0]) {
        for (int i = 0; i < s_cfgKnownWifiCount; i++) {
            if (strncmp(s_cfgKnownWifi[i].ssid, s_wifiSelectedSsid,
                        sizeof(s_cfgKnownWifi[i].ssid)) == 0) {
                selected = i;
                break;
            }
        }
    }
    s_cfgWifiSelection = selected;
}

static void addTempKnownWifi(const char *ssid, const char *pass) {
    if (!ssid || !ssid[0]) return;
    // No remembered list on this board (see kKnownWifiExtraCount). Returning
    // here also keeps the rolling-window eviction below from indexing [-1].
    if (kKnownWifiExtraCount <= 0) return;

    // "AP" is the picker's force-SoftAP sentinel, not a joinable network; a
    // scanned network by that name would shadow it.
    if (strncmp(ssid, kForceApSsid, sizeof(kForceApSsid)) == 0) return;

    // Configured network remains in slot 0; no need to duplicate it.
    if (strncmp(ssid, s_cfg.wifiSsid, sizeof(s_cfg.wifiSsid)) == 0) {
        return;
    }

    for (int i = 0; i < s_cfgKnownWifiAddedCount; i++) {
        if (strncmp(s_cfgKnownWifiAdded[i].ssid,
                    ssid,
                    sizeof(s_cfgKnownWifiAdded[i].ssid)) == 0) {
            strncpy(s_cfgKnownWifiAdded[i].pass,
                    pass ? pass : "",
                    sizeof(s_cfgKnownWifiAdded[i].pass) - 1);
            return;
        }
    }

    KnownWifiEntry newEntry = {};
    strncpy(newEntry.ssid, ssid, sizeof(newEntry.ssid) - 1);
    strncpy(newEntry.pass, pass ? pass : "", sizeof(newEntry.pass) - 1);

    if (s_cfgKnownWifiAddedCount < kKnownWifiExtraCount) {
        s_cfgKnownWifiAdded[s_cfgKnownWifiAddedCount++] = newEntry;
        saveKnownWifiNetworks();
        return;
    }

    // Keep a rolling window of known scanned networks.
    for (int i = 1; i < kKnownWifiExtraCount; i++) {
        s_cfgKnownWifiAdded[i - 1] = s_cfgKnownWifiAdded[i];
    }
    s_cfgKnownWifiAdded[kKnownWifiExtraCount - 1] = newEntry;
    saveKnownWifiNetworks();
}

// Drop a network from the remembered list. Used when it becomes the configured
// one: slot 0 already shows it, and a second copy in the list is both confusing
// and the thing that would re-introduce a RAM-only override if picked.
static void forgetSavedWifi(const char *ssid) {
    if (!ssid || !ssid[0]) return;
    int w = 0;
    bool removed = false;
    for (int i = 0; i < s_cfgKnownWifiAddedCount; i++) {
        if (strncmp(s_cfgKnownWifiAdded[i].ssid, ssid,
                    sizeof(s_cfgKnownWifiAdded[i].ssid)) == 0) {
            removed = true;
            continue;
        }
        if (w != i) s_cfgKnownWifiAdded[w] = s_cfgKnownWifiAdded[i];
        w++;
    }
    if (!removed) return;
    for (int i = w; i < s_cfgKnownWifiAddedCount; i++) {
        memset(&s_cfgKnownWifiAdded[i], 0, sizeof(s_cfgKnownWifiAdded[i]));
    }
    s_cfgKnownWifiAddedCount = w;
    saveKnownWifiNetworks();
}

// Switch the configured network, keeping the one it replaces in the remembered
// list. This is the whole point of the list: joining network B should not lose
// network A, so you can switch back without re-entering its password.
//
// Order matters. s_cfg is updated *first* so that addTempKnownWifi()'s "don't
// duplicate the configured network" guard compares the outgoing network against
// the *new* configured one rather than against itself, which would make it skip
// the very entry we are trying to keep.
static void wifiSetConfiguredNetwork(const char *ssid, const char *pass) {
    if (!ssid || !ssid[0]) return;

    KnownWifiEntry previous = {};
    strncpy(previous.ssid, s_cfg.wifiSsid, sizeof(previous.ssid) - 1);
    strncpy(previous.pass, s_cfg.wifiPass, sizeof(previous.pass) - 1);
    const bool sameNetwork =
        strncmp(previous.ssid, ssid, sizeof(previous.ssid)) == 0;

    utf8util::copyTruncate(s_cfg.wifiSsid, sizeof(s_cfg.wifiSsid), ssid);
    utf8util::copyTruncate(s_cfg.wifiPass, sizeof(s_cfg.wifiPass), pass ? pass : "");

    if (!sameNetwork && previous.ssid[0]) {
        addTempKnownWifi(previous.ssid, previous.pass);
    }
    // Whatever we just made configured must not also sit in the remembered list.
    forgetSavedWifi(s_cfg.wifiSsid);
}

// ── Remembered-network bridge for config export/import ───────────────────────
// Declared in config_io.h. cfgToYaml()/cfgFromYaml() live in config_io.cpp,
// which has no view of the picker's array or its NVS blob; these are the whole
// of what it needs.

int cfgSavedWifiCount() { return s_cfgKnownWifiAddedCount; }

bool cfgSavedWifiAt(int idx, char *ssidOut, size_t ssidCap, char *passOut, size_t passCap) {
    if (idx < 0 || idx >= s_cfgKnownWifiAddedCount) return false;
    if (ssidOut && ssidCap) utf8util::copyTruncate(ssidOut, ssidCap, s_cfgKnownWifiAdded[idx].ssid);
    if (passOut && passCap) utf8util::copyTruncate(passOut, passCap, s_cfgKnownWifiAdded[idx].pass);
    return true;
}

void cfgSavedWifiClear() {
    s_cfgKnownWifiAddedCount = 0;
    memset(s_cfgKnownWifiAdded, 0, sizeof(s_cfgKnownWifiAdded));
}

void cfgSavedWifiAdd(const char *ssid, const char *pass) {
    // Deliberately not addTempKnownWifi(): that one refuses anything matching
    // the configured SSID, and during an import the caller has already decided
    // which entry is the active one. Duplicates are filtered there instead.
    if (!ssid || !ssid[0]) return;
    // Also covers boards with no remembered list: a config imported from a
    // multi-network device keeps its active network and drops the rest.
    if (s_cfgKnownWifiAddedCount >= kKnownWifiExtraCount) return;
    KnownWifiEntry &e = s_cfgKnownWifiAdded[s_cfgKnownWifiAddedCount++];
    memset(&e, 0, sizeof(e));
    strncpy(e.ssid, ssid, sizeof(e.ssid) - 1);
    strncpy(e.pass, pass ? pass : "", sizeof(e.pass) - 1);
}

void cfgSavedWifiCommit() {
    saveKnownWifiNetworks();
    populateKnownWifiEntries();
}

bool cfgSavedWifiRemember(const char *ssid, const char *pass) {
    if (!ssid || !ssid[0]) return false;
    // Refuses the AP sentinel and the configured network, and persists itself.
    if (!strncmp(ssid, kForceApSsid, sizeof(kForceApSsid))) return false;
    if (!strncmp(ssid, s_cfg.wifiSsid, sizeof(s_cfg.wifiSsid))) return false;
    addTempKnownWifi(ssid, pass);
    populateKnownWifiEntries();
    return true;
}

bool cfgSavedWifiRemove(const char *ssid) {
    if (!ssid || !ssid[0]) return false;
    const int before = s_cfgKnownWifiAddedCount;
    forgetSavedWifi(ssid);   // persists when it removes something
    if (s_cfgKnownWifiAddedCount == before) return false;
    populateKnownWifiEntries();
    return true;
}

// Promote a remembered network to being the configured one. The network it
// replaces goes into the remembered list, so this is a swap rather than a
// replacement and switching back stays one click away.
bool cfgSavedWifiActivate(const char *ssid) {
    if (!ssid || !ssid[0]) return false;

    // Copy the credentials out before mutating: wifiSetConfiguredNetwork()
    // rewrites the very array we would otherwise still be pointing into.
    char pickSsid[sizeof(s_cfgKnownWifiAdded[0].ssid)] = {};
    char pickPass[sizeof(s_cfgKnownWifiAdded[0].pass)] = {};
    bool found = false;
    for (int i = 0; i < s_cfgKnownWifiAddedCount; i++) {
        if (strncmp(s_cfgKnownWifiAdded[i].ssid, ssid,
                    sizeof(s_cfgKnownWifiAdded[i].ssid)) != 0) {
            continue;
        }
        utf8util::copyTruncate(pickSsid, sizeof(pickSsid), s_cfgKnownWifiAdded[i].ssid);
        utf8util::copyTruncate(pickPass, sizeof(pickPass), s_cfgKnownWifiAdded[i].pass);
        found = true;
        break;
    }
    if (!found) return false;

    wifiSetConfiguredNetwork(pickSsid, pickPass);
    // Any picker override would keep feeding the old network to
    // wifiGetActiveCreds() and undo the switch on the next reconnect.
    s_wifiUsingKnownOverride = false;
    memset(s_wifiSelectedSsid, 0, sizeof(s_wifiSelectedSsid));
    memset(s_wifiSelectedPass, 0, sizeof(s_wifiSelectedPass));
    persistWifiForceAp();
    syncWifiCredsToPrefs();
    flushConfigIfDirty();    // not debounced: the reconnect below may cost us the session
    populateKnownWifiEntries();
    s_wifiStaKickMs = 0;     // re-associate promptly
    Serial.printf("[wifi] web config switched to \"%s\"\n", s_cfg.wifiSsid);
    return true;
}


static void wifiGetActiveCreds(const char **ssidOut, const char **passOut) {
#if HAS_SYSTEM_SETTINGS
    // The OS owns the network: whatever it is connected to is the active one,
    // and there are no credentials of our own to hand anyone.
    static char sysSsid[33];
    const String cur = WiFi.SSID();
    snprintf(sysSsid, sizeof(sysSsid), "%s", cur.length() ? cur.c_str() : "system network");
    if (ssidOut) *ssidOut = sysSsid;
    if (passOut) *passOut = "";
    return;
#endif
    const char *ssid = s_cfg.wifiSsid;
    const char *pass = s_cfg.wifiPass;
    if (s_wifiUsingKnownOverride && s_wifiSelectedSsid[0]) {
        ssid = s_wifiSelectedSsid;
        pass = s_wifiSelectedPass;
    }
    if (ssidOut) *ssidOut = ssid;
    if (passOut) *passOut = pass;
}

// True when the picker's "AP" entry is selected: the device hosts its own
// network instead of joining one.
static bool wifiForceApMode() {
    return s_wifiUsingKnownOverride
        && strncmp(s_wifiSelectedSsid, kForceApSsid, sizeof(s_wifiSelectedSsid)) == 0;
}

// ConfigStoreHooks::restoreWifiForceAp: re-selects the sentinel, so every
// wifiForceApMode() caller sees it exactly as if the user had just picked it.
static void restoreWifiForceAp() {
    s_wifiUsingKnownOverride = true;
    strncpy(s_wifiSelectedSsid, kForceApSsid, sizeof(s_wifiSelectedSsid) - 1);
    s_wifiSelectedSsid[sizeof(s_wifiSelectedSsid) - 1] = '\0';
    s_wifiSelectedPass[0] = '\0';
}

static bool wifiHasActiveCreds() {
    // Forced AP mode has no station credentials by definition. Reporting none
    // keeps every STA path — reconnect kicks, MQTT, the nodes-over-WiFi session
    // — from trying to associate with a network literally named "AP".
    if (wifiForceApMode()) return false;
    const char *ssid = nullptr;
    wifiGetActiveCreds(&ssid, nullptr);
    return ssid && ssid[0];
}

static const char *wifiActiveSsid() {
    const char *ssid = nullptr;
    wifiGetActiveCreds(&ssid, nullptr);
    return (ssid && ssid[0]) ? ssid : "";
}

static bool wifiBeginActiveKnown() {
    const char *ssid = nullptr;
    const char *pass = nullptr;
    wifiGetActiveCreds(&ssid, &pass);
    if (!ssid || !ssid[0]) return false;
    Serial.printf("[wifi] begin \"%s\", password %u chars\n", ssid, (unsigned)(pass ? strlen(pass) : 0));
    WiFi.begin(ssid, pass ? pass : "");
    return true;
}

static void syncWifiCredsToPrefs() {
    if (!s_cfg.wifiSsid[0]) return;
    // Credentials live inside the settings blob; saving them means saving it.
    markConfigDirty();
}

// The picker's "AP" choice survives reboots; other picker overrides remain
// runtime-only, since they hold credentials that already live in config.
static void persistWifiForceAp() {
    Preferences p;
    if (!p.begin(kCmcNvsNs, false)) return;
    p.putBool("wifiForceAp", wifiForceApMode());
    p.end();
}

// Keeps the station link associated whenever the WiFi master switch is on and
// credentials exist, so the device always holds an IP. Non-blocking: kicks
// WiFi.begin() at most once per interval and returns immediately.
// Reconnect backoff. A scan-and-associate attempt is among the most expensive
// things the radio does, and the old fixed 10 s retry ran forever — a device
// carried out of range of its home AP paid that every 10 s for the rest of its
// uptime. Back off to a 5 minute ceiling instead; the moment an association
// succeeds the interval resets, so coming back into range still reconnects
// within one interval rather than being permanently slow.
static constexpr uint32_t kWifiKickMinMs = 10000UL;
static constexpr uint32_t kWifiKickMaxMs = 300000UL;
static uint32_t s_wifiStaKickIntervalMs = kWifiKickMinMs;

// Remember the network we actually associated with, by making it the configured
// one. The WiFi picker's choice is a RAM-only override (see wifiGetActiveCreds),
// so without this a device that joined a network from the picker reverts to the
// old configured SSID on the next boot — "it forgot my network".
//
// Runs on a *successful* association only, which is the point: a network that
// would not connect never displaces one that did. Fires once per override,
// since promoting clears the override that triggered it.
static void wifiPromoteConnectedNetwork() {
    if (!s_wifiUsingKnownOverride || !s_wifiSelectedSsid[0]) return;
    // "AP" is the force-SoftAP sentinel, not a joinable network. It cannot reach
    // here anyway (wifiHasActiveCreds() reports none for it, so the station
    // service returns before connecting), but promoting it would write a network
    // literally named "AP" into the config.
    if (wifiForceApMode()) return;

    const bool sameAsConfigured =
        strncmp(s_wifiSelectedSsid, s_cfg.wifiSsid, sizeof(s_cfg.wifiSsid)) == 0 &&
        strncmp(s_wifiSelectedPass, s_cfg.wifiPass, sizeof(s_cfg.wifiPass)) == 0;

    if (!sameAsConfigured) {
        // Keeps the network being replaced in the remembered list, so switching
        // back to it later does not mean re-entering its password.
        wifiSetConfiguredNetwork(s_wifiSelectedSsid, s_wifiSelectedPass);
        syncWifiCredsToPrefs();
        Serial.printf("[wifi] connected to \"%s\" - saved as the configured network\n",
                      s_cfg.wifiSsid);
    }

    // Drop the override either way: it has served its purpose, and leaving it
    // set would keep the picker anchored to a runtime value that no longer
    // differs from the configured one.
    s_wifiUsingKnownOverride = false;
    memset(s_wifiSelectedSsid, 0, sizeof(s_wifiSelectedSsid));
    memset(s_wifiSelectedPass, 0, sizeof(s_wifiSelectedPass));
    // Clearing the override also drops any persisted "AP" choice, which would
    // otherwise force the SoftAP on the next boot and mask the network just
    // saved — same reasoning as the connect-dialog path.
    persistWifiForceAp();

    // Slot 0 now holds the network we are on, so rebuilding re-anchors the
    // picker selection to it.
    populateKnownWifiEntries();
    refreshCfgWifiPickerModal();   // no-op unless the picker is open
}

// Set by the low-battery load shed. A runtime hold rather than a config change:
// s_cfg.wifiEnabled is the user's setting, and clearing it would be picked up by
// the next unrelated markConfigDirty() and written to NVS — silently turning
// their Wi-Fi off for good because the battery once ran low. Cleared by a
// reboot, which is what happens after a charge.
static bool s_powerWifiHold = false;
// A Settings scan is in flight (22_settings.inc). An association attempt
// started underneath it makes the scan fail, so the station stands back.
static bool s_setWifiScanning = false;


// Logs how each association ends. A failed join otherwise leaves no trace:
// wrong password, a 5 GHz-only network and an absent AP all look the same.
static void wifiLogEvent(arduino_event_id_t event, arduino_event_info_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
        Serial.printf("[wifi] got IP %s\n", IPAddress(info.got_ip.ip_info.ip.addr).toString().c_str());
    } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        Serial.printf("[wifi] disconnected, reason %u (internal heap free %u, largest %u, dma largest %u)\n",
                      (unsigned)info.wifi_sta_disconnected.reason,
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
    }
}

#if defined(DEVICE_TDISPLAY_P4)
// ── P4 Wi-Fi start-up load ───────────────────────────────────────────────────
// On the keyboard accessory's supply, the board browned out or tripped a
// watchdog in the first seconds of loop() -- but only with Wi-Fi on and the
// AMOLED bright together; either alone booted clean every time. The first full
// screen at full brightness and a scan-and-associate are the two biggest draws
// it has, and they landed on the same moment. So nothing starts Wi-Fi until
// the screen has been up a while, and the C6 transmits at a lower ceiling,
// which trims every burst after that too.
static constexpr uint32_t kP4WifiSettleMs = 10000;
// 15 dBm against the default 19.5: a few metres of range for a smaller spike.
static constexpr wifi_power_t kP4WifiTxPower = WIFI_POWER_15dBm;
static uint32_t s_p4LoopStartMs = 0;

static bool p4WifiSettled(uint32_t now) {
    if (s_p4LoopStartMs == 0) s_p4LoopStartMs = now ? now : 1;
    return (uint32_t)(now - s_p4LoopStartMs) >= kP4WifiSettleMs;
}

// Every path that brings the station or the AP up -- web config, the reconnect
// below, the picker, the OTA retry -- ends in one of these events, so the cap
// is applied there rather than at each call site. It has to follow the start:
// the driver resets the limit when the interface comes up.
static void p4WifiCapTxPowerInit() {
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
        WiFi.setTxPower(kP4WifiTxPower);
    }, ARDUINO_EVENT_WIFI_STA_START);
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
        WiFi.setTxPower(kP4WifiTxPower);
    }, ARDUINO_EVENT_WIFI_AP_START);
}
#endif

static void serviceWifiStation(uint32_t now) {
    static bool eventsHooked = false;
    if (!eventsHooked) {
        eventsHooked = true;
        WiFi.onEvent(wifiLogEvent, ARDUINO_EVENT_WIFI_STA_GOT_IP);
        WiFi.onEvent(wifiLogEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    }
    // The low-battery shed must not see the station come back up underneath it.
    if (s_powerWifiHold) return;
#if defined(DEVICE_TDISPLAY_P4)
    if (!p4WifiSettled(now)) return;
#endif
#if HAS_SYSTEM_SETTINGS
    // The OS joins its own networks: only say that we use whichever it has.
    if (WiFi.getMode() != WIFI_STA) WiFi.mode(WIFI_STA);
    return;
#endif
    if (!s_cfg.wifiEnabled || !wifiHasActiveCreds()) return;
    if (s_setWifiScanning) return;
    if (WiFi.status() == WL_CONNECTED) {
        // Associated: next disconnection gets a prompt retry again.
        s_wifiStaKickIntervalMs = kWifiKickMinMs;
        // This is the only place that knows an association actually succeeded,
        // so it is where a picked network earns its place in the config.
        wifiPromoteConnectedNetwork();
        return;
    }
    if (s_wifiStaKickMs != 0 && (now - s_wifiStaKickMs) < s_wifiStaKickIntervalMs) return;
    s_wifiStaKickMs = now;
    if (s_wifiStaKickIntervalMs < kWifiKickMaxMs) {
        s_wifiStaKickIntervalMs *= 2;
        if (s_wifiStaKickIntervalMs > kWifiKickMaxMs) s_wifiStaKickIntervalMs = kWifiKickMaxMs;
    }

    wifi_mode_t mode = WiFi.getMode();
    if (mode == WIFI_AP)       WiFi.mode(WIFI_AP_STA);
    else if (mode == WIFI_OFF) WiFi.mode(WIFI_STA);
    Serial.printf("[wifi] joining \"%s\" (status %d, next try in %lus)\n", wifiActiveSsid(),
                  (int)WiFi.status(), (unsigned long)(s_wifiStaKickIntervalMs / 1000UL));
    wifiBeginActiveKnown();
}



// ── Keyboard light timeout ───────────────────────────────────────────────────
// True while the keyboard light has been put out for want of input
// (kbLightTimeoutS; serviceKbLightTimeout()). Every resting "lit" asks this, so
// nothing that relights the keyboard as a matter of course brings it back while
// the device is idle. The notification blink's own lit phases do not ask.
static bool s_kbLightIdleDark = false;
