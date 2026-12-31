// SPDX-License-Identifier: GPL-3.0-or-later
// Settings export/import text, in Camillia's "key: value" YAML style.
// Adapted from camillia-mt's config_io (same author, GPL-3.0), cut down to the
// fields Camillia for MeshCore has. Arduino-free, so the host tests drive it.
//
// The file starts with a format line and ends with an end marker; a file
// without the marker was cut short and is refused whole. Strings are written
// double-quoted with \" and \\ escapes. Unknown keys are skipped, so a newer
// file still loads the fields this build knows.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc/mc_opts.h"
#include "mc/mc_radio.h"

enum McCfgField : uint64_t {
  MC_CFG_NAME = 1u << 0,
  MC_CFG_RADIO = 1u << 1,      // all five radio fields, valid together
  MC_CFG_SHARE_LOC = 1u << 2,
  MC_CFG_GPS = 1u << 3,
  MC_CFG_WIFI_ON = 1u << 4,
  MC_CFG_WIFI_SSID = 1u << 5,
  MC_CFG_WIFI_PASS = 1u << 6,
  MC_CFG_BRIGHTNESS = 1u << 7,
  MC_CFG_SCREEN_ON = 1u << 8,
  MC_CFG_THEME = 1u << 9,
  MC_CFG_UI_MODE = 1u << 10,
  MC_CFG_CLOCK = 1u << 11,
  MC_CFG_UNITS = 1u << 12,
  MC_CFG_TZ = 1u << 13,
  MC_CFG_NTP = 1u << 14,
  MC_CFG_IDENTITY = 1u << 15,  // a 64- or 96-byte private key
  MC_CFG_BLE = 1u << 16,
  MC_CFG_BLE_PIN = 1u << 17,
  MC_CFG_USB_COMP = 1u << 18,
  MC_CFG_ALERT_SOUND = 1u << 19,
  MC_CFG_ALERT_MUTE = 1u << 20,
  MC_CFG_VOLUME = 1u << 21,
  MC_CFG_TEXT_SIZE = 1u << 22,
  MC_CFG_PAGER = 1u << 23,       // which LoRa Pager a Mesh Deck carries
  MC_CFG_PAGER_HP = 1u << 24,    // Pager 1W: full output
  MC_CFG_VIBRATION = 1u << 25,
  MC_CFG_GLOBAL = 1u << 26,      // the internet-only Global channel
  MC_CFG_CHAT_STYLE = 1u << 27,
  MC_CFG_KB_BLINK = 1u << 28,
  MC_CFG_STARTUP_SOUND = 1u << 29,
  MC_CFG_ORIENT = 1u << 30,
  MC_CFG_WIFI_AP = 1ull << 31,       // the device hosts its own network
  MC_CFG_WIFI_SAVED = 1ull << 32,    // the other remembered networks
  MC_CFG_NAV_BAR = 1ull << 33,
  MC_CFG_NAV_ALIGN = 1ull << 34,
  MC_CFG_CHAN_PANEL = 1ull << 35,
  MC_CFG_OTA_CHANNEL = 1ull << 36,
  MC_CFG_OTA_BOOT = 1ull << 37,
  MC_CFG_KB_LEVEL = 1ull << 38,
  MC_CFG_KB_TIMEOUT = 1ull << 39,
  MC_CFG_BLINK_TIMEOUT = 1ull << 40,
  MC_CFG_KB_LIGHT_ON = 1ull << 41,   // Alt+B or F7
  MC_CFG_ANTENNA = 1ull << 42,       // T-Display P4: the external antenna
  MC_CFG_QUICK = 1ull << 43,         // the Quick settings tiles
  MC_CFG_ALL = (1ull << 44) - 1,
};

// alert_sound values, matching config.h's MSG_ALERT_SOUND_* styles.
enum : uint8_t { MC_ALERT_DEFAULT = 0, MC_ALERT_CHIRPY = 1, MC_ALERT_BASS = 2 };

// Which McMeshOpts fields a file carried (McCfgSnapshot::opts_has).
enum McOptField : uint32_t {
  MC_OPT_MANUAL_ADD = 1u << 0,
  MC_OPT_AUTOADD_TYPES = 1u << 1,   // autoadd_config type bits
  MC_OPT_OVERWRITE = 1u << 2,       // autoadd_config overwrite bit
  MC_OPT_MAX_HOPS = 1u << 3,
  MC_OPT_TELEM_BASE = 1u << 4,
  MC_OPT_TELEM_LOC = 1u << 5,
  MC_OPT_TELEM_ENV = 1u << 6,
  MC_OPT_MULTI_ACKS = 1u << 7,
  MC_OPT_AIRTIME = 1u << 8,
  MC_OPT_RX_DELAY = 1u << 9,
  MC_OPT_RX_BOOST = 1u << 10,
  MC_OPT_REPEAT = 1u << 11,
  MC_OPT_PATH_HASH = 1u << 12,
  MC_OPT_SCOPE = 1u << 13,
  MC_OPT_POSITION = 1u << 14,       // manual_lat and manual_lon together; 0/0 clears it
  MC_OPT_ALL = (1u << 15) - 1,
};

