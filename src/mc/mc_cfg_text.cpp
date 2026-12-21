// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt's config_io (same author, GPL-3.0).
#include "mc/mc_cfg_text.h"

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
  if (s.has & MC_CFG_SHARE_LOC) put(o, "share_location: %s\n", boolStr(s.share_loc));
  if (s.has & MC_CFG_GPS) put(o, "gps_enabled: %s\n", boolStr(s.gps_on));
  if (s.has & MC_CFG_WIFI_ON) put(o, "wifi_enabled: %s\n", boolStr(s.wifi_on));
  if (s.has & MC_CFG_WIFI_SSID) putStr(o, "wifi_ssid", s.wifi_ssid);
  if (s.has & MC_CFG_WIFI_PASS) putStr(o, "wifi_pass", s.wifi_pass);
  if (s.has & MC_CFG_BRIGHTNESS) put(o, "brightness: %u\n", (unsigned)s.brightness);
  if (s.has & MC_CFG_SCREEN_ON) put(o, "screen_on_secs: %lu\n", (unsigned long)s.screen_on_secs);
  if (s.has & MC_CFG_THEME) put(o, "ui_theme: %u\n", (unsigned)s.ui_theme);
  if (s.has & MC_CFG_UI_MODE) put(o, "ui_mode: %u\n", (unsigned)s.ui_mode);
  if (s.has & MC_CFG_CLOCK) put(o, "clock_format: %u\n", (unsigned)s.clock_format);
  if (s.has & MC_CFG_UNITS) put(o, "display_units: %u\n", (unsigned)s.display_units);
  if (s.has & MC_CFG_TZ) putStr(o, "timezone", s.tz);
  if (s.has & MC_CFG_NTP) putStr(o, "ntp_server", s.ntp);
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
    } else if (!strcmp(key, "wifi_enabled")) {
      if (parseBool(val, b)) {
        s.wifi_on = b;
        s.has |= MC_CFG_WIFI_ON;
      }
    } else if (!strcmp(key, "wifi_ssid")) {
      if (copyStr(s.wifi_ssid, sizeof s.wifi_ssid, val)) s.has |= MC_CFG_WIFI_SSID;
    } else if (!strcmp(key, "wifi_pass")) {
      if (copyStr(s.wifi_pass, sizeof s.wifi_pass, val)) s.has |= MC_CFG_WIFI_PASS;
    } else if (!strcmp(key, "brightness")) {
      if (parseLong(val, 10, 100, n)) {
        s.brightness = (uint8_t)n;
        s.has |= MC_CFG_BRIGHTNESS;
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
    } else if (!strcmp(key, "timezone")) {
      if (copyStr(s.tz, sizeof s.tz, val)) s.has |= MC_CFG_TZ;
    } else if (!strcmp(key, "ntp_server")) {
      if (copyStr(s.ntp, sizeof s.ntp, val)) s.has |= MC_CFG_NTP;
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
  if (radio_seen == 31 && mcRadioValid(radio)) {
    s.radio = radio;
    s.has |= MC_CFG_RADIO;
  }
  return true;
}
