// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0): the Meshtastic settings,
// YAML import/export and radio presets are gone; radio settings live in
// mc/mc_prefs and the YAML round-trip is rewired in Task 9.
#include "config_io.h"
#include "quick_toggles.h"
#include "utf8_utils.h"
#include "i18n.h"
#include "storage.h"
#include "hal/mesh_deck_pager.h"
#include <Preferences.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <SPI.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static bool sdReady = false;
// How many times the probe has failed. Used only to decide how hard to try
// next time — the backoff that decides *when* to try is sdFailStreak, further
// down. Reset by sdForceRescan().
static uint8_t sdProbeRound = 0;
// Reported by sdGetProbeStatus().
static uint32_t sdMountedHz = 0;
static bool     sdLastProbeWalkedLadder = false;

#if defined(DEVICE_TLORA_PAGER_TFT)
// SD power and detect lines on the Pager's XL9555, with the profile ladder
// from camillia-mt src/config_io.cpp. The last good profile is kept in this
// firmware's own NVS namespace.
#include <Wire.h>
namespace {
constexpr uint8_t kXl9555RegOut0 = 0x02;
constexpr uint8_t kXl9555RegOut1 = 0x03;
constexpr uint8_t kXl9555RegCfg0 = 0x06;
constexpr uint8_t kXl9555RegCfg1 = 0x07;

constexpr uint8_t kExpDrvEn    = 0;
constexpr uint8_t kExpAmpEn    = 1;
constexpr uint8_t kExpLoraEn   = 3;
constexpr uint8_t kExpGpsEn    = 4;
constexpr uint8_t kExpKbEn     = 8;
constexpr uint8_t kExpGpioEn   = 9;
constexpr uint8_t kExpSdDet    = 10;
constexpr uint8_t kExpSdPullen = 11;
constexpr uint8_t kExpSdEn     = 12;

uint8_t sPagerExpAddr = 0xFF;
// Runtime-discovered working profile for this boot.
int sPagerGoodProfile = -1;
int sPagerGoodSpeedIdx = -1;
bool sPagerPrefsLoaded = false;

static bool xl9555WriteReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

static bool xl9555ReadReg(uint8_t addr, uint8_t reg, uint8_t &val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, 1) != 1) return false;
    val = Wire.read();
    return true;
}

static void xl9555SetOutput(uint8_t pin, bool level, bool invertDirSense,
                            uint8_t &out0, uint8_t &out1,
                            uint8_t &cfg0, uint8_t &cfg1) {
    uint8_t bit = (uint8_t)(1U << (pin & 0x07));
    if (pin < 8) {
        if (invertDirSense) cfg0 |= bit;
        else                cfg0 &= (uint8_t)~bit;
        if (level) out0 |= bit;
        else       out0 &= (uint8_t)~bit;
    } else {
        if (invertDirSense) cfg1 |= bit;
        else                cfg1 &= (uint8_t)~bit;
        if (level) out1 |= bit;
        else       out1 &= (uint8_t)~bit;
    }
}

static void xl9555SetInput(uint8_t pin, bool invertDirSense,
                           uint8_t &cfg0, uint8_t &cfg1) {
    uint8_t bit = (uint8_t)(1U << (pin & 0x07));
    if (pin < 8) {
        if (invertDirSense) cfg0 &= (uint8_t)~bit;
        else                cfg0 |= bit;
    } else {
        if (invertDirSense) cfg1 &= (uint8_t)~bit;
        else                cfg1 |= bit;
    }
}

static bool pagerFindExpander() {
    if (sPagerExpAddr != 0xFF) return true;
    for (uint8_t a = 0x20; a <= 0x27; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) {
            sPagerExpAddr = a;
            return true;
        }
    }
    return false;
}

static bool pagerApplyExpanderProfile(int profile) {
    if (!pagerFindExpander()) {
        Serial.println("[sd] pager expander not found (0x20-0x27)");
        return false;
    }

    bool invertDirSense = false;
    bool sdEnHigh = true;
    enum SdPullenMode : uint8_t { PULLEN_INPUT = 0, PULLEN_LOW = 1, PULLEN_HIGH = 2 };
    SdPullenMode pullenMode = PULLEN_INPUT;

    switch (profile) {
        case 0: invertDirSense = false; sdEnHigh = true;  pullenMode = PULLEN_INPUT; break;
        case 1: invertDirSense = false; sdEnHigh = false; pullenMode = PULLEN_INPUT; break;
        case 2: invertDirSense = false; sdEnHigh = true;  pullenMode = PULLEN_LOW;   break;
        case 3: invertDirSense = true;  sdEnHigh = true;  pullenMode = PULLEN_INPUT; break;
        case 4: invertDirSense = true;  sdEnHigh = false; pullenMode = PULLEN_INPUT; break;
        default: return false;
    }

    uint8_t out0 = 0xFF, out1 = 0xFF, cfg0 = 0xFF, cfg1 = 0xFF;
    (void)xl9555ReadReg(sPagerExpAddr, kXl9555RegOut0, out0);
    (void)xl9555ReadReg(sPagerExpAddr, kXl9555RegOut1, out1);
    (void)xl9555ReadReg(sPagerExpAddr, kXl9555RegCfg0, cfg0);
    (void)xl9555ReadReg(sPagerExpAddr, kXl9555RegCfg1, cfg1);

    // SD probing must only touch SD-specific lines. Reprogramming shared rails
    // here can blank the display after radio bring-up on some pager units.
    xl9555SetOutput(kExpSdEn, sdEnHigh, invertDirSense, out0, out1, cfg0, cfg1);
    xl9555SetInput(kExpSdDet, invertDirSense, cfg0, cfg1);
    if (pullenMode == PULLEN_INPUT) {
        xl9555SetInput(kExpSdPullen, invertDirSense, cfg0, cfg1);
    } else {
        xl9555SetOutput(kExpSdPullen, pullenMode == PULLEN_HIGH, invertDirSense,
                        out0, out1, cfg0, cfg1);
    }

    bool ok = xl9555WriteReg(sPagerExpAddr, kXl9555RegOut0, out0)
           && xl9555WriteReg(sPagerExpAddr, kXl9555RegOut1, out1)
           && xl9555WriteReg(sPagerExpAddr, kXl9555RegCfg0, cfg0)
           && xl9555WriteReg(sPagerExpAddr, kXl9555RegCfg1, cfg1);
    if (!ok) {
        Serial.printf("[sd] pager expander write failed addr=0x%02X profile=%d\n",
                      sPagerExpAddr, profile);
        return false;
    }

    Serial.printf("[sd] pager expander ready addr=0x%02X profile=%d\n",
                  sPagerExpAddr, profile);
    return true;
}
} // namespace
#endif