static constexpr int kMcCfgMaxChannels = 40;   // MAX_GROUP_CHANNELS
static constexpr int kMcCfgMaxWifi = 5;        // CFG_SAVED_WIFI_MAX
static constexpr int kMcCfgMaxContacts = 350;  // MAX_CONTACTS
// Holds every setting, channel and contact with the longest names, all escaped.
static constexpr size_t kMcCfgTextCap = 88 * 1024;

struct McCfgChannel {
  char name[32];
  uint8_t secret[32];
  uint8_t secret_len;  // 16 or 32
};

struct McCfgWifi {
  char ssid[64];
  char pass[64];
};

struct McCfgContact {
  uint8_t pub_key[32];
  char name[32];
  uint8_t type;        // MC_ADV_*
  uint8_t flags;       // bit 0 favourite, bits 1..3 the telemetry permissions
  int32_t lat, lon;    // degrees x 1e6
  uint32_t last_advert, lastmod;
};

// About 40 KB: never on a device's stack.
struct McCfgSnapshot {
  uint64_t has;   // McCfgField bits
  char node_name[32];
  McRadioParams radio;
  bool share_loc;
  bool gps_on;
  bool wifi_on;
  char wifi_ssid[64];
  char wifi_pass[64];
  uint8_t brightness;
  uint32_t screen_on_secs;
  uint8_t ui_theme;
  uint8_t ui_mode;
  uint8_t clock_format;
  uint8_t display_units;
  char tz[48];
  char ntp[48];
  uint8_t identity[96];
  uint8_t identity_len;
  bool ble_on;
  uint32_t ble_pin;
  bool usb_companion;
  uint8_t alert_sound;   // MC_ALERT_*
  bool alert_muted;
  bool startup_sound;
  uint8_t volume_pct;    // 0..100
  uint8_t text_size;     // 0=Small, 1=Medium, 2=Large, 3=X-Large
  bool pager_1w;
  bool pager_high_power;
  bool global_on;
  bool kb_blink;
  bool kb_light_on;
  bool ext_antenna;
  uint8_t kb_level;             // keyboard light duty, 0=off
  uint16_t kb_timeout_secs;     // 0=never
  uint16_t blink_timeout_secs;  // 0=never
  uint8_t quick_tiles[5];       // quick_toggles.h ids
  uint8_t chat_style;    // config.h's CHAT_STYLE_*
  uint8_t orientation;   // config_io.h's UI_ORIENT_*
  uint8_t vibration;     // config_io.h's HAPTIC_CFG_* styles, 0=off
  bool wifi_ap;
  bool nav_bar;
  uint8_t nav_align;     // config_io.h's NAV_ALIGN_*
  bool chan_panel_locked;
  uint8_t ota_channel;   // ota_update.h's OTA_CHANNEL_*
  bool ota_boot_check;
  McCfgWifi wifi_saved[kMcCfgMaxWifi];
  int wifi_saved_count;
  McMeshOpts opts;
  uint32_t opts_has;   // McOptField bits
  // In slot order. A file from before channels were exported has none.
  McCfgChannel channels[kMcCfgMaxChannels];
  int channel_count;
  // The route to a contact is not kept: it is found again.
  McCfgContact contacts[kMcCfgMaxContacts];
  int contact_count;
};

// Copies the fields src_has names from src into dst; scope_key is left for
// the caller to derive from scope_name.
void mcOptsMerge(McMeshOpts& dst, const McMeshOpts& src, uint32_t src_has);

static constexpr const char* kMcCfgFormat = "camillia-mc 1";
static constexpr const char* kMcCfgEndMarker = "# end of Camillia settings";

// The identity is written only when withIdentity is set and s.has carries
// MC_CFG_IDENTITY. Returns the length, or 0 when it does not fit in cap.
size_t mcCfgWrite(const McCfgSnapshot& s, bool withIdentity, char* out, size_t cap);
// Fills s (zeroed first) from text. False when the text is not a complete
// Camillia for MeshCore settings file; fields that fail validation are left
// out of s.has rather than failing the whole file.
bool mcCfgParse(const char* text, size_t len, McCfgSnapshot& s);

// A private key is the 64-byte expanded Ed25519 key, optionally followed by
// the 32-byte public key (mc_datastore's identity file).
inline bool mcIdentityLenValid(size_t n) { return n == 64 || n == 96; }
// Lowercase hex; out needs 2 * len + 1 bytes. False when it does not fit.
bool mcHexEncode(const uint8_t* in, size_t len, char* out, size_t cap);
// Bytes decoded, or -1 on an odd length, a non-hex digit or overflow.
int mcHexDecode(const char* in, uint8_t* out, size_t cap);
