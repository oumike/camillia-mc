// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt's config_io (same author, GPL-3.0).
#include "mc/mc_cfg_text.h"

#include "quick_toggles.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

struct Out {
  char* buf;
  size_t cap;
  size_t pos;
  bool ok;
};

void put(Out& o, const char* fmt, ...) {
  if (!o.ok) return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(o.buf + o.pos, o.cap - o.pos, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n >= o.cap - o.pos) {
    o.ok = false;
    return;
  }
  o.pos += (size_t)n;
}

void putStr(Out& o, const char* key, const char* val) {
  put(o, "%s: \"", key);
  for (const char* p = val; *p && o.ok; p++) {
    if (*p == '"' || *p == '\\') put(o, "\\%c", *p);
    else if (*p == '\n') put(o, "\\n");
    else put(o, "%c", *p);
  }
  put(o, "\"\n");
}

const char* const kNavAlignNames[] = {"left", "center", "right"};
const char* const kOtaChannelNames[] = {"auto", "stable", "alpha"};

const char* boolStr(bool b) { return b ? "true" : "false"; }

bool parseBool(const char* v, bool& out) {
  if (!strcmp(v, "true") || !strcmp(v, "yes") || !strcmp(v, "on") || !strcmp(v, "1")) {
    out = true;
    return true;
  }
  if (!strcmp(v, "false") || !strcmp(v, "no") || !strcmp(v, "off") || !strcmp(v, "0")) {
    out = false;
    return true;
  }
  return false;
}

bool parseLong(const char* v, long lo, long hi, long& out) {
  if (!*v) return false;
  char* end = nullptr;
  long n = strtol(v, &end, 10);
  if (!end || *end || n < lo || n > hi) return false;
  out = n;
  return true;
}

// strtoull, as a long is 32 bits on the devices.
bool parseU32(const char* v, uint32_t& out) {
  if (*v < '0' || *v > '9') return false;
  char* end = nullptr;
  unsigned long long n = strtoull(v, &end, 10);
  if (*end || n > UINT32_MAX) return false;
  out = (uint32_t)n;
  return true;
}

bool parseFloat(const char* v, float& out) {
  if (!*v) return false;
  char* end = nullptr;
  float f = strtof(v, &end);
  if (!end || *end) return false;
  out = f;
  return true;
}

bool copyStr(char* dst, size_t cap, const char* v) {
  size_t n = strlen(v);
  if (n >= cap) return false;
  memcpy(dst, v, n + 1);
  return true;
}

