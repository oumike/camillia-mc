// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
#pragma once
// Persistent UI configuration model and SD storage helpers. Radio settings
// are not here: mc/mc_prefs owns them.
#include <Arduino.h>
#include "config.h"

enum UiThemeFamily : uint8_t {
    UI_THEME_CAMELLIA = 0,
    UI_THEME_EVERGREEN = 1,
    UI_THEME_EARTHEN = 2,
    UI_THEME_SOLARIZED = 3,
    UI_THEME_CRIMSON = 4,
    UI_THEME_SCARLET_POP = 5,
    UI_THEME_INK_WASH = 6,
    UI_THEME_LAVENDAR_FIELDS = 7,
    UI_THEME_WILD_FLOWERS = 8,
    UI_THEME_QUIET_LUXURY = 9,
    UI_THEME_MORNING_DEW = 10,
    UI_THEME_WINTER_CHILL = 11,
    UI_THEME_CAMELLIA_BLACK = 12,
    UI_THEME_COUNT = 13
};

enum UiThemeMode : uint8_t {
    UI_MODE_DARK = 0,
    UI_MODE_LIGHT = 1
};

static inline bool uiThemeForcesDark(uint8_t theme) {
    return theme == UI_THEME_CAMELLIA_BLACK;
}

static inline bool cfgChatStyleAllowed(int style) {
    if (style < CHAT_STYLE_CLASSIC || style > CHAT_STYLE_MAX) return false;
#if !HAS_CHAT_BUBBLE_STYLE_OPTION
    if (style == CHAT_STYLE_BUBBLES) return false;
#endif
#if !HAS_CHAT_IRC_STYLE_OPTION
    if (style == CHAT_STYLE_IRC) return false;
#endif
    return true;
}

static inline uint8_t cfgCoerceChatStyle(int style) {
    return cfgChatStyleAllowed(style) ? (uint8_t)style : (uint8_t)MY_CHAT_STYLE;
}

// ── User-built themes ────────────────────────────────────────────────────────
// A theme is four authored colors plus a light/dark mode; everything else in
// the running palette is derived from them (see applyUiThemePalette). That is
// what makes a builder practical at all: the user picks four, the firmware
// computes the other thirty-one.
//
// Mode is not cosmetic here. It selects the text, dim-text and on-accent
// constants — the caret, body copy and label colors — so the same four colors
// read completely differently under it. It is the one field a user must get
// right for their theme to be legible.
#define UI_CUSTOM_THEME_SLOTS    4
#define UI_CUSTOM_THEME_NAME_MAX 16   // 15 chars + NUL

// Custom themes live in their own id range rather than extending
// UiThemeFamily, so built-ins can still be added up to 31 without renumbering
// what users have already saved. cfg.uiTheme holds one of these directly.
#define UI_THEME_CUSTOM_BASE     32

struct UiCustomTheme {
    char     name[UI_CUSTOM_THEME_NAME_MAX];
    uint16_t bgMain;     // rgb565, same four the presets carry
    uint16_t panelBg;
    uint16_t panelAlt;
    uint16_t accent;
    uint8_t  mode;       // UI_MODE_DARK / UI_MODE_LIGHT
    uint8_t  used;       // 0 = empty slot
};

static inline bool uiThemeIsCustom(uint8_t theme) {
    return theme >= UI_THEME_CUSTOM_BASE
        && theme < (UI_THEME_CUSTOM_BASE + UI_CUSTOM_THEME_SLOTS);
}

static inline int uiThemeCustomSlot(uint8_t theme) {
    return uiThemeIsCustom(theme) ? (int)(theme - UI_THEME_CUSTOM_BASE) : -1;
}

static inline uint8_t uiThemeFromCustomSlot(int slot) {
    return (uint8_t)(UI_THEME_CUSTOM_BASE + slot);
}