static const int kNumRebroadModes = 5;

// Ascending, with Never last: the picker is a slider, and left-to-right has to
// mean "reminds for longer" the whole way across. Never is the far end of that
// scale, not a special case sitting before the shortest value.
//
// Order is presentation only — everything looks values up rather than indices,
// so this can be rearranged without touching what any stored setting means.
const NotifyLightTimeoutOption kNotifyLightTimeouts[] = {
    {    5, TR_NOOP("5 sec")  },
    {   30, TR_NOOP("30 sec") },
    {   60, TR_NOOP("1 min")  },
    {  300, TR_NOOP("5 min")  },
    { 1800, TR_NOOP("30 min") },
    {    0, TR_NOOP("Never")  },
};
const int kNotifyLightTimeoutCount =
    (int)(sizeof(kNotifyLightTimeouts) / sizeof(kNotifyLightTimeouts[0]));

// ── M9 keypad auto-light ───────────────────────────────────────────────
// Brightness the companion controller uses for its own keypress auto-light, not
// an on/off switch -- the host cannot light these LEDs. See KB_REG_BACKLIGHT in
// hal/hw_m9.h.
//
// Off is last rather than first, matching every other stepped list here: it is
// the answer you go to deliberately, and it is the expensive one to undo, since
// the controller keeps the auto-light disabled until the next power cycle.
const KbBacklightOption kKbBacklightLevels[] = {
    {  64, TR_NOOP("Low")    },
    { 160, TR_NOOP("Medium") },
    { 255, TR_NOOP("High")   },
    {   0, TR_NOOP("Off")    },
};
const int kKbBacklightLevelCount =
    (int)(sizeof(kKbBacklightLevels) / sizeof(kKbBacklightLevels[0]));

const char *kbBacklightLevelName(uint8_t level) {
    for (int i = 0; i < kKbBacklightLevelCount; i++) {
        if (kKbBacklightLevels[i].level == level) return kKbBacklightLevels[i].label;
    }
    // A value from a hand-edited YAML. Named for what it is rather than snapped
    // to a label it does not have -- the row should not claim "Medium" for 200.
    return TR_NOOP("Custom");
}

uint8_t cfgCoerceKbBacklightLevel(int level) {
    if (level <= 0) return 0;      // an exact 0, or nonsense, means off
    if (level > 255) return 255;
    return (uint8_t)level;         // any 1..255 is a real brightness; keep it
}

// Ascending, Off last, for the same slider reason as the lists above.
const PowerLedOption kPowerLedLevels[] = {
    {   5, TR_NOOP("5%")   },
    {  10, TR_NOOP("10%")  },
    {  25, TR_NOOP("25%")  },
    {  50, TR_NOOP("50%")  },
    { 100, TR_NOOP("100%") },
    {   0, TR_NOOP("Off")  },
};
const int kPowerLedLevelCount =
    (int)(sizeof(kPowerLedLevels) / sizeof(kPowerLedLevels[0]));




uint8_t cfgCoercePowerLedPct(int pct) {
    if (pct <= 0) return 0;
    uint8_t best = 0;
    int bestDelta = -1;
    for (int i = 0; i < kPowerLedLevelCount; i++) {
        if (kPowerLedLevels[i].pct == 0) continue;
        int delta = (int)kPowerLedLevels[i].pct - pct;
        if (delta < 0) delta = -delta;
        if (bestDelta < 0 || delta < bestDelta) {
            bestDelta = delta;
            best = kPowerLedLevels[i].pct;
        }
    }
    return best;
}

const char *notifyLightTimeoutName(uint16_t secs) {
    for (int i = 0; i < kNotifyLightTimeoutCount; i++) {
        if (kNotifyLightTimeouts[i].secs == secs) return kNotifyLightTimeouts[i].label;
    }
    return TR_NOOP("Never");   // the default, and what an unrecognised value coerces to
}

uint16_t cfgCoerceNotifyLightTimeout(long secs) {
    if (secs <= 0) return 0;   // only an exact 0 (or nonsense) means "never"
    // Nearest listed value. Never (0) is skipped by value, not by index, so the
    // table above stays free to be reordered: a stray 3 should become the
    // shortest real timeout, not switch the reminder off entirely.
    uint16_t best = 0;
    long bestDelta = -1;
    for (int i = 0; i < kNotifyLightTimeoutCount; i++) {
        if (kNotifyLightTimeouts[i].secs == 0) continue;
        long delta = (long)kNotifyLightTimeouts[i].secs - secs;
        if (delta < 0) delta = -delta;
        if (bestDelta < 0 || delta < bestDelta) {
            bestDelta = delta;
            best = kNotifyLightTimeouts[i].secs;
        }
    }
    return (bestDelta < 0) ? 0 : best;
}

