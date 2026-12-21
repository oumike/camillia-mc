// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: remembered Wi-Fi networks.
// Settings persistence lives in config_store.h.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

static void saveKnownWifiNetworks() {
    if (kKnownWifiExtraCount <= 0) return;   // nothing to remember on this board
    uint8_t buf[sizeof(WifiNetsBlobHeader) + sizeof(s_cfgKnownWifiAdded)] = {};
    int n = s_cfgKnownWifiAddedCount;
    if (n < 0) n = 0;
    if (n > kKnownWifiExtraCount) n = kKnownWifiExtraCount;

    const WifiNetsBlobHeader hdr = { kWifiNetsBlobVersion, (uint16_t)n };
    memcpy(buf, &hdr, sizeof(hdr));
    memcpy(buf + sizeof(hdr), s_cfgKnownWifiAdded, sizeof(s_cfgKnownWifiAdded));

    Preferences p;
    if (!p.begin(kCmcNvsNs, false)) {
        Serial.println("[wifi] saved-networks write FAILED: cannot open NVS");
        return;
    }
    const size_t wrote = p.putBytes(kWifiNetsBlobKey, buf, sizeof(buf));
    p.end();
    if (wrote != sizeof(buf)) {
        Serial.printf("[wifi] saved-networks write FAILED: %u of %u bytes\n",
                      (unsigned)wrote, (unsigned)sizeof(buf));
    } else {
        Serial.printf("[wifi] remembered %d network(s)\n", n);
    }
}

static void loadKnownWifiNetworks() {
    s_cfgKnownWifiAddedCount = 0;
    memset(s_cfgKnownWifiAdded, 0, sizeof(s_cfgKnownWifiAdded));
    // Boards without a remembered list stay at zero. A blob left by an older
    // build, or by a config imported from another board, is simply not read.
    if (kKnownWifiExtraCount <= 0) return;

    Preferences p;
    if (!p.begin(kCmcNvsNs, true)) return;
    if (!p.isKey(kWifiNetsBlobKey)) { p.end(); return; }

    uint8_t buf[sizeof(WifiNetsBlobHeader) + sizeof(s_cfgKnownWifiAdded)] = {};
    const size_t got = prefsGetBytesPrefix(p, kWifiNetsBlobKey, buf, sizeof(buf));
    p.end();
    if (got < sizeof(WifiNetsBlobHeader)) return;

    WifiNetsBlobHeader hdr = {};
    memcpy(&hdr, buf, sizeof(hdr));
    if (hdr.version != kWifiNetsBlobVersion) {
        Serial.printf("[wifi] saved-networks blob v%u unusable (want v%u)\n",
                      (unsigned)hdr.version, (unsigned)kWifiNetsBlobVersion);
        return;
    }

    int n = (int)hdr.count;
    if (n < 0) n = 0;
    if (n > kKnownWifiExtraCount) n = kKnownWifiExtraCount;
    // Only copy what actually arrived: a blob written by a build with a smaller
    // entry array must not be read past its end.
    const size_t avail = got - sizeof(WifiNetsBlobHeader);
    const int fits = (int)(avail / sizeof(KnownWifiEntry));
    if (n > fits) n = fits;
    memcpy(s_cfgKnownWifiAdded, buf + sizeof(hdr), (size_t)n * sizeof(KnownWifiEntry));

    // Drop anything that did not survive the round trip intact, so a corrupt
    // record cannot show up in the picker as a nameless row.
    int w = 0;
    for (int i = 0; i < n; i++) {
        s_cfgKnownWifiAdded[i].ssid[sizeof(s_cfgKnownWifiAdded[i].ssid) - 1] = '\0';
        s_cfgKnownWifiAdded[i].pass[sizeof(s_cfgKnownWifiAdded[i].pass) - 1] = '\0';
        if (!s_cfgKnownWifiAdded[i].ssid[0]) continue;
        if (w != i) s_cfgKnownWifiAdded[w] = s_cfgKnownWifiAdded[i];
        w++;
    }
    for (int i = w; i < kKnownWifiExtraCount; i++) {
        memset(&s_cfgKnownWifiAdded[i], 0, sizeof(s_cfgKnownWifiAdded[i]));
    }
    s_cfgKnownWifiAddedCount = w;
    Serial.printf("[wifi] loaded %d remembered network(s)\n", w);
}