// True for any theme id this build can actually resolve to a palette — a
// built-in, or a custom slot that currently holds a theme. Everything that
// used to clamp uiTheme into 0..UI_THEME_COUNT-1 asks this instead, because
// that clamp silently rewrites a custom selection to Camillia Dark.
bool uiThemeIdValid(uint8_t theme);

// ── Custom theme store ───────────────────────────────────────────────────────
// Kept in its own NVS blob rather than in McConfig, so the slot count is just
// a constant and a stored blob shorter than the current array leaves the extra
// slots empty.
void uiCustomThemesLoad();

// nullptr when the slot is out of range or empty.
const UiCustomTheme *uiCustomThemeGet(int slot);

// Number of slots currently holding a theme (not an index bound — slots can be
// freed out of order, so iterate all UI_CUSTOM_THEME_SLOTS and test each).
int uiCustomThemeCount();

// -1 when every slot is taken.
int uiCustomThemeFirstFree();

// slot < 0 stores into the first free slot. Returns the slot written, or -1 if
// there was no room. Persists immediately: a theme the user just named is not
// something to lose to a battery pull.
int uiCustomThemeSave(int slot, const UiCustomTheme &theme);

// Clearing the slot a theme is *selected* from is the caller's problem to
// notice — uiThemeIdValid() goes false for it, and the palette falls back.
bool uiCustomThemeDelete(int slot);

// ── Share codes ──────────────────────────────────────────────────────────────
// A theme as one hex string, for pasting between devices. Layout, all bytes
// hex-encoded uppercase with no separators:
//
//   0      version (0x01)
//   1      mode
//   2..13  bgMain, panelBg, panelAlt, accent as RGB888 triples
//   14     name length (0..15)
//   15..   name, ASCII
//   last   XOR of every preceding byte
//
// RGB888 rather than the stored RGB565 so a code round-trips through a browser
// color picker without drifting; the low bits are dropped on the way into the
// slot either way.
#define UI_CUSTOM_THEME_CODE_MAX 80   // 2 * (17 + 15) + NUL, rounded up

bool uiCustomThemeEncode(const UiCustomTheme &theme, char *out, size_t outLen);
bool uiCustomThemeDecode(const char *code, UiCustomTheme &out);

#define MC_CONFIG_MAGIC   0x434D4355u   // "CMCU"
#define MC_CONFIG_VERSION 1

// The UI, display, keyboard, Wi-Fi and power settings. Stored as one blob in
// NVS namespace "cmc" (see config_store.h); magic, version and size guard the
// load, and anything that does not match is replaced by defaults.
struct McConfig {
    uint32_t magic;
    uint16_t version;
    uint16_t size;               // sizeof(McConfig) when written

    // Time
    char     tzDef[48];
    char     ntpServer[48];
    uint8_t  timeSource;         // TIME_SOURCE_AUTO / TIME_SOURCE_MANUAL
    uint8_t  clockFormat;        // ClockFormat

    // Wi-Fi
    bool     wifiEnabled;
    char     wifiSsid[64];
    char     wifiPass[64];

    // Display
    uint8_t  brightness;         // backlight percent, 10..100 in 10% steps
    uint8_t  lockScreenBrightness;
    uint32_t screenOnSecs;
    uint32_t lockScreenOffSecs;
    bool     lockScreenEnabled;
    uint8_t  uiOrientation;
    uint8_t  displayUnits;       // 0=METRIC, 1=IMPERIAL
    uint8_t  battDisplayMode;    // BattDisplayMode
    int16_t  battCalTrim;        // parts per thousand, see cfgBattCalScale()
    uint8_t  uiTheme;            // UiThemeFamily or a custom slot id
    uint8_t  uiMode;             // UiThemeMode
    uint8_t  uiLanguage;
    uint8_t  fontSize;           // 0=Small, 1=Medium, 2=Large, 3=Extra Large
    uint8_t  chatStyle;          // 0=CLASSIC, 1=BUBBLES, 2=OUTLINE, 3=IRC
    uint8_t  chatNameStyle;
    bool     chatColorsEnabled;
    uint8_t  userMsgColor;       // 0..15 palette index, 0xFE=custom, 0xFF=adaptive
    uint32_t userMsgCustomRgb;
    uint32_t chatColorSalt;
    bool     navBarEnabled;
    uint8_t  navAlign;
    uint8_t  onScreenButtons;
    uint8_t  channelPanelLock;