// Ascending, Never last, for the same slider reason as the notification list.
const KbLightTimeoutOption kKbLightTimeouts[] = {
    {   10, TR_NOOP("10 sec") },
    {   30, TR_NOOP("30 sec") },
    {   60, TR_NOOP("1 min")  },
    {  120, TR_NOOP("2 min")  },
    {  300, TR_NOOP("5 min")  },
    {    0, TR_NOOP("Never")  },
};
const int kKbLightTimeoutCount =
    (int)(sizeof(kKbLightTimeouts) / sizeof(kKbLightTimeouts[0]));

const char *kbLightTimeoutName(uint16_t secs) {
    for (int i = 0; i < kKbLightTimeoutCount; i++) {
        if (kKbLightTimeouts[i].secs == secs) return kKbLightTimeouts[i].label;
    }
    return TR_NOOP("Never");
}

uint16_t cfgCoerceKbLightTimeout(long secs) {
    if (secs <= 0) return 0;
    uint16_t best = 0;
    long bestDelta = -1;
    for (int i = 0; i < kKbLightTimeoutCount; i++) {
        if (kKbLightTimeouts[i].secs == 0) continue;
        long delta = (long)kKbLightTimeouts[i].secs - secs;
        if (delta < 0) delta = -delta;
        if (bestDelta < 0 || delta < bestDelta) {
            bestDelta = delta;
            best = kKbLightTimeouts[i].secs;
        }
    }
    return (bestDelta < 0) ? 0 : best;
}

static const char *kThemeNames[] = {
    "CAMELLIA", "EVERGREEN", "EARTHEN", "SOLARIZED", "CRIMSON", "SCARLET_POP",
    "INK_WASH", "LAVENDAR_FIELDS", "WILD_FLOWERS", "QUIET_LUXURY", "MORNING_DEW", "WINTER_CHILL",
    "CAMELLIA_BLACK"
};
static const int kNumThemes = 13;

static const char *kThemeModeNames[] = {
    "DARK", "LIGHT"
};
static const int kNumThemeModes = 2;

static const char *kBattDisplayNames[] = {
    "PERCENT", "VOLTAGE"
};
static const int kNumBattDisplayModes = 2;

// "H24"/"H12" rather than "24H"/"12H" on purpose: the import path treats a value
// starting with a digit as the numeric form, so "24H" would parse as 24 and then
// clamp to 1 — silently selecting the format the file did not ask for.
static const char *kClockFormatNames[] = {
    "H24", "H12"
};
static const int kNumClockFormats = 2;

// ── Custom theme store ───────────────────────────────────────────────────────
// One NVS blob holding the whole slot array. Written whole on every change:
// four slots is 104 bytes, so there is nothing to gain from per-slot keys and a
// great deal to lose — the 16 KB partition some units ship with runs out of
// entries long before it runs out of bytes (see kCfgBlobKey in
// core/config_store.cpp).
static const char *kCustomThemeBlobKey = "themes";
static constexpr uint16_t kCustomThemeBlobVersion = 1;

struct CustomThemeBlobHeader {
    uint16_t version;
    uint16_t slotBytes;   // sizeof(UiCustomTheme) the writer used
    uint16_t slots;       // how many followed
    uint16_t _pad;
};

static UiCustomTheme sCustomThemes[UI_CUSTOM_THEME_SLOTS] = {};
static bool sCustomThemesLoaded = false;

static void customThemeSanitizeName(UiCustomTheme &t) {
    t.name[UI_CUSTOM_THEME_NAME_MAX - 1] = '\0';
    // The name is rendered into an HTML attribute and a JS string literal on the
    // web page, and into an LVGL label on the device. Keep it to printable
    // ASCII minus the quoting characters rather than escaping at every use.
    for (char *p = t.name; *p; p++) {
        const unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c > 0x7E || c == '"' || c == '\'' || c == '\\' || c == '<' || c == '>') {
            *p = ' ';
        }
    }
    // An all-blank name would render as a nameless card with a delete button.
    bool any = false;
    for (const char *p = t.name; *p; p++) {
        if (*p != ' ') { any = true; break; }
    }
    if (!any) strncpy(t.name, "Custom", UI_CUSTOM_THEME_NAME_MAX - 1);
}

static bool customThemeWriteBlob() {
    Preferences p;
    if (!p.begin("cmc", false)) return false;

    uint8_t buf[sizeof(CustomThemeBlobHeader)
                + (sizeof(UiCustomTheme) * UI_CUSTOM_THEME_SLOTS)];
    CustomThemeBlobHeader hdr = {kCustomThemeBlobVersion,
                                 (uint16_t)sizeof(UiCustomTheme),
                                 (uint16_t)UI_CUSTOM_THEME_SLOTS, 0};
    memcpy(buf, &hdr, sizeof(hdr));
    memcpy(buf + sizeof(hdr), sCustomThemes, sizeof(sCustomThemes));

    const size_t wrote = p.putBytes(kCustomThemeBlobKey, buf, sizeof(buf));
    p.end();
    if (wrote != sizeof(buf)) {
        Serial.printf("[theme] custom store write failed (%u of %u bytes)\n",
                      (unsigned)wrote, (unsigned)sizeof(buf));
        return false;
    }
    return true;
}

