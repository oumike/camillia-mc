// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt's core/config_store (same author, GPL-3.0).
#include "config_store.h"
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include "i18n.h"
#if HAS_SYSTEM_SETTINGS
#include "app/czero_system.h"   // the launcher's display settings
#endif

McConfig s_cfg;
bool s_firstBoot = false;
bool s_radioReady = false;
bool     s_configDirty = false;
uint32_t s_configDirtyAtMs = 0;
char s_cfgLoadReport[112] = "loadConfigFromPrefs() never ran";

static constexpr const char *kCfgBlobKey = "uicfg";
// A settings blob write is a synchronous flash operation that NVS may follow
// with a page compaction; coalescing keeps sliders smooth and cuts wear.
static constexpr uint32_t kConfigFlushDelayMs = 1500;

void markConfigDirty() {
    s_configDirty = true;
    s_configDirtyAtMs = millis();
}

size_t prefsGetBytesPrefix(Preferences &p, const char *key, void *buf, size_t maxLen) {
    const size_t stored = p.getBytesLength(key);
    if (stored <= maxLen) return p.getBytes(key, buf, maxLen);
    uint8_t *tmp = (uint8_t *)malloc(stored);
    if (!tmp) return 0;
    size_t got = p.getBytes(key, tmp, stored);
    if (got > maxLen) got = maxLen;
    memcpy(buf, tmp, got);
    free(tmp);
    return got;
}

static constexpr const char* kOrientKey = "uiOrient";

uint8_t cfgStoredOrientation() {
    const uint8_t seed = (ORIENTATION_SEED_PORTRAIT != 0) ? UI_ORIENT_PORTRAIT : UI_ORIENT_LANDSCAPE;
#if HAS_RUNTIME_ORIENTATION
    Preferences p;
    if (!p.begin(kCmcNvsNs, true)) return seed;
    const uint8_t o = p.isKey(kOrientKey) ? p.getUChar(kOrientKey, seed) : seed;
    p.end();
    return o < UI_ORIENT_COUNT ? o : seed;
#else
    return seed;
#endif
}

bool persistConfigToPrefs() {
    s_cfg.magic   = MC_CONFIG_MAGIC;
    s_cfg.version = MC_CONFIG_VERSION;
    s_cfg.size    = (uint16_t)sizeof(McConfig);
    Preferences p;
    if (!p.begin(kCmcNvsNs, false)) {
        Serial.println("[cfg] save FAILED: cannot open NVS namespace 'cmc'");
        return false;
    }
    const size_t wrote = p.putBytes(kCfgBlobKey, &s_cfg, sizeof(s_cfg));
#if HAS_RUNTIME_ORIENTATION
    p.putUChar(kOrientKey, s_cfg.uiOrientation);
#endif
    p.end();
    if (wrote != sizeof(s_cfg)) {
        Serial.printf("[cfg] save FAILED: wrote %u of %u bytes (NVS full?)\n",
                      (unsigned)wrote, (unsigned)sizeof(s_cfg));
        return false;
    }
    Serial.printf("[cfg] saved %u bytes\n", (unsigned)wrote);
    return true;
}

void flushConfigIfDirty() {
    if (!s_configDirty) return;
    s_configDirty = false;
    persistConfigToPrefs();
}

void flushPersistentState() {
    flushConfigIfDirty();
}

void serviceConfigFlush(uint32_t nowMs) {
    if (!s_configDirty) return;
    if ((uint32_t)(nowMs - s_configDirtyAtMs) < kConfigFlushDelayMs) return;
    flushConfigIfDirty();
}