    // Sound and notification lights
    bool     splashMelodyEnabled;
    uint8_t  msgAlertSound;      // 0=DEFAULT, 1=CHIRPY, 2=BASS, 3=OFF
    uint8_t  volumePct;
    uint8_t  hapticStyle;
    uint8_t  notifyLedColorChannel;
    uint8_t  notifyLedColorDm;
    uint8_t  powerLedPct;
    uint16_t notifyLightTimeoutS;

    // Keyboard
    bool     kbBacklightEnabled;
    uint8_t  kbBacklightLevel;
    uint16_t kbLightTimeoutS;
    bool     kbBlinkEnabled;
    uint8_t  kbBlinkChanFlashes;
    uint8_t  kbBlinkDmFlashes;
    bool     invertScroll;

    // Power
    bool     isPowerSaving;

    // Added after v0.5.0. A blob saved before then ends where this starts, and
    // loads with the defaults for what follows (loadConfigFromPrefs()), so new
    // fields must not sit in what was padding: see kMcConfigSizeV050.
    // Quick settings' tiles, one qtog::Id each; read through qtog::sanitizeSlots().
    alignas(4) uint8_t quickToggles[5];
};
static constexpr size_t kMcConfigSizeV050 = 296;
static_assert(offsetof(McConfig, quickToggles) == kMcConfigSizeV050, "older settings must still load");

static constexpr uint8_t kChannelPanelUnlocked = 0xA5;
inline bool cfgChannelPanelLocked(const McConfig &c) {
    return c.channelPanelLock != kChannelPanelUnlocked;
}
inline void cfgSetChannelPanelLocked(McConfig &c, bool locked) {
    c.channelPanelLock = locked ? 0 : kChannelPanelUnlocked;
}

inline bool cfgKeyboardOnlyButtons(const McConfig &c) {
    return c.onScreenButtons == 1;
}
inline void cfgSetKeyboardOnlyButtons(McConfig &c, bool on) {
    c.onScreenButtons = on ? 1 : 0;
}

// Vibration style codes, as cfgHapticStyle() returns them. Same values as
// HapticStyle in src/hal/tdisplay_p4_haptic.h, which only the P4 compiles.
static constexpr uint8_t HAPTIC_CFG_MAGIC   = 0xB0;
static constexpr uint8_t HAPTIC_CFG_OFF     = 0;
static constexpr uint8_t HAPTIC_CFG_PULSE   = 1;
static constexpr uint8_t HAPTIC_CFG_COUNT   = 5;   // Off, Pulse, Gentle, Long, Heartbeat
inline uint8_t cfgHapticStyle(const McConfig &c) {
    if ((c.hapticStyle & 0xF0) != HAPTIC_CFG_MAGIC) return HAPTIC_CFG_PULSE;
    const uint8_t s = c.hapticStyle & 0x0F;
    return s < HAPTIC_CFG_COUNT ? s : HAPTIC_CFG_PULSE;
}
inline void cfgSetHapticStyle(McConfig &c, uint8_t style) {
    c.hapticStyle = (uint8_t)(HAPTIC_CFG_MAGIC |
                              (style < HAPTIC_CFG_COUNT ? style : HAPTIC_CFG_PULSE));
}
// YAML and the web form: "off", "pulse", "gentle", "long", "heartbeat".
const char *hapticStyleKey(uint8_t style);
// Any case; anything unrecognised is Pulse.
uint8_t hapticStyleParse(const char *v);