void uiCustomThemesLoad() {
    sCustomThemesLoaded = true;
    memset(sCustomThemes, 0, sizeof(sCustomThemes));

    Preferences p;
    if (!p.begin("cmc", true)) return;

    uint8_t buf[sizeof(CustomThemeBlobHeader)
                + (sizeof(UiCustomTheme) * UI_CUSTOM_THEME_SLOTS)];
    memset(buf, 0, sizeof(buf));
    // getBytes() copies nothing when the stored blob is longer than maxLen, and
    // a build with more slots writes a longer blob. Read such a blob whole and
    // keep the prefix this build understands.
    size_t got = 0;
    const size_t stored = p.getBytesLength(kCustomThemeBlobKey);
    if (stored > sizeof(buf)) {
        uint8_t *big = (uint8_t *)malloc(stored);
        if (big) {
            if (p.getBytes(kCustomThemeBlobKey, big, stored) == stored) {
                memcpy(buf, big, sizeof(buf));
                got = sizeof(buf);
            }
            free(big);
        }
    } else if (stored > 0) {
        got = p.getBytes(kCustomThemeBlobKey, buf, sizeof(buf));
    }
    p.end();
    if (got < sizeof(CustomThemeBlobHeader)) return;

    CustomThemeBlobHeader hdr = {};
    memcpy(&hdr, buf, sizeof(hdr));
    if (hdr.version != kCustomThemeBlobVersion) return;
    // A blob written by a build with a different slot size cannot be indexed
    // into safely. Slot *count* differences are fine and expected — that is the
    // whole reason this lives outside McConfig.
    if (hdr.slotBytes != sizeof(UiCustomTheme)) return;

    int slots = (int)hdr.slots;
    if (slots > UI_CUSTOM_THEME_SLOTS) slots = UI_CUSTOM_THEME_SLOTS;
    const size_t avail = (got > sizeof(hdr)) ? (got - sizeof(hdr)) : 0;
    if ((size_t)slots * sizeof(UiCustomTheme) > avail) {
        slots = (int)(avail / sizeof(UiCustomTheme));
    }
    if (slots > 0) {
        memcpy(sCustomThemes, buf + sizeof(hdr),
               (size_t)slots * sizeof(UiCustomTheme));
    }

    int live = 0;
    for (int i = 0; i < UI_CUSTOM_THEME_SLOTS; i++) {
        if (!sCustomThemes[i].used) {
            memset(&sCustomThemes[i], 0, sizeof(sCustomThemes[i]));
            continue;
        }
        sCustomThemes[i].mode =
            (sCustomThemes[i].mode == UI_MODE_LIGHT) ? UI_MODE_LIGHT : UI_MODE_DARK;
        customThemeSanitizeName(sCustomThemes[i]);
        live++;
    }
    Serial.printf("[theme] custom themes loaded: %d of %d slots\n",
                  live, UI_CUSTOM_THEME_SLOTS);
}

const UiCustomTheme *uiCustomThemeGet(int slot) {
    if (!sCustomThemesLoaded) uiCustomThemesLoad();
    if (slot < 0 || slot >= UI_CUSTOM_THEME_SLOTS) return nullptr;
    if (!sCustomThemes[slot].used) return nullptr;
    return &sCustomThemes[slot];
}

int uiCustomThemeCount() {
    if (!sCustomThemesLoaded) uiCustomThemesLoad();
    int n = 0;
    for (int i = 0; i < UI_CUSTOM_THEME_SLOTS; i++) {
        if (sCustomThemes[i].used) n++;
    }
    return n;
}

int uiCustomThemeFirstFree() {
    if (!sCustomThemesLoaded) uiCustomThemesLoad();
    for (int i = 0; i < UI_CUSTOM_THEME_SLOTS; i++) {
        if (!sCustomThemes[i].used) return i;
    }
    return -1;
}

int uiCustomThemeSave(int slot, const UiCustomTheme &theme) {
    if (!sCustomThemesLoaded) uiCustomThemesLoad();
    if (slot < 0) slot = uiCustomThemeFirstFree();
    if (slot < 0 || slot >= UI_CUSTOM_THEME_SLOTS) return -1;

    UiCustomTheme t = theme;
    t.used = 1;
    t.mode = (t.mode == UI_MODE_LIGHT) ? UI_MODE_LIGHT : UI_MODE_DARK;
    customThemeSanitizeName(t);

    sCustomThemes[slot] = t;
    if (!customThemeWriteBlob()) return -1;
    Serial.printf("[theme] saved custom slot %d \"%s\" mode=%s\n",
                  slot, t.name, (t.mode == UI_MODE_LIGHT) ? "light" : "dark");
    return slot;
}

bool uiCustomThemeDelete(int slot) {
    if (!sCustomThemesLoaded) uiCustomThemesLoad();
    if (slot < 0 || slot >= UI_CUSTOM_THEME_SLOTS) return false;
    if (!sCustomThemes[slot].used) return true;
    memset(&sCustomThemes[slot], 0, sizeof(sCustomThemes[slot]));
    Serial.printf("[theme] deleted custom slot %d\n", slot);
    return customThemeWriteBlob();
}

bool uiThemeIdValid(uint8_t theme) {
    if (theme < UI_THEME_COUNT) return true;
    const int slot = uiThemeCustomSlot(theme);
    return slot >= 0 && uiCustomThemeGet(slot) != nullptr;
}

// ── Share codes ──────────────────────────────────────────────────────────────
static inline void customThemeTo888(uint16_t c, uint8_t *out) {
    out[0] = (uint8_t)((((c >> 11) & 0x1F) * 255) / 31);
    out[1] = (uint8_t)((((c >> 5) & 0x3F) * 255) / 63);
    out[2] = (uint8_t)(((c & 0x1F) * 255) / 31);
}

static inline uint16_t customThemeFrom888(const uint8_t *in) {
    return (uint16_t)(((in[0] & 0xF8) << 8) | ((in[1] & 0xFC) << 3) | (in[2] >> 3));
}