void applyLoadedConfigInvariants() {
    s_cfg.uiOrientation = cfgStoredOrientation();
    s_cfg.tzDef[sizeof(s_cfg.tzDef) - 1] = '\0';
    s_cfg.ntpServer[sizeof(s_cfg.ntpServer) - 1] = '\0';
    s_cfg.wifiSsid[sizeof(s_cfg.wifiSsid) - 1] = '\0';
    s_cfg.wifiPass[sizeof(s_cfg.wifiPass) - 1] = '\0';
    // An index this build does not know reads as English rather than past the end.
    if (s_cfg.uiLanguage >= LANG_COUNT) s_cfg.uiLanguage = LANG_EN;
    i18nSetLang(s_cfg.uiLanguage);
    if (!uiThemeIdValid(s_cfg.uiTheme)) s_cfg.uiTheme = MY_UI_THEME;
    s_cfg.uiMode = (s_cfg.uiMode == UI_MODE_LIGHT) ? UI_MODE_LIGHT : UI_MODE_DARK;
    s_cfg.brightness = cfgCoerceBrightness(s_cfg.brightness);
    s_cfg.lockScreenBrightness = cfgCoerceBrightness(s_cfg.lockScreenBrightness);
    s_cfg.volumePct = cfgCoerceVolume(s_cfg.volumePct);
    s_cfg.chatStyle = cfgCoerceChatStyle(s_cfg.chatStyle);
    if (s_cfg.fontSize > FONT_SIZE_MAX) s_cfg.fontSize = MY_FONT_SIZE;
    // Anything but a known source would silently disable NTP.
    s_cfg.timeSource = cfgCoerceTimeSource(s_cfg.timeSource);
    s_cfg.clockFormat = cfgCoerceClockFormat((int)s_cfg.clockFormat);
    s_cfg.battCalTrim = cfgCoerceBattCalTrim((int)s_cfg.battCalTrim);
    s_cfg.kbBlinkChanFlashes = cfgCoerceKbFlashes((int)s_cfg.kbBlinkChanFlashes);
    s_cfg.kbBlinkDmFlashes   = cfgCoerceKbFlashes((int)s_cfg.kbBlinkDmFlashes);
    s_cfg.notifyLightTimeoutS = cfgCoerceNotifyLightTimeout((long)s_cfg.notifyLightTimeoutS);
    s_cfg.kbLightTimeoutS = cfgCoerceKbLightTimeout((long)s_cfg.kbLightTimeoutS);
    s_cfg.powerLedPct = cfgCoercePowerLedPct(s_cfg.powerLedPct);
    // 0 survives coercion on purpose: it is the "stay on the lock screen" choice.
    s_cfg.lockScreenOffSecs = cfgCoerceLockScreenOffSecs(s_cfg.lockScreenOffSecs);
#if HAS_SYSTEM_SETTINGS
    // The system's network, display, clock and battery: taken as the system has
    // them on each start, whatever was stored or imported (from camillia-mt).
    s_cfg.wifiEnabled   = true;
    s_cfg.brightness    = cfgCoerceBrightness(czeroSystemBrightnessPct());
    s_cfg.screenOnSecs  = czeroSystemScreenOffSecs();
    s_cfg.timeSource    = TIME_SOURCE_AUTO;
    s_cfg.battCalTrim   = 0;
    s_cfg.isPowerSaving = false;
#endif
}

void loadConfigFromPrefs() {
    cfgInitDefaults(s_cfg);
    Preferences prefs;
    if (!prefs.begin(kCmcNvsNs, true) || !prefs.isKey(kCfgBlobKey)) {
        s_firstBoot = true;
        snprintf(s_cfgLoadReport, sizeof(s_cfgLoadReport),
                 "no stored UI settings - first boot, defaults");
        applyLoadedConfigInvariants();
        return;
    }
    s_firstBoot = false;
    // Defaults under the stored bytes: a blob from an older version is shorter.
    McConfig stored = s_cfg;
    const size_t got = prefsGetBytesPrefix(prefs, kCfgBlobKey, &stored, sizeof(stored));
    prefs.end();
    if (got >= kMcConfigSizeV050 && stored.magic == MC_CONFIG_MAGIC
        && stored.version == MC_CONFIG_VERSION && stored.size >= got) {
        s_cfg = stored;
        snprintf(s_cfgLoadReport, sizeof(s_cfgLoadReport), "blob v%u, %u bytes",
                 (unsigned)stored.version, (unsigned)got);
    } else {
        // A layout this build does not know: defaults, rewritten on the next save.
        snprintf(s_cfgLoadReport, sizeof(s_cfgLoadReport),
                 "blob mismatch (%u bytes, v%u) - defaults",
                 (unsigned)got, (unsigned)stored.version);
    }
    applyLoadedConfigInvariants();
}