// McConfig::uiOrientation and the "uiOrient" key; see s_uiOrient in
// src/ui/04_power_header.inc.
enum : uint8_t {
    UI_ORIENT_LANDSCAPE    = 0,
    UI_ORIENT_PORTRAIT     = 1,
    UI_ORIENT_PORTRAIT_180 = 2,
    UI_ORIENT_LANDSCAPE_180 = 3,
    UI_ORIENT_COUNT        = 4,
};
inline bool uiOrientIsPortrait(uint8_t o) {
    return o == UI_ORIENT_PORTRAIT || o == UI_ORIENT_PORTRAIT_180;
}

// Letters rather than 0..2: an old pad byte must read as unset, not as a choice.
static constexpr uint8_t kNavAlignUnset  = 0;
static constexpr uint8_t kNavAlignLeft   = 0x4C;   // 'L'
static constexpr uint8_t kNavAlignCenter = 0x43;   // 'C'
static constexpr uint8_t kNavAlignRight  = 0x52;   // 'R', navSide's old "right"

enum NavAlign : uint8_t { NAV_ALIGN_LEFT, NAV_ALIGN_CENTER, NAV_ALIGN_RIGHT };

// The alignment in force. Unset is Center everywhere but the pixel-doubled P4
// held landscape, which drew the left column before this was a setting
// (NAV_ALIGN_DEFAULT_SIDE_IN_LANDSCAPE). uiOrientation is the mirror of the
// boot orientation, so the web config resolves it the same way the screen does.
inline NavAlign cfgNavAlign(const McConfig &c) {
    if (c.navAlign == kNavAlignLeft)   return NAV_ALIGN_LEFT;
    if (c.navAlign == kNavAlignCenter) return NAV_ALIGN_CENTER;
    if (c.navAlign == kNavAlignRight)  return NAV_ALIGN_RIGHT;
#if NAV_ALIGN_DEFAULT_SIDE_IN_LANDSCAPE
    if (!uiOrientIsPortrait(c.uiOrientation)) return NAV_ALIGN_LEFT;
#endif
    return NAV_ALIGN_CENTER;
}

inline uint8_t navAlignCode(NavAlign a) {
    return a == NAV_ALIGN_LEFT ? kNavAlignLeft
         : a == NAV_ALIGN_RIGHT ? kNavAlignRight : kNavAlignCenter;
}

inline const char *navAlignKey(NavAlign a) {   // YAML and the web form
    return a == NAV_ALIGN_LEFT ? "left" : a == NAV_ALIGN_RIGHT ? "right" : "center";
}

// "left" / "center" / "right", any case; anything else is unset.
inline uint8_t navAlignParse(const char *v) {
    if (!v) return kNavAlignUnset;
    if (!strcasecmp(v, "left"))   return kNavAlignLeft;
    if (!strcasecmp(v, "center") || !strcasecmp(v, "centre")) return kNavAlignCenter;
    if (!strcasecmp(v, "right"))  return kNavAlignRight;
    return kNavAlignUnset;
}

// ── Keypad auto-light levels ──────────────────────────────────────────
// Four stops rather than a free 0..255: the value sets the brightness of a light
// that comes on by itself for a few seconds, and nobody needs to tell those
// apart at single-step resolution.
struct KbBacklightOption {
    uint8_t     level;
    const char *label;
};
extern const KbBacklightOption kKbBacklightLevels[];
extern const int kKbBacklightLevelCount;

// Label for a stored value, listed or not, so a hand-edited YAML renders.
const char *kbBacklightLevelName(uint8_t level);
// Nearest listed stop, for anything arriving from outside.
uint8_t cfgCoerceKbBacklightLevel(int level);

// Keyboard-blink flash counts. Three is the practical ceiling: at 60 ms lit and
// 90 ms dark a fourth flash runs the pattern past 500 ms, and the whole cycle
// repeats every second.
#define KB_FLASHES_MIN 1
#define KB_FLASHES_MAX 3