static int customThemeHexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool uiCustomThemeEncode(const UiCustomTheme &theme, char *out, size_t outLen) {
    if (!out || outLen == 0) return false;

    uint8_t raw[17 + UI_CUSTOM_THEME_NAME_MAX];
    size_t n = 0;
    raw[n++] = 0x01;
    raw[n++] = (theme.mode == UI_MODE_LIGHT) ? 1 : 0;
    customThemeTo888(theme.bgMain,  raw + n); n += 3;
    customThemeTo888(theme.panelBg, raw + n); n += 3;
    customThemeTo888(theme.panelAlt, raw + n); n += 3;
    customThemeTo888(theme.accent,  raw + n); n += 3;

    char name[UI_CUSTOM_THEME_NAME_MAX];
    strncpy(name, theme.name, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    const size_t nameLen = strlen(name);
    raw[n++] = (uint8_t)nameLen;
    memcpy(raw + n, name, nameLen);
    n += nameLen;

    uint8_t sum = 0;
    for (size_t i = 0; i < n; i++) sum = (uint8_t)(sum ^ raw[i]);
    raw[n++] = sum;

    if (outLen < (n * 2) + 1) return false;
    static const char kHex[] = "0123456789ABCDEF";
    for (size_t i = 0; i < n; i++) {
        out[i * 2]       = kHex[(raw[i] >> 4) & 0x0F];
        out[(i * 2) + 1] = kHex[raw[i] & 0x0F];
    }
    out[n * 2] = '\0';
    return true;
}

bool uiCustomThemeDecode(const char *code, UiCustomTheme &out) {
    if (!code) return false;

    // Tolerate what a paste actually looks like: spaces, dashes, and a leading
    // '#' someone added because the fields next to it wanted one.
    uint8_t raw[17 + UI_CUSTOM_THEME_NAME_MAX];
    size_t n = 0;
    int hi = -1;
    for (const char *p = code; *p; p++) {
        if (*p == ' ' || *p == '-' || *p == ':' || *p == '#') continue;
        const int v = customThemeHexVal(*p);
        if (v < 0) return false;
        if (hi < 0) {
            hi = v;
        } else {
            if (n >= sizeof(raw)) return false;
            raw[n++] = (uint8_t)((hi << 4) | v);
            hi = -1;
        }
    }
    if (hi >= 0) return false;            // odd number of hex digits
    if (n < 16) return false;             // header + colors + namelen + checksum
    if (raw[0] != 0x01) return false;

    uint8_t sum = 0;
    for (size_t i = 0; i + 1 < n; i++) sum = (uint8_t)(sum ^ raw[i]);
    if (sum != raw[n - 1]) return false;

    const size_t nameLen = raw[14];
    if (nameLen >= UI_CUSTOM_THEME_NAME_MAX) return false;
    if (n != 15 + nameLen + 1) return false;

    memset(&out, 0, sizeof(out));
    out.mode = (raw[1] == 1) ? UI_MODE_LIGHT : UI_MODE_DARK;
    out.bgMain   = customThemeFrom888(raw + 2);
    out.panelBg  = customThemeFrom888(raw + 5);
    out.panelAlt = customThemeFrom888(raw + 8);
    out.accent   = customThemeFrom888(raw + 11);
    if (nameLen) memcpy(out.name, raw + 15, nameLen);
    out.name[nameLen] = '\0';
    out.used = 1;
    customThemeSanitizeName(out);
    return true;
}

static const char *kMsgAlertSoundNames[] = {
    "DEFAULT", "CHIRPY", "BASS", "OFF"
};
static const int kNumMsgAlertSounds = 4;

static const char *kNotifyLedColorNames[] = {
    "RED", "GREEN", "BLUE", "YELLOW", "CYAN", "MAGENTA", "WHITE", "OFF"
};
static const int kNumNotifyLedColors = 8;

static const char *kHapticStyleKeys[HAPTIC_CFG_COUNT] = {
    "off", "pulse", "gentle", "long", "heartbeat"
};

const char *hapticStyleKey(uint8_t style) {
    return kHapticStyleKeys[style < HAPTIC_CFG_COUNT ? style : HAPTIC_CFG_PULSE];
}

uint8_t hapticStyleParse(const char *v) {
    if (!v || !v[0]) return HAPTIC_CFG_PULSE;
    if (isdigit((unsigned char)v[0])) {
        const int n = atoi(v);
        return (n >= 0 && n < HAPTIC_CFG_COUNT) ? (uint8_t)n : HAPTIC_CFG_PULSE;
    }
    for (uint8_t i = 0; i < HAPTIC_CFG_COUNT; i++)
        if (!strcasecmp(v, kHapticStyleKeys[i])) return i;
    return HAPTIC_CFG_PULSE;
}

[[maybe_unused]] static void copyTrimmed(char *dst, size_t dstSize, const char *src) {
    if (!dst || dstSize == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }

    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0 && isspace((unsigned char)src[len - 1])) len--;

    size_t n = (len < (dstSize - 1)) ? len : (dstSize - 1);
    while (n > 0 && src[n] != '\0' && utf8util::isContinuationByte((uint8_t)src[n])) {
        n--;
    }
    if (n > 0) memcpy(dst, src, n);
    dst[n] = '\0';
}