// One "key: value" line into key and val. Quoted values are unescaped;
// bare ones are trimmed and lose a trailing " # comment". False for a blank
// line, a comment, or a line too long for the buffers.
bool splitLine(const char* line, size_t len, char* key, size_t kcap, char* val, size_t vcap) {
  while (len && (*line == ' ' || *line == '\t')) {
    line++;
    len--;
  }
  while (len && (line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t')) len--;
  if (!len || *line == '#') return false;
  const char* colon = (const char*)memchr(line, ':', len);
  if (!colon) return false;
  size_t klen = (size_t)(colon - line);
  while (klen && line[klen - 1] == ' ') klen--;
  if (!klen || klen >= kcap) return false;
  memcpy(key, line, klen);
  key[klen] = '\0';

  const char* v = colon + 1;
  const char* end = line + len;
  while (v < end && (*v == ' ' || *v == '\t')) v++;
  size_t n = 0;
  if (v < end && *v == '"') {
    v++;
    bool closed = false;
    while (v < end) {
      char c = *v++;
      if (c == '"') {
        closed = true;
        break;
      }
      if (c == '\\' && v < end) {
        c = *v++;
        if (c == 'n') c = '\n';
      }
      if (n + 1 >= vcap) return false;
      val[n++] = c;
    }
    if (!closed) return false;
  } else {
    const char* stop = end;
    for (const char* p = v; p + 1 < end; p++) {
      if ((*p == ' ' || *p == '\t') && p[1] == '#') {
        stop = p;
        break;
      }
    }
    while (stop > v && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;
    n = (size_t)(stop - v);
    if (n >= vcap) return false;
    memcpy(val, v, n);
  }
  val[n] = '\0';
  return true;
}

const char* const kTelemNames[] = {"deny", "permission", "everyone"};

bool parseTelem(const char* v, uint8_t& out) {
  for (uint8_t i = 0; i < 3; i++) {
    if (!strcmp(v, kTelemNames[i])) {
      out = i;
      return true;
    }
  }
  return false;
}

struct TypeName {
  const char* name;
  uint8_t bit;
};
const TypeName kAutoAddTypes[] = {
    {"chat", MC_AUTOADD_CHAT},
    {"repeater", MC_AUTOADD_REPEATER},
    {"room", MC_AUTOADD_ROOM},
    {"sensor", MC_AUTOADD_SENSOR},
};

// Indexed by MC_ALERT_*.
const char* const kAlertSoundNames[] = {"default", "chirpy", "bass"};
// In HAPTIC_CFG_* order.
// In UI_ORIENT_* order.
static const char* const kOrientNames[] = {"landscape", "portrait", "portrait_180", "landscape_180"};
static const char* const kChatStyleNames[] = {"classic", "bubbles", "outline", "irc"};
static const char* const kVibrationNames[] = {"off", "pulse", "gentle", "long", "heartbeat"};

// "chat, room" into type bits; false on an unknown name.
bool parseTypes(const char* v, uint8_t& out) {
  out = 0;
  while (*v) {
    while (*v == ' ' || *v == ',') v++;
    if (!*v) break;
    const char* e = v;
    while (*e && *e != ',' && *e != ' ') e++;
    bool known = false;
    for (const TypeName& t : kAutoAddTypes) {
      if (strlen(t.name) == (size_t)(e - v) && !memcmp(t.name, v, (size_t)(e - v))) {
        out |= t.bit;
        known = true;
      }
    }
    if (!known) return false;
    v = e;
  }
  return true;
}

bool parseDeg(const char* v, double lim, int32_t& out) {
  if (!*v) return false;
  char* end = nullptr;
  double d = strtod(v, &end);
  if (!end || *end || !(d >= -lim && d <= lim)) return false;
  out = (int32_t)(d * 1e6 + (d < 0 ? -0.5 : 0.5));
  return true;
}

// "<key in hex> <type> <flags> <lat> <lon> <last advert> <last change> <name>".
// Splits v in place. The name is the rest of the line, spaces included.
bool parseContact(char* v, McCfgContact& c) {
  char* f[7];
  for (char*& field : f) {
    field = v;
    v = strchr(v, ' ');
    if (!v) return false;
    *v++ = '\0';
  }
  memset(&c, 0, sizeof c);
  long type, flags;
  if (mcHexDecode(f[0], c.pub_key, sizeof c.pub_key) != (int)sizeof c.pub_key) return false;
  bool any = false;
  for (uint8_t b : c.pub_key) any = any || b;
  if (!any || !parseLong(f[1], 1, 15, type) || !parseLong(f[2], 0, 255, flags)) return false;
  if (!parseDeg(f[3], 90.0, c.lat) || !parseDeg(f[4], 180.0, c.lon)) return false;
  if (!parseU32(f[5], c.last_advert) || !parseU32(f[6], c.lastmod)) return false;
  c.type = (uint8_t)type;
  c.flags = (uint8_t)flags;
  return copyStr(c.name, sizeof c.name, v);
}

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

bool mcHexEncode(const uint8_t* in, size_t len, char* out, size_t cap) {
  static const char kDigits[] = "0123456789abcdef";
  if (cap < 2 * len + 1) return false;
  for (size_t i = 0; i < len; i++) {
    out[2 * i] = kDigits[in[i] >> 4];
    out[2 * i + 1] = kDigits[in[i] & 0x0F];
  }
  out[2 * len] = '\0';
  return true;
}

int mcHexDecode(const char* in, uint8_t* out, size_t cap) {
  size_t n = strlen(in);
  if (n % 2 || n / 2 > cap) return -1;
  for (size_t i = 0; i < n / 2; i++) {
    int hi = hexVal(in[2 * i]);
    int lo = hexVal(in[2 * i + 1]);
    if (hi < 0 || lo < 0) return -1;
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return (int)(n / 2);
}

size_t mcCfgWrite(const McCfgSnapshot& s, bool withIdentity, char* out, size_t cap) {
  if (!out || !cap) return 0;
  Out o{out, cap, 0, true};
  put(o, "# Camillia for MeshCore settings\n");
  put(o, "format: \"%s\"\n", kMcCfgFormat);
  if (s.has & MC_CFG_NAME) putStr(o, "node_name", s.node_name);
  if (s.has & MC_CFG_RADIO) {
    put(o, "radio_freq: %.3f\n", (double)s.radio.freq);
    put(o, "radio_bw: %.2f\n", (double)s.radio.bw);
    put(o, "radio_sf: %u\n", (unsigned)s.radio.sf);
    put(o, "radio_cr: %u\n", (unsigned)s.radio.cr);
    put(o, "radio_tx_power: %d\n", (int)s.radio.tx_power);
  }
  if (s.has & MC_CFG_PAGER) put(o, "pager_module: %s\n", s.pager_1w ? "pager1w" : "pager");
  if (s.has & MC_CFG_PAGER_HP) put(o, "pager_high_power: %s\n", boolStr(s.pager_high_power));
  if (s.has & MC_CFG_SHARE_LOC) put(o, "share_location: %s\n", boolStr(s.share_loc));
  if (s.has & MC_CFG_GPS) put(o, "gps_enabled: %s\n", boolStr(s.gps_on));
  if (s.has & MC_CFG_WIFI_ON) put(o, "wifi_enabled: %s\n", boolStr(s.wifi_on));
  if (s.has & MC_CFG_WIFI_SSID) putStr(o, "wifi_ssid", s.wifi_ssid);
  if (s.has & MC_CFG_WIFI_PASS) putStr(o, "wifi_pass", s.wifi_pass);
  if (s.has & MC_CFG_WIFI_AP) put(o, "wifi_ap_mode: %s\n", boolStr(s.wifi_ap));
  if (s.has & MC_CFG_WIFI_SAVED) {
    for (int i = 0; i < s.wifi_saved_count && i < kMcCfgMaxWifi; i++) {
      putStr(o, "saved_wifi_ssid", s.wifi_saved[i].ssid);
      putStr(o, "saved_wifi_pass", s.wifi_saved[i].pass);   // of the name above it
    }
  }
  if (s.has & MC_CFG_NAV_BAR) put(o, "nav_bar: %s\n", boolStr(s.nav_bar));
  if ((s.has & MC_CFG_NAV_ALIGN) && s.nav_align < 3) put(o, "nav_align: %s\n", kNavAlignNames[s.nav_align]);
  if (s.has & MC_CFG_CHAN_PANEL) put(o, "channel_panel_locked: %s\n", boolStr(s.chan_panel_locked));
  if ((s.has & MC_CFG_OTA_CHANNEL) && s.ota_channel < 3)
    put(o, "update_channel: %s\n", kOtaChannelNames[s.ota_channel]);
  if (s.has & MC_CFG_OTA_BOOT) put(o, "update_check_on_boot: %s\n", boolStr(s.ota_boot_check));
  if (s.has & MC_CFG_GLOBAL) put(o, "global_enabled: %s\n", boolStr(s.global_on));
  if (s.has & MC_CFG_BRIGHTNESS) put(o, "brightness: %u\n", (unsigned)s.brightness);
  if (s.has & MC_CFG_SCREEN_ON) put(o, "screen_on_secs: %lu\n", (unsigned long)s.screen_on_secs);
  if (s.has & MC_CFG_THEME) put(o, "ui_theme: %u\n", (unsigned)s.ui_theme);
  if (s.has & MC_CFG_UI_MODE) put(o, "ui_mode: %u\n", (unsigned)s.ui_mode);
  if (s.has & MC_CFG_CLOCK) put(o, "clock_format: %u\n", (unsigned)s.clock_format);
  if (s.has & MC_CFG_UNITS) put(o, "display_units: %u\n", (unsigned)s.display_units);
  if (s.has & MC_CFG_TEXT_SIZE) put(o, "text_size: %u\n", (unsigned)s.text_size);
  if (s.has & MC_CFG_TZ) putStr(o, "timezone", s.tz);
  if (s.has & MC_CFG_NTP) putStr(o, "ntp_server", s.ntp);
  if (s.has & MC_CFG_BLE) put(o, "bluetooth: %s\n", boolStr(s.ble_on));
  if (s.has & MC_CFG_BLE_PIN) put(o, "bluetooth_pin: %lu\n", (unsigned long)s.ble_pin);
  if (s.has & MC_CFG_USB_COMP) put(o, "usb_companion: %s\n", boolStr(s.usb_companion));
  if ((s.has & MC_CFG_ALERT_SOUND) && s.alert_sound < sizeof kAlertSoundNames / sizeof *kAlertSoundNames)
    put(o, "alert_sound: %s\n", kAlertSoundNames[s.alert_sound]);
  if (s.has & MC_CFG_ALERT_MUTE) put(o, "alerts_muted: %s\n", boolStr(s.alert_muted));
  if (s.has & MC_CFG_STARTUP_SOUND) put(o, "startup_sound: %s\n", boolStr(s.startup_sound));
  if (s.has & MC_CFG_KB_BLINK) put(o, "keyboard_blink: %s\n", boolStr(s.kb_blink));
  if (s.has & MC_CFG_BLINK_TIMEOUT) put(o, "keyboard_blink_timeout_secs: %u\n", (unsigned)s.blink_timeout_secs);
  if (s.has & MC_CFG_QUICK) {
    char tiles[128];
    qtog::formatSlots(s.quick_tiles, tiles, sizeof tiles);
    put(o, "quick_settings: %s\n", tiles);
  }
  if (s.has & MC_CFG_KB_LIGHT_ON) put(o, "keyboard_light_on: %s\n", boolStr(s.kb_light_on));
  if (s.has & MC_CFG_ANTENNA) put(o, "external_antenna: %s\n", boolStr(s.ext_antenna));
  if (s.has & MC_CFG_KB_LEVEL) put(o, "keyboard_light: %u\n", (unsigned)s.kb_level);
  if (s.has & MC_CFG_KB_TIMEOUT) put(o, "keyboard_light_timeout_secs: %u\n", (unsigned)s.kb_timeout_secs);
  if (s.has & MC_CFG_VOLUME) put(o, "volume: %u\n", (unsigned)s.volume_pct);
  if ((s.has & MC_CFG_VIBRATION) && s.vibration < sizeof kVibrationNames / sizeof *kVibrationNames)
    put(o, "vibration: %s\n", kVibrationNames[s.vibration]);
  if ((s.has & MC_CFG_CHAT_STYLE) && s.chat_style < sizeof kChatStyleNames / sizeof *kChatStyleNames)
    put(o, "chat_style: %s\n", kChatStyleNames[s.chat_style]);
  if ((s.has & MC_CFG_ORIENT) && s.orientation < sizeof kOrientNames / sizeof *kOrientNames)
    put(o, "orientation: %s\n", kOrientNames[s.orientation]);
  const McMeshOpts& m = s.opts;
  const uint32_t oh = s.opts_has;
  if (oh & MC_OPT_MANUAL_ADD) put(o, "contacts_auto_add: %s\n", (m.manual_add & 1) ? "selected" : "all");
  if (oh & MC_OPT_AUTOADD_TYPES) {
    put(o, "contacts_auto_add_types: \"");
    bool first = true;
    for (const TypeName& t : kAutoAddTypes) {
      if (!(m.autoadd_config & t.bit)) continue;
      put(o, "%s%s", first ? "" : ",", t.name);
      first = false;
    }
    put(o, "\"\n");
  }
  if (oh & MC_OPT_OVERWRITE)
    put(o, "contacts_overwrite_oldest: %s\n", boolStr(m.autoadd_config & MC_AUTOADD_OVERWRITE));
  if (oh & MC_OPT_MAX_HOPS) put(o, "contacts_max_hops: %u\n", (unsigned)m.autoadd_max_hops);
  if ((oh & MC_OPT_TELEM_BASE) && m.telem_base <= MC_TELEM_ALL)
    put(o, "telemetry_base: %s\n", kTelemNames[m.telem_base]);
  if ((oh & MC_OPT_TELEM_LOC) && m.telem_loc <= MC_TELEM_ALL)
    put(o, "telemetry_location: %s\n", kTelemNames[m.telem_loc]);
  if ((oh & MC_OPT_TELEM_ENV) && m.telem_env <= MC_TELEM_ALL)
    put(o, "telemetry_environment: %s\n", kTelemNames[m.telem_env]);
  if (oh & MC_OPT_MULTI_ACKS) put(o, "extra_acks: %u\n", (unsigned)m.multi_acks);
  if (oh & MC_OPT_AIRTIME) put(o, "airtime_factor: %.3f\n", (double)m.airtime_factor);
  if (oh & MC_OPT_RX_DELAY) put(o, "rx_delay_base: %.3f\n", (double)m.rx_delay_base);
  if (oh & MC_OPT_RX_BOOST) put(o, "rx_boosted_gain: %s\n", boolStr(m.rx_boost));
  if (oh & MC_OPT_REPEAT) put(o, "client_repeat: %s\n", boolStr(m.client_repeat));
  if (oh & MC_OPT_PATH_HASH) put(o, "path_hash_bytes: %u\n", (unsigned)(m.path_hash_mode + 1));
  if (oh & MC_OPT_SCOPE) putStr(o, "flood_scope", m.scope_name);
  if (oh & MC_OPT_POSITION) {
    put(o, "manual_lat: %.6f\n", m.manual_lat / 1e6);
    put(o, "manual_lon: %.6f\n", m.manual_lon / 1e6);
  }
  // One line each: "channel: "<key in hex> <name>"".
  for (int i = 0; i < s.channel_count && i < kMcCfgMaxChannels; i++) {
    const McCfgChannel& c = s.channels[i];
    char val[2 * sizeof(c.secret) + 1 + sizeof(c.name)];
    if (!c.name[0] || (c.secret_len != 16 && c.secret_len != 32)) continue;
    if (!mcHexEncode(c.secret, c.secret_len, val, sizeof val)) continue;
    const size_t used = strlen(val);
    snprintf(val + used, sizeof val - used, " %s", c.name);
    putStr(o, "channel", val);
  }
  for (int i = 0; i < s.contact_count && i < kMcCfgMaxContacts; i++) {
    const McCfgContact& c = s.contacts[i];
    char key[2 * sizeof(c.pub_key) + 1];
    char val[192];
    mcHexEncode(c.pub_key, sizeof c.pub_key, key, sizeof key);
    snprintf(val, sizeof val, "%s %u %u %.6f %.6f %lu %lu %s", key, (unsigned)c.type, (unsigned)c.flags,
             c.lat / 1e6, c.lon / 1e6, (unsigned long)c.last_advert, (unsigned long)c.lastmod, c.name);
    putStr(o, "contact", val);
  }
  if (withIdentity && (s.has & MC_CFG_IDENTITY) && mcIdentityLenValid(s.identity_len)) {
    char hex[2 * sizeof(s.identity) + 1];
    if (mcHexEncode(s.identity, s.identity_len, hex, sizeof hex)) {
      put(o, "# The node's private key. Anyone holding it can be this node.\n");
      put(o, "private_key: %s\n", hex);
    }
  }
  put(o, "%s\n", kMcCfgEndMarker);
  return o.ok ? o.pos : 0;
}

bool mcCfgParse(const char* text, size_t len, McCfgSnapshot& s) {
  memset(&s, 0, sizeof s);
  if (!text) return false;
  bool format_ok = false;
  bool ended = false;
  uint8_t radio_seen = 0;   // one bit per radio field
  McRadioParams radio{};
  uint8_t pos_seen = 0;
  bool wifi_open = false;   // a saved network waiting for its password
  McMeshOpts& m = s.opts;

  const char* p = text;
  const char* end = text + len;
  while (p < end) {
    const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
    const char* line_end = nl ? nl : end;
    size_t line_len = (size_t)(line_end - p);
    const char* line = p;
    p = nl ? nl + 1 : end;

    // Compared with trailing whitespace trimmed, as every line is.
    size_t tl = line_len;
    while (tl && (line[tl - 1] == '\r' || line[tl - 1] == ' ')) tl--;
    size_t ml = strlen(kMcCfgEndMarker);
    if (tl == ml && !memcmp(line, kMcCfgEndMarker, ml)) {
      ended = true;
      break;
    }

    char key[32];
    char val[2 * sizeof(s.identity) + 8];
    if (!splitLine(line, line_len, key, sizeof key, val, sizeof val)) continue;

    long n = 0;
    float f = 0;
    bool b = false;
    if (!strcmp(key, "format")) {
      format_ok = !strcmp(val, kMcCfgFormat);
    } else if (!strcmp(key, "node_name")) {
      if (val[0] && copyStr(s.node_name, sizeof s.node_name, val)) s.has |= MC_CFG_NAME;
    } else if (!strcmp(key, "radio_freq")) {
      if (parseFloat(val, f)) {
        radio.freq = f;
        radio_seen |= 1;
      }
    } else if (!strcmp(key, "radio_bw")) {
      if (parseFloat(val, f)) {
        radio.bw = f;
        radio_seen |= 2;
      }
    } else if (!strcmp(key, "radio_sf")) {
      if (parseLong(val, kMcSfMin, kMcSfMax, n)) {
        radio.sf = (uint8_t)n;
        radio_seen |= 4;
      }
    } else if (!strcmp(key, "radio_cr")) {
      if (parseLong(val, kMcCrMin, kMcCrMax, n)) {
        radio.cr = (uint8_t)n;
        radio_seen |= 8;
      }
    } else if (!strcmp(key, "radio_tx_power")) {
      if (parseLong(val, kMcTxPowerMin, kMcTxPowerMax, n)) {
        radio.tx_power = (int8_t)n;
        radio_seen |= 16;
      }
    } else if (!strcmp(key, "pager_module")) {
      if (!strcmp(val, "pager") || !strcmp(val, "pager1w")) {
        s.pager_1w = val[5] != '\0';
        s.has |= MC_CFG_PAGER;
      }
    } else if (!strcmp(key, "pager_high_power")) {
      if (parseBool(val, b)) {
        s.pager_high_power = b;
        s.has |= MC_CFG_PAGER_HP;
      }
    } else if (!strcmp(key, "orientation")) {
      for (size_t i = 0; i < sizeof kOrientNames / sizeof *kOrientNames; i++) {
        if (!strcmp(val, kOrientNames[i])) {
          s.orientation = (uint8_t)i;
          s.has |= MC_CFG_ORIENT;
        }
      }
    } else if (!strcmp(key, "chat_style")) {
      for (size_t i = 0; i < sizeof kChatStyleNames / sizeof *kChatStyleNames; i++) {
        if (!strcmp(val, kChatStyleNames[i])) {
          s.chat_style = (uint8_t)i;
          s.has |= MC_CFG_CHAT_STYLE;
        }
      }
    } else if (!strcmp(key, "vibration")) {
      for (size_t i = 0; i < sizeof kVibrationNames / sizeof *kVibrationNames; i++) {
        if (!strcmp(val, kVibrationNames[i])) {
          s.vibration = (uint8_t)i;
          s.has |= MC_CFG_VIBRATION;
        }
      }
    } else if (!strcmp(key, "share_location")) {
      if (parseBool(val, b)) {
        s.share_loc = b;
        s.has |= MC_CFG_SHARE_LOC;
      }
    } else if (!strcmp(key, "gps_enabled")) {
      if (parseBool(val, b)) {
        s.gps_on = b;
        s.has |= MC_CFG_GPS;
      }
    } else if (!strcmp(key, "global_enabled")) {
      if (parseBool(val, b)) {
        s.global_on = b;
        s.has |= MC_CFG_GLOBAL;
      }
    } else if (!strcmp(key, "keyboard_blink")) {
      if (parseBool(val, b)) {
        s.kb_blink = b;
        s.has |= MC_CFG_KB_BLINK;
      }
    } else if (!strcmp(key, "keyboard_blink_timeout_secs")) {
      if (parseLong(val, 0, 3600, n)) {
        s.blink_timeout_secs = (uint16_t)n;
        s.has |= MC_CFG_BLINK_TIMEOUT;
      }
    } else if (!strcmp(key, "quick_settings")) {
      static_assert(sizeof s.quick_tiles == qtog::kSlots, "one byte per tile");
      if (qtog::parseSlots(val, s.quick_tiles)) s.has |= MC_CFG_QUICK;
    } else if (!strcmp(key, "keyboard_light_on")) {
      if (parseBool(val, b)) {
        s.kb_light_on = b;
        s.has |= MC_CFG_KB_LIGHT_ON;
      }
    } else if (!strcmp(key, "external_antenna")) {
      if (parseBool(val, b)) {
        s.ext_antenna = b;
        s.has |= MC_CFG_ANTENNA;
      }
    } else if (!strcmp(key, "keyboard_light")) {
      if (parseLong(val, 0, 255, n)) {
        s.kb_level = (uint8_t)n;
        s.has |= MC_CFG_KB_LEVEL;
      }
    } else if (!strcmp(key, "keyboard_light_timeout_secs")) {
      if (parseLong(val, 0, 3600, n)) {
        s.kb_timeout_secs = (uint16_t)n;
        s.has |= MC_CFG_KB_TIMEOUT;
      }
    } else if (!strcmp(key, "wifi_enabled")) {
      if (parseBool(val, b)) {
        s.wifi_on = b;
        s.has |= MC_CFG_WIFI_ON;
      }
    } else if (!strcmp(key, "wifi_ssid")) {
      if (copyStr(s.wifi_ssid, sizeof s.wifi_ssid, val)) s.has |= MC_CFG_WIFI_SSID;
    } else if (!strcmp(key, "wifi_pass")) {
      if (copyStr(s.wifi_pass, sizeof s.wifi_pass, val)) s.has |= MC_CFG_WIFI_PASS;
    } else if (!strcmp(key, "wifi_ap_mode")) {
      if (parseBool(val, b)) {
        s.wifi_ap = b;
        s.has |= MC_CFG_WIFI_AP;
      }
    } else if (!strcmp(key, "saved_wifi_ssid")) {
      wifi_open = val[0] && s.wifi_saved_count < kMcCfgMaxWifi &&
                  copyStr(s.wifi_saved[s.wifi_saved_count].ssid, sizeof s.wifi_saved[0].ssid, val);
      if (wifi_open) {
        s.wifi_saved_count++;
        s.has |= MC_CFG_WIFI_SAVED;
      }
    } else if (!strcmp(key, "saved_wifi_pass")) {
      if (wifi_open) {
        McCfgWifi& w = s.wifi_saved[s.wifi_saved_count - 1];
        copyStr(w.pass, sizeof w.pass, val);
      }
      wifi_open = false;
    } else if (!strcmp(key, "nav_bar")) {
      if (parseBool(val, b)) {
        s.nav_bar = b;
        s.has |= MC_CFG_NAV_BAR;
      }
    } else if (!strcmp(key, "nav_align")) {
      for (uint8_t i = 0; i < 3; i++) {
        if (!strcmp(val, kNavAlignNames[i])) {
          s.nav_align = i;
          s.has |= MC_CFG_NAV_ALIGN;
        }
      }
    } else if (!strcmp(key, "channel_panel_locked")) {
      if (parseBool(val, b)) {
        s.chan_panel_locked = b;
        s.has |= MC_CFG_CHAN_PANEL;
      }
    } else if (!strcmp(key, "update_channel")) {
      for (uint8_t i = 0; i < 3; i++) {
        if (!strcmp(val, kOtaChannelNames[i])) {
          s.ota_channel = i;
          s.has |= MC_CFG_OTA_CHANNEL;
        }
      }
    } else if (!strcmp(key, "update_check_on_boot")) {
      if (parseBool(val, b)) {
        s.ota_boot_check = b;
        s.has |= MC_CFG_OTA_BOOT;
      }
    } else if (!strcmp(key, "brightness")) {
      if (parseLong(val, 10, 100, n)) {
        s.brightness = (uint8_t)n;
        s.has |= MC_CFG_BRIGHTNESS;
      }
    } else if (!strcmp(key, "alert_sound")) {
      for (size_t i = 0; i < sizeof kAlertSoundNames / sizeof *kAlertSoundNames; i++) {
        if (!strcmp(val, kAlertSoundNames[i])) {
          s.alert_sound = (uint8_t)i;
          s.has |= MC_CFG_ALERT_SOUND;
        }
      }
    } else if (!strcmp(key, "alerts_muted")) {
      if (parseBool(val, b)) {
        s.alert_muted = b;
        s.has |= MC_CFG_ALERT_MUTE;
      }
    } else if (!strcmp(key, "startup_sound")) {
      if (parseBool(val, b)) {
        s.startup_sound = b;
        s.has |= MC_CFG_STARTUP_SOUND;
      }
    } else if (!strcmp(key, "volume")) {
      if (parseLong(val, 0, 100, n)) {
        s.volume_pct = (uint8_t)n;
        s.has |= MC_CFG_VOLUME;
      }
    } else if (!strcmp(key, "screen_on_secs")) {
      if (parseLong(val, 0, 86400, n)) {
        s.screen_on_secs = (uint32_t)n;
        s.has |= MC_CFG_SCREEN_ON;
      }
    } else if (!strcmp(key, "ui_theme")) {
      if (parseLong(val, 0, 255, n)) {
        s.ui_theme = (uint8_t)n;
        s.has |= MC_CFG_THEME;
      }
    } else if (!strcmp(key, "ui_mode")) {
      if (parseLong(val, 0, 255, n)) {
        s.ui_mode = (uint8_t)n;
        s.has |= MC_CFG_UI_MODE;
      }
    } else if (!strcmp(key, "clock_format")) {
      if (parseLong(val, 0, 255, n)) {
        s.clock_format = (uint8_t)n;
        s.has |= MC_CFG_CLOCK;
      }
    } else if (!strcmp(key, "display_units")) {
      if (parseLong(val, 0, 1, n)) {
        s.display_units = (uint8_t)n;
        s.has |= MC_CFG_UNITS;
      }
    } else if (!strcmp(key, "text_size")) {
      if (parseLong(val, 0, 3, n)) {
        s.text_size = (uint8_t)n;
        s.has |= MC_CFG_TEXT_SIZE;
      }
    } else if (!strcmp(key, "timezone")) {
      if (copyStr(s.tz, sizeof s.tz, val)) s.has |= MC_CFG_TZ;
    } else if (!strcmp(key, "ntp_server")) {
      if (copyStr(s.ntp, sizeof s.ntp, val)) s.has |= MC_CFG_NTP;
    } else if (!strcmp(key, "bluetooth")) {
      if (parseBool(val, b)) {
        s.ble_on = b;
        s.has |= MC_CFG_BLE;
      }
    } else if (!strcmp(key, "bluetooth_pin")) {
      if (parseLong(val, 0, 999999, n) && (n == 0 || n >= 100000)) {
        s.ble_pin = (uint32_t)n;
        s.has |= MC_CFG_BLE_PIN;
      }
    } else if (!strcmp(key, "usb_companion")) {
      if (parseBool(val, b)) {
        s.usb_companion = b;
        s.has |= MC_CFG_USB_COMP;
      }
    } else if (!strcmp(key, "contacts_auto_add")) {
      if (!strcmp(val, "all") || !strcmp(val, "selected")) {
        m.manual_add = val[0] == 's' ? 1 : 0;
        s.opts_has |= MC_OPT_MANUAL_ADD;
      }
    } else if (!strcmp(key, "contacts_auto_add_types")) {
      uint8_t bits = 0;
      if (parseTypes(val, bits)) {
        m.autoadd_config = (uint8_t)((m.autoadd_config & MC_AUTOADD_OVERWRITE) | bits);
        s.opts_has |= MC_OPT_AUTOADD_TYPES;
      }
    } else if (!strcmp(key, "contacts_overwrite_oldest")) {
      if (parseBool(val, b)) {
        m.autoadd_config = (uint8_t)((m.autoadd_config & ~MC_AUTOADD_OVERWRITE) | (b ? MC_AUTOADD_OVERWRITE : 0));
        s.opts_has |= MC_OPT_OVERWRITE;
      }
    } else if (!strcmp(key, "contacts_max_hops")) {
      if (parseLong(val, 0, kMcAutoAddHopsMax, n)) {
        m.autoadd_max_hops = (uint8_t)n;
        s.opts_has |= MC_OPT_MAX_HOPS;
      }
    } else if (!strcmp(key, "telemetry_base")) {
      if (parseTelem(val, m.telem_base)) s.opts_has |= MC_OPT_TELEM_BASE;
    } else if (!strcmp(key, "telemetry_location")) {
      if (parseTelem(val, m.telem_loc)) s.opts_has |= MC_OPT_TELEM_LOC;
    } else if (!strcmp(key, "telemetry_environment")) {
      if (parseTelem(val, m.telem_env)) s.opts_has |= MC_OPT_TELEM_ENV;
    } else if (!strcmp(key, "extra_acks")) {
      if (parseLong(val, 0, kMcMultiAcksMax, n)) {
        m.multi_acks = (uint8_t)n;
        s.opts_has |= MC_OPT_MULTI_ACKS;
      }
    } else if (!strcmp(key, "airtime_factor")) {
      if (parseFloat(val, f) && f >= 0.0f && f <= kMcAirtimeMax) {
        m.airtime_factor = f;
        s.opts_has |= MC_OPT_AIRTIME;
      }
    } else if (!strcmp(key, "rx_delay_base")) {
      if (parseFloat(val, f) && f >= 0.0f && f <= kMcRxDelayMax) {
        m.rx_delay_base = f;
        s.opts_has |= MC_OPT_RX_DELAY;
      }
    } else if (!strcmp(key, "rx_boosted_gain")) {
      if (parseBool(val, b)) {
        m.rx_boost = b;
        s.opts_has |= MC_OPT_RX_BOOST;
      }
    } else if (!strcmp(key, "client_repeat")) {
      if (parseBool(val, b)) {
        m.client_repeat = b;
        s.opts_has |= MC_OPT_REPEAT;
      }
    } else if (!strcmp(key, "path_hash_bytes")) {
      if (parseLong(val, 1, kMcPathHashModeMax + 1, n)) {
        m.path_hash_mode = (uint8_t)(n - 1);
        s.opts_has |= MC_OPT_PATH_HASH;
      }
    } else if (!strcmp(key, "flood_scope")) {
      if (copyStr(m.scope_name, sizeof m.scope_name, val)) s.opts_has |= MC_OPT_SCOPE;
    } else if (!strcmp(key, "manual_lat")) {
      if (parseDeg(val, 90.0, m.manual_lat)) pos_seen |= 1;
    } else if (!strcmp(key, "manual_lon")) {
      if (parseDeg(val, 180.0, m.manual_lon)) pos_seen |= 2;
    } else if (!strcmp(key, "channel")) {
      char* name = strchr(val, ' ');
      if (name && s.channel_count < kMcCfgMaxChannels) {
        *name++ = '\0';
        McCfgChannel c{};
        const int got = mcHexDecode(val, c.secret, sizeof c.secret);
        if ((got == 16 || got == 32) && name[0] && copyStr(c.name, sizeof c.name, name)) {
          c.secret_len = (uint8_t)got;
          s.channels[s.channel_count++] = c;
        }
      }
    } else if (!strcmp(key, "contact")) {
      if (s.contact_count < kMcCfgMaxContacts && parseContact(val, s.contacts[s.contact_count])) s.contact_count++;
    } else if (!strcmp(key, "private_key")) {
      uint8_t buf[sizeof s.identity];
      int got = mcHexDecode(val, buf, sizeof buf);
      if (got > 0 && mcIdentityLenValid((size_t)got)) {
        memcpy(s.identity, buf, (size_t)got);
        s.identity_len = (uint8_t)got;
        s.has |= MC_CFG_IDENTITY;
      }
    }
  }

  if (!format_ok || !ended) {
    memset(&s, 0, sizeof s);
    return false;
  }
  if (pos_seen == 3) {
    s.opts_has |= MC_OPT_POSITION;
  } else {
    m.manual_lat = m.manual_lon = 0;
  }
  if (radio_seen == 31 && mcRadioValid(radio)) {
    s.radio = radio;
    s.has |= MC_CFG_RADIO;
  }
  return true;
}

void mcOptsMerge(McMeshOpts& d, const McMeshOpts& s, uint32_t has) {
  if (has & MC_OPT_MANUAL_ADD) d.manual_add = s.manual_add;
  if (has & MC_OPT_AUTOADD_TYPES)
    d.autoadd_config = (uint8_t)((d.autoadd_config & MC_AUTOADD_OVERWRITE) | (s.autoadd_config & ~MC_AUTOADD_OVERWRITE));
  if (has & MC_OPT_OVERWRITE)
    d.autoadd_config = (uint8_t)((d.autoadd_config & ~MC_AUTOADD_OVERWRITE) | (s.autoadd_config & MC_AUTOADD_OVERWRITE));
  if (has & MC_OPT_MAX_HOPS) d.autoadd_max_hops = s.autoadd_max_hops;
  if (has & MC_OPT_TELEM_BASE) d.telem_base = s.telem_base;
  if (has & MC_OPT_TELEM_LOC) d.telem_loc = s.telem_loc;
  if (has & MC_OPT_TELEM_ENV) d.telem_env = s.telem_env;
  if (has & MC_OPT_MULTI_ACKS) d.multi_acks = s.multi_acks;
  if (has & MC_OPT_AIRTIME) d.airtime_factor = s.airtime_factor;
  if (has & MC_OPT_RX_DELAY) d.rx_delay_base = s.rx_delay_base;
  if (has & MC_OPT_RX_BOOST) d.rx_boost = s.rx_boost;
  if (has & MC_OPT_REPEAT) d.client_repeat = s.client_repeat;
  if (has & MC_OPT_PATH_HASH) d.path_hash_mode = s.path_hash_mode;
  if (has & MC_OPT_SCOPE) memcpy(d.scope_name, s.scope_name, sizeof d.scope_name);
  if (has & MC_OPT_POSITION) {
    d.manual_lat = s.manual_lat;
    d.manual_lon = s.manual_lon;
  }
}