static inline uint8_t cfgCoerceKbFlashes(int n) {
    if (n < KB_FLASHES_MIN) return KB_FLASHES_MIN;
    if (n > KB_FLASHES_MAX) return KB_FLASHES_MAX;
    return (uint8_t)n;
}

// ── Light-notification timeout ───────────────────────────────────────────────
// How long the notification LED or keyboard backlight keeps reminding after a
// message lands. Never (0) is the default and is what the firmware has always
// done: repeat until the message is read.
//
// The clock restarts on every arrival, so a busy channel keeps the light going
// and silence lets it lapse.
struct NotifyLightTimeoutOption {
    uint16_t    secs;
    const char *label;
};
extern const NotifyLightTimeoutOption kNotifyLightTimeouts[];
extern const int kNotifyLightTimeoutCount;

// Label for a stored value; falls back to the Never label so an unrecognised
// value never renders blank.
const char *notifyLightTimeoutName(uint16_t secs);

// Snaps to the nearest listed value. A hand-edited YAML saying 120 comes back
// as 60, which is the price of a row that can always reproduce what it shows:
// an arbitrary value would display as something the user could not cycle back
// to. Never (0) is only chosen by an exact 0, so no small number rounds a
// timeout away into "never stop".
uint16_t cfgCoerceNotifyLightTimeout(long secs);

// ── Keyboard light timeout (issue #104) ──────────────────────────────────────
// How long the keyboard light stays lit with no input. Never (0) is the default:
// the light follows the screen and its own controls, as it always has.
struct KbLightTimeoutOption {
    uint16_t    secs;
    const char *label;
};
extern const KbLightTimeoutOption kKbLightTimeouts[];
extern const int kKbLightTimeoutCount;

// Label for a stored value; Never for anything unrecognised.
const char *kbLightTimeoutName(uint16_t secs);

// Snaps to the nearest listed value, the same way cfgCoerceNotifyLightTimeout()
// does and for the same reasons: only an exact 0 means never.
uint16_t cfgCoerceKbLightTimeout(long secs);

// ── Power LED brightness ─────────────────────────────────────────────────────
// Stepped percent levels for the power and Wi-Fi LEDs, Off last like the other
// stepped lists. Values, not indices, are stored.
struct PowerLedOption {
    uint8_t     pct;
    const char *label;
};
extern const PowerLedOption kPowerLedLevels[];
extern const int kPowerLedLevelCount;

// Label for a stored value; Custom for anything off the list.
const char *powerLedLevelName(uint8_t pct);

// Snaps to the nearest listed level. Only an exact 0 (or nonsense) means off,
// so no small value rounds the light away.
uint8_t cfgCoercePowerLedPct(int pct);

// How the local battery reads where it is shown as a single number: the chat
// header indicator and the web status chip. Percentage comes off a Li-ion SOC
// curve, and on the flat part of that curve a tenth of a volt swings it by tens
// of points — voltage mode shows the number the curve was derived from instead.
//
// An enum rather than a bool so a later "percent + voltage" mode does not need
// a second field. Does not affect transmitted telemetry, the Device Info panel
// or the calibration modal, all of which show both numbers by design.
enum BattDisplayMode : uint8_t {
    BATT_DISPLAY_PERCENT = 0,
    BATT_DISPLAY_VOLTAGE = 1,
};
#define BATT_DISPLAY_MAX 1

// How a wall-clock time is written where a person reads it. 24-hour is 0 so an
// upgraded device, which reads zero out of the old blob's trailing padding for
// clockFormat, keeps the format every earlier build used.
//
// An enum rather than a bool for the same reason BattDisplayMode is one: a later
// "24-hour with seconds" would otherwise need a second field.
enum ClockFormat : uint8_t {
    CLOCK_FORMAT_24H = 0,
    CLOCK_FORMAT_12H = 1,
};
#define CLOCK_FORMAT_MAX 1