void cfgInitDefaults(McConfig &cfg) {
    memset(&cfg, 0, sizeof(cfg));
    cfg.magic   = MC_CONFIG_MAGIC;
    cfg.version = MC_CONFIG_VERSION;
    strncpy(cfg.tzDef, MY_TZ_DEF, sizeof(cfg.tzDef) - 1);
    cfg.wifiEnabled        = MY_WIFI_ENABLED;
    cfg.brightness         = cfgCoerceBrightness(MY_BRIGHTNESS_PCT);
    cfg.lockScreenBrightness = cfgCoerceBrightness(MY_LOCKSCREEN_BRIGHTNESS);
    cfg.screenOnSecs       = MY_SCREEN_ON_SECS;
    // Five minutes is a glance surface that still ends well inside a battery's day.
    cfg.lockScreenEnabled  = true;
    cfg.lockScreenOffSecs  = 300;
    cfg.displayUnits       = MY_DISPLAY_UNITS;
    cfg.battDisplayMode    = MY_BATT_DISPLAY;
    cfg.clockFormat        = cfgCoerceClockFormat(MY_CLOCK_FORMAT);
    cfg.uiOrientation      = (ORIENTATION_SEED_PORTRAIT != 0) ? 1 : 0;
    cfg.splashMelodyEnabled = MY_SPLASH_MELODY_ENABLED;
    cfg.msgAlertSound      = MY_MSG_ALERT_SOUND;
    cfgSetHapticStyle(cfg, HAPTIC_CFG_PULSE);
    cfg.uiTheme            = MY_UI_THEME;
    cfg.uiMode             = MY_UI_MODE;
    cfg.chatStyle          = MY_CHAT_STYLE;
    cfg.chatNameStyle      = MY_CHAT_NAME_STYLE;
    cfg.chatColorsEnabled  = MY_CHAT_COLORS_EN;
    cfg.userMsgColor       = MY_USER_MSG_COLOR;
    strncpy(cfg.ntpServer, MY_NTP_SERVER, sizeof(cfg.ntpServer) - 1);
    cfg.kbBacklightEnabled = true;
    cfg.kbBacklightLevel   = MY_KB_BACKLIGHT_LEVEL;
    cfg.uiLanguage         = LANG_EN;
    cfg.timeSource         = TIME_SOURCE_AUTO;
    cfg.isPowerSaving      = MY_POWER_SAVING;
    cfg.navAlign           = kNavAlignUnset;   // the board's default; see cfgNavAlign()
    cfg.volumePct          = MY_VOLUME_PCT;
    cfg.fontSize           = MY_FONT_SIZE;
    cfg.battCalTrim        = 0;   // uncalibrated; the board's BATT_CAL still applies
    cfg.chatColorSalt      = 0;
    cfg.invertScroll       = MY_INVERT_SCROLL;
    cfg.navBarEnabled      = (bool)MY_NAV_BAR_ENABLED;
    cfg.onScreenButtons    = 0;   // Show
    cfg.kbBlinkEnabled     = (bool)MY_KB_BLINK_ENABLED;
    cfg.kbBlinkChanFlashes = cfgCoerceKbFlashes(MY_KB_BLINK_CHAN_FLASHES);
    cfg.kbBlinkDmFlashes   = cfgCoerceKbFlashes(MY_KB_BLINK_DM_FLASHES);
    cfg.notifyLightTimeoutS = cfgCoerceNotifyLightTimeout(MY_NOTIFY_LIGHT_TIMEOUT_S);
    cfg.kbLightTimeoutS    = cfgCoerceKbLightTimeout(MY_KB_LIGHT_TIMEOUT_S);
    cfg.powerLedPct        = cfgCoercePowerLedPct(MY_POWER_LED_PCT);
    cfg.notifyLedColorChannel = cfgCoerceNotifyLedColor(MY_NOTIFY_LED_COLOR_CHANNEL);
    cfg.notifyLedColorDm      = cfgCoerceNotifyLedColor(MY_NOTIFY_LED_COLOR_DM);
    cfgSetChannelPanelLocked(cfg, true);
    static_assert(sizeof cfg.quickToggles == qtog::kSlots, "one byte per tile");
    memcpy(cfg.quickToggles, qtog::kDefaultSlots, sizeof cfg.quickToggles);
}

// ── SD init ──────────────────────────────────────────────────
bool sdCardMounted() { return sdReady || storageMounted(); }

void sdMarkUnmounted() {
    sdReady = false;
    sdForceRescan();   // a remount now is a deliberate one; no cooldown applies
}