static inline uint8_t cfgCoerceClockFormat(int v) {
    return (v == CLOCK_FORMAT_12H) ? CLOCK_FORMAT_12H : CLOCK_FORMAT_24H;
}

// Where the wall clock comes from. AUTO is NTP when there's a network path and
// GPS otherwise; MANUAL means the user set it and nothing may overwrite it.
enum : uint8_t {
    TIME_SOURCE_AUTO   = 0,
    TIME_SOURCE_MANUAL = 1,
};

static inline uint8_t cfgCoerceTimeSource(int v) {
    return (v == TIME_SOURCE_MANUAL) ? TIME_SOURCE_MANUAL : TIME_SOURCE_AUTO;
}

// How long web config may sit idle before it shuts itself down, in seconds.
// 0 means never, which the server already understands (gIdleTimeoutMs is
// documented "0 = never expire" and the expiry check is gated on it).
//
// Anything else is clamped into a sane band rather than taken at face value:
// this arrives from an HTTP form and from YAML import, and a one-second timeout
// would close the page faster than it could be read — a setting that can be
// used to make the UI unusable should not be settable to that by a typo.
static inline uint32_t cfgCoerceWebCfgIdle(long secs) {
    if (secs <= 0) return 0;                 // never
    if (secs < 60) return 60;                // a minute is the shortest useful
    if (secs > 86400UL) return 86400UL;      // a day; past this it IS "never"
    return (uint32_t)secs;
}

// Exhaustive states for a binary three-channel RGB indicator: seven non-empty
// R/G/B combinations plus Off. Mesh Deck drives these channels as GPIO, not
// constant-current outputs, so brightness controls or additional hues such as
// orange would promise hardware states this path cannot produce.
enum : uint8_t {
    NOTIFY_LED_COLOR_RED = 0,
    NOTIFY_LED_COLOR_GREEN = 1,
    NOTIFY_LED_COLOR_BLUE = 2,
    NOTIFY_LED_COLOR_YELLOW = 3,
    NOTIFY_LED_COLOR_CYAN = 4,
    NOTIFY_LED_COLOR_MAGENTA = 5,
    NOTIFY_LED_COLOR_WHITE = 6,
    NOTIFY_LED_COLOR_OFF = 7,
};

static inline uint8_t cfgCoerceNotifyLedColor(int v) {
    if (v < NOTIFY_LED_COLOR_RED) return NOTIFY_LED_COLOR_BLUE;
    if (v > NOTIFY_LED_COLOR_OFF) return NOTIFY_LED_COLOR_BLUE;
    return (uint8_t)v;
}

// Clamps a notification volume to range and snaps it to the nearest 10% step,
// mirroring cfgCoerceBrightness. Shared by the on-device slider, the web form
// and YAML import so an out-of-range value from any source lands somewhere sane.
static inline uint8_t cfgCoerceVolume(int pct) {
    if (pct < VOLUME_PCT_MIN) return VOLUME_PCT_MIN;
    if (pct > VOLUME_PCT_MAX) return VOLUME_PCT_MAX;
    return (uint8_t)(((pct + VOLUME_PCT_STEP / 2) / VOLUME_PCT_STEP) * VOLUME_PCT_STEP);
}

// McConfig::msgAlertSound holds the alert style in its low bits and the mute
// switch in the top bit, so muting keeps the style and the stored blob keeps
// its layout. The old "Off" style still reads as muted.
#define MSG_ALERT_MUTED_BIT 0x80
static inline uint8_t cfgAlertStyle(uint8_t v) {
    const uint8_t s = (uint8_t)(v & ~MSG_ALERT_MUTED_BIT);
    return s < MSG_ALERT_SOUND_OFF ? s : MSG_ALERT_SOUND_DEFAULT;
}
static inline bool cfgAlertMuted(uint8_t v) {
    return (v & MSG_ALERT_MUTED_BIT) || (uint8_t)(v & ~MSG_ALERT_MUTED_BIT) == MSG_ALERT_SOUND_OFF;
}
static inline uint8_t cfgAlertSoundPack(uint8_t style, bool muted) {
    return (uint8_t)(cfgAlertStyle(style) | (muted ? MSG_ALERT_MUTED_BIT : 0));
}

// Clamps a backlight percentage to the supported range and snaps it to the
// nearest 10% step. Shared by the on-device slider, the web form and YAML
// import so an out-of-range value from any source lands somewhere sane.
static inline uint8_t cfgCoerceBrightness(int pct) {
    if (pct < BRIGHTNESS_PCT_MIN) return BRIGHTNESS_PCT_MIN;
    if (pct > BRIGHTNESS_PCT_MAX) return BRIGHTNESS_PCT_MAX;
    return (uint8_t)(((pct + BRIGHTNESS_PCT_STEP / 2) / BRIGHTNESS_PCT_STEP)
                     * BRIGHTNESS_PCT_STEP);
}

// ── Lock screen dwell ────────────────────────────────────────────────────────
// How long the lock screen may stay lit, in seconds. Zero is a value, not an
// out-of-range input: it means "never put the panel out", and has to survive
// every path that touches this field. Everything else is clamped to 5..60
// minutes and snapped to a five-minute step, so the on-device slider, the web
// form and a hand-edited YAML file cannot disagree about what is storable.
#define LOCK_SCREEN_OFF_SECS_MIN  30U      // 30 sec
#define LOCK_SCREEN_OFF_SECS_MAX  3600U    // 60 min
#define LOCK_SCREEN_OFF_NEVER     0U

static inline uint32_t cfgCoerceLockScreenOffSecs(uint32_t secs) {
    if (secs == LOCK_SCREEN_OFF_NEVER) return LOCK_SCREEN_OFF_NEVER;
    if (secs < LOCK_SCREEN_OFF_SECS_MIN) return LOCK_SCREEN_OFF_SECS_MIN;
    if (secs > LOCK_SCREEN_OFF_SECS_MAX) return LOCK_SCREEN_OFF_SECS_MAX;
    // Below five minutes the ladder is three hand-picked steps rather than a
    // regular interval, so snapping has to choose the nearest of them. Rounding
    // to the five-minute grid the way the rest of the range does would push
    // every one of them straight back up to 5 min, which is the setting they
    // exist to get away from.
    if (secs < 300U) {
        if (secs <= 45U)  return 30U;
        if (secs <= 90U)  return 60U;
        if (secs <= 210U) return 120U;
        return 300U;
    }
    return ((secs + 150U) / 300U) * 300U;
}

// Next value for McConfig::chatColorSalt. The increment is the golden-ratio
// constant: odd, so repeated presses walk 2^32 distinct salts rather than
// cycling back, and large enough that consecutive salts scatter node ids
// differently instead of shifting them by one palette slot.
static inline uint32_t cfgNextChatColorSalt(uint32_t current) {
    return current + 0x9E3779B9u;
}

// Battery-voltage trim, in parts per thousand. The range is wide enough for a
// bad divider (a 1% resistor pair plus ADC offset lands within a few percent;
// 20% covers a wrong-value resistor) and narrow enough that a fat-fingered
// setting cannot turn a 3.7 V cell into a plausible-looking 2 V one.
#define BATT_CAL_TRIM_MIN   (-200)
#define BATT_CAL_TRIM_MAX   (200)
#define BATT_CAL_TRIM_STEP  (5)     // 0.5% per key press

static inline int16_t cfgCoerceBattCalTrim(int permille) {
    if (permille < BATT_CAL_TRIM_MIN) return BATT_CAL_TRIM_MIN;
    if (permille > BATT_CAL_TRIM_MAX) return BATT_CAL_TRIM_MAX;
    return (int16_t)permille;
}