static bool sdBeginProbe() {
    if (storageMounted()) {
        sdReady = true;
        return true;
    }
#if (defined(HAS_SD_MMC) && HAS_SD_MMC) || (defined(HAS_SD_SOFT_SPI) && HAS_SD_SOFT_SPI) \
    || HAS_PAGER_SD
    sdReady = storageBegin();
    return sdReady;
#elif (SD_CS < 0) && defined(HAS_INTERNAL_FS)
    // No card slot: the files live in internal storage, on the CardputerZero a
    // directory on its own disk (linux/app/fs_linux.cpp), as in camillia-mt.
    sdReady = storageBegin();
    return sdReady;
#elif (SD_CS < 0)
    sdReady = false;
    Serial.println("[sd] disabled");
    return sdReady;
#else
    if (sdReady) return true;

    // Cardputer Cap shares SPI between LoRa and the SD slot, so keep both
    // chip selects deasserted before attempting to mount the card.
    SPI.begin(LORA_SPI_SCK, LORA_SPI_MISO, LORA_SPI_MOSI);
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
#if (LORA_CS >= 0)
    pinMode(LORA_CS, OUTPUT);
    digitalWrite(LORA_CS, HIGH);
#endif
#if (TFT_CS >= 0)
    pinMode(TFT_CS, OUTPUT);
    digitalWrite(TFT_CS, HIGH);
#endif
    delay(8);

#if defined(DEVICE_TLORA_PAGER_TFT)
    // Prefer profile 3 first (validated on this pager), then fall back.
    static const int kProfiles[] = { 3, 2, 0, 1, 4 };
    static const uint32_t kSpeeds[] = { 4000000UL, 1000000UL, 400000UL };
    const int kSpeedCount = (int)(sizeof(kSpeeds) / sizeof(kSpeeds[0]));

    sdReady = false;

    auto loadPagerPrefs = [&]() {
        if (sPagerPrefsLoaded) return;
        sPagerPrefsLoaded = true;
        Preferences p;
        if (!p.begin("cmc", true)) return;
        int storedProfile = (int)p.getChar("sdProfile", -1);
        int storedSpeedIdx = (int)p.getUChar("sdSpeedIdx", 0xFF);
        p.end();

        if (storedProfile >= 0 && storedProfile <= 4) sPagerGoodProfile = storedProfile;
        if (storedSpeedIdx >= 0 && storedSpeedIdx < kSpeedCount) sPagerGoodSpeedIdx = storedSpeedIdx;
    };

    auto savePagerPrefs = [&](int profile, int speedIdx) {
        Preferences p;
        if (!p.begin("cmc", false)) return;
        p.putChar("sdProfile", (int8_t)profile);
        p.putUChar("sdSpeedIdx", (uint8_t)speedIdx);
        p.end();
    };

    auto tryMountWithProfile = [&](int profile, int preferredSpeedIdx) -> bool {
        if (!pagerApplyExpanderProfile(profile)) return false;
        delay(12);

        auto trySpeedIdx = [&](int si) -> bool {
            if (si < 0 || si >= kSpeedCount) return false;
            if (SD.begin(SD_CS, SPI, kSpeeds[si])) {
                sdReady = true;
                sPagerGoodProfile = profile;
                sPagerGoodSpeedIdx = si;
                savePagerPrefs(profile, si);
                Serial.printf("[sd] mounted using profile=%d speed=%lu\n",
                              profile, (unsigned long)kSpeeds[si]);
                return true;
            }
            return false;
        };

        if (trySpeedIdx(preferredSpeedIdx)) return true;
        for (int si = 0; si < kSpeedCount; si++) {
            if (si == preferredSpeedIdx) continue;
            if (trySpeedIdx(si)) return true;
        }
        return false;
    };

    loadPagerPrefs();

    bool triedProfile[5] = {false, false, false, false, false};
    auto markTried = [&](int profile) {
        if (profile >= 0 && profile <= 4) triedProfile[profile] = true;
    };
    auto wasTried = [&](int profile) -> bool {
        return (profile >= 0 && profile <= 4) ? triedProfile[profile] : false;
    };

    // First pass: try last known-good profile/speed from NVS (or in-memory cache).
    if (sPagerGoodProfile >= 0) {
        (void)tryMountWithProfile(sPagerGoodProfile, sPagerGoodSpeedIdx);
        if (sdReady) markTried(sPagerGoodProfile);
    }

    // Fallback pass: try known profile order, skipping the already-tried one.
    for (size_t pi = 0; pi < (sizeof(kProfiles) / sizeof(kProfiles[0])) && !sdReady; pi++) {
        int profile = kProfiles[pi];
        if (wasTried(profile)) continue;
        markTried(profile);
        (void)tryMountWithProfile(profile, -1);
    }
    sdMountedHz = (sdReady && sPagerGoodSpeedIdx >= 0) ? kSpeeds[sPagerGoodSpeedIdx] : 0;
#else
    // Three rungs, ending at 400 kHz. The SD specification runs card
    // initialisation (CMD0/CMD8/ACMD41) in the 100-400 kHz identification mode
    // and only then negotiates a faster clock; the Arduino SD library uses the
    // frequency given here for that phase too. Plenty of cards tolerate being
    // initialised at 4 MHz, which is why this worked for so long -- but a card
    // that does not simply never answers, and the mount fails with FatFs
    // FR_NOT_READY, which is indistinguishable from an empty slot.
    //
    // 400 kHz is the same bottom rung the Pager ladder above already has. It
    // costs nothing when the fast attempt succeeds, because it is only reached
    // after the faster ones fail.
    static const uint32_t kSdSpeeds[] = { 4000000UL, 1000000UL, 400000UL };
    static constexpr size_t kSdSpeedCount = sizeof(kSdSpeeds) / sizeof(kSdSpeeds[0]);
    uint32_t mountedAt = 0;

    // The first probe walks every rate. Later ones try exactly one, cycling.
    //
    // A failed SD.begin() costs about a second inside f_mount, so walking all
    // three is a ~3 s stall — and this runs on the main loop, where LVGL and
    // the keyboard scan are waiting behind it. Paying that once at boot to find
    // a card that needs a slow clock is right; paying it again every time the
    // backoff fires, on a device whose slot is simply empty, is not: if all
    // three rates already failed, a fourth identical walk learns nothing.
    //
    // Cycling rather than pinning the fastest keeps the coverage. A card
    // inserted later that only works at 400 kHz is still found, just on the
    // third retry instead of the first — and by then the backoff has spread
    // those retries over a minute anyway.
    size_t firstIdx = 0, tryCount = kSdSpeedCount;
    if (sdProbeRound > 0) {
        firstIdx = (size_t)(sdProbeRound - 1) % kSdSpeedCount;
        tryCount = 1;
    }
    sdLastProbeWalkedLadder = (tryCount == kSdSpeedCount);
    for (size_t n = 0; n < tryCount; n++) {
        const size_t i = (firstIdx + n) % kSdSpeedCount;
        if (SD.begin(SD_CS, SPI, kSdSpeeds[i])) {
            sdReady = true;
            mountedAt = kSdSpeeds[i];
            break;
        }
    }
    sdMountedHz = mountedAt;   // 0 on failure, which is what the screen shows
    if (sdReady) sdProbeRound = 0;
    else if (sdProbeRound < 0xFF) sdProbeRound++;
#endif

#if defined(DEVICE_TLORA_PAGER_TFT)
    Serial.printf("[sd] %s cs=%d sck=%d miso=%d mosi=%d\n",
                  sdReady ? "mounted" : "not found",
                  SD_CS, LORA_SPI_SCK, LORA_SPI_MISO, LORA_SPI_MOSI);
#else
    // Naming the speeds matters in a bug report: "not found" after three rungs
    // down to 400 kHz says the card never answered at any clock, which points at
    // an empty slot or a dead card rather than at a timing problem still worth
    // chasing.
    if (sdReady) {
        Serial.printf("[sd] mounted at %lu Hz cs=%d sck=%d miso=%d mosi=%d\n",
                      (unsigned long)mountedAt,
                      SD_CS, LORA_SPI_SCK, LORA_SPI_MISO, LORA_SPI_MOSI);
    } else {
        char triedBuf[24];
        if (tryCount == kSdSpeedCount) {
            snprintf(triedBuf, sizeof(triedBuf), "4M/1M/400k");
        } else {
            const uint32_t hz = kSdSpeeds[firstIdx];
            if (hz >= 1000000UL) snprintf(triedBuf, sizeof(triedBuf), "%luM only",
                                          (unsigned long)(hz / 1000000UL));
            else                 snprintf(triedBuf, sizeof(triedBuf), "%luk only",
                                          (unsigned long)(hz / 1000UL));
        }
        Serial.printf("[sd] not found (tried %s) cs=%d sck=%d miso=%d mosi=%d\n",
                      triedBuf,
                      SD_CS, LORA_SPI_SCK, LORA_SPI_MISO, LORA_SPI_MOSI);
    }
#endif
    return sdReady;
#endif
}