// Trim -> the multiplier applied to a measured battery voltage.
static inline float cfgBattCalScale(int16_t trim) {
    return 1.0f + (float)cfgCoerceBattCalTrim(trim) / 1000.0f;
}

// Backlight percent -> LGFX setBrightness() duty (0-255).
static inline uint8_t cfgBrightnessDuty(uint8_t pct) {
    return (uint8_t)((cfgCoerceBrightness(pct) * 255 + 50) / 100);
}

// Initialise from compile-time defaults. Call once before sdBegin().
void cfgInitDefaults(McConfig &cfg);

// ── Remembered WiFi networks (export/import bridge) ──────────────────────────
// How many networks are remembered *besides* the configured one. Shared so the
// picker's array and the YAML importer's scratch agree on the ceiling.
#define CFG_SAVED_WIFI_MAX 5

// The list of networks besides the configured one lives with the WiFi picker in
// the UI layer, which owns its NVS blob. These let the YAML round-trip reach it
// without config_io needing to know how it is stored. Defined in main_lvgl.cpp.
//
// The *active* network is not in this list — it is cfg.wifiSsid/wifiPass, and
// the export marks it so on the way out.
int  cfgSavedWifiCount();
bool cfgSavedWifiAt(int idx, char *ssidOut, size_t ssidCap, char *passOut, size_t passCap);
void cfgSavedWifiClear();
void cfgSavedWifiAdd(const char *ssid, const char *pass);
void cfgSavedWifiCommit();   // persist after a batch of Clear/Add

// Management, for the web config's saved-networks list. Each persists on its
// own and returns true only when something actually changed, so a handler can
// tell the user whether the click did anything.
bool cfgSavedWifiRemember(const char *ssid, const char *pass);  // add or update
bool cfgSavedWifiRemove(const char *ssid);                      // forget one
bool cfgSavedWifiActivate(const char *ssid);                    // make it configured

// Mount the configured storage backend. SPI-SD boards initialize their bus in
// this path; SD_MMC, software-SPI and internal-flash boards use storageBegin().
// force=true skips the failed-probe cooldown below and resets it, for actions
// the user just triggered ("I inserted a card, now export"). Everything else
// should leave it false so an absent card is not re-probed on every call.
bool sdBegin(bool force = false);

// Clears the failed-probe cooldown so the next sdBegin() really touches the bus.
void sdForceRescan();

// Cached file-storage mount state, including internal-flash fallback. Unlike sdBegin()
// this never probes the bus, so UI/web paths can ask cheaply and repeatedly.
bool sdCardMounted();

// Forgets that the card is mounted, so the next sdBegin() does the real thing
// rather than returning early on sdReady. This module owns that flag and the
// board-specific mount behind it; storageUnmount() owns the other half. Only
// the SD format calls this, after rewriting the filesystem out from under both.
void sdMarkUnmounted();

// What the last mount attempt found, for the Device Info screen. Everything
// here is state the probe already keeps; reading it touches neither the bus nor
// the cooldown, so a screen can ask whenever it repaints.
//
// The useful distinction it draws is between "no card in the slot" and "a card
// that will not answer": a failure after the whole speed ladder has been walked
// says the slot is empty or the card is dead, while one at a single rate is the
// damped retry and says nothing yet.
struct SdProbeStatus {
    bool     hasSlot;         // this board has a card slot at all
    bool     mounted;        // card mounted; excludes flash fallback on boards with a slot
    uint32_t mountedHz;       // SPI clock the card answered at; 0 if not applicable
    uint8_t  failStreak;      // consecutive failed probes, 0 once one succeeds
    uint32_t retryInMs;       // until the cooldown lets another probe run; 0 if none
    bool     triedAllSpeeds;  // last probe walked the full ladder rather than one rung
};
void sdGetProbeStatus(SdProbeStatus &out);

// Clears the settings a factory reset removes from NVS; the caller reboots.
// Only Camillia for MeshCore's own namespaces are cleared.
void cfgFactoryEraseNvs();