// ── SD probe damping ──────────────────────────────────────────
// sdBeginProbe() re-runs the whole mount sequence every time it is called and
// caches only success, so on a board with no card each call is two ~1 s f_mount
// attempts that block whatever is calling it. Several independent subsystems
// call sdBegin() -- the node archive, DM history, the map FS driver (an LVGL
// callback), config export/import, the web server -- so an absent card cost
// that repeatedly, and in one field report it stalled the main loop for ~2 s
// out of every 10 for the entire uptime.
//
// Consecutive failures now back off 2s, 5s, 15s, 30s, 60s (capped). A call
// inside the current window returns the cached failure without touching the
// bus. The early windows stay short on purpose: a card that needs a moment to
// settle after boot is still found, it is only the endless hammering that is
// damped.
//
// Success clears the backoff, and so does sdForceRescan() -- which is what a
// user-initiated action calls, because "I just inserted a card" is exactly the
// case a cooldown must not swallow.
static uint8_t  sdFailStreak  = 0;
static uint32_t sdFailUntilMs = 0;
static bool     sdFailArmed   = false;

void sdForceRescan() {
    // A full walk again: "I just inserted a card" is exactly when the cheap
    // single-rate retry is the wrong thing to do.
    sdProbeRound  = 0;
    sdFailStreak  = 0;
    sdFailUntilMs = 0;
    sdFailArmed   = false;
}

bool sdBegin(bool force) {
    if (force) sdForceRescan();

    // Already mounted is always cheap and always right.
    if (storageMounted()) {
        sdFailArmed = false;
        return sdBeginProbe();
    }

    if (sdFailArmed && (int32_t)(millis() - sdFailUntilMs) < 0) {
        return false;
    }

    if (sdBeginProbe()) {
        sdForceRescan();
        return true;
    }

    static const uint32_t kBackoffMs[] = { 2000, 5000, 15000, 30000, 60000 };
    static constexpr uint8_t kBackoffCount =
        (uint8_t)(sizeof(kBackoffMs) / sizeof(kBackoffMs[0]));
    const uint8_t idx = (sdFailStreak < kBackoffCount) ? sdFailStreak
                                                       : (uint8_t)(kBackoffCount - 1);
    sdFailUntilMs = millis() + kBackoffMs[idx];
    sdFailArmed = true;
    if (sdFailStreak < 0xFF) sdFailStreak++;
    return false;
}

void sdGetProbeStatus(SdProbeStatus &out) {
    out = SdProbeStatus{};
#if (defined(HAS_SD_MMC) && HAS_SD_MMC) || (defined(HAS_SD_SOFT_SPI) && HAS_SD_SOFT_SPI)
    out.hasSlot = true;
#elif HAS_PAGER_SD
    out.hasSlot = meshDeckPagerPresent();
#elif HAS_SD_CARD && (SD_CS >= 0)
    out.hasSlot = true;
#else
    // Either no slot at all, or one the board does not wire to this driver —
    // both mean the same thing to a screen: do not offer a card diagnosis.
    out.hasSlot = false;
#endif
#if defined(HAS_SD_SOFT_SPI) && HAS_SD_SOFT_SPI
    out.mounted        = sdSoftMounted();
#else
    out.mounted        = sdCardMounted();
#endif
    out.mountedHz      = sdMountedHz;
    out.failStreak     = sdFailStreak;
    out.triedAllSpeeds = sdLastProbeWalkedLadder;
    // Only meaningful while a cooldown is actually armed, and clamped at zero:
    // an elapsed deadline reads as "any call now will probe", not as a huge
    // number from the unsigned subtraction.
    if (!out.mounted && sdFailArmed) {
        const int32_t leftMs = (int32_t)(sdFailUntilMs - millis());
        out.retryInMs = (leftMs > 0) ? (uint32_t)leftMs : 0;
    }
}

// ── YAML serialise (Meshtastic CLI-compatible format) ─────────

// Every NVS namespace Camillia for MeshCore writes. A factory reset under
// Launcher clears these and nothing else, so a new namespace must be added here.
static const char *const kCmcNvsNamespaces[] = {
    "cmc",
    "cmc_id",   // the node identity's NVS copy (mc_datastore)
};

void cfgFactoryEraseNvs() {
    for (const char *ns : kCmcNvsNamespaces) {
        nvs_handle_t h;
        // Opening read-write would create a namespace that was never there.
        if (nvs_open(ns, NVS_READONLY, &h) != ESP_OK) continue;
        nvs_close(h);
        if (nvs_open(ns, NVS_READWRITE, &h) != ESP_OK) continue;
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
}
