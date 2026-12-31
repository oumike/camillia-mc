// SPDX-License-Identifier: GPL-3.0-or-later
// The quick-settings panel's toggle model: stable toggle ids, the five-slot
// rules (defaults, sanitizing, picker candidates, settings-file text). Pure, so it
// builds and tests on the host. From camillia-mt.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace qtog {

// Written to NVS: append only, never renumber or reuse.
enum Id : uint8_t {
    WIFI = 0,
    BLUETOOTH = 1,
    GPS = 2,
    WEB_CONFIG = 3,
    GLOBAL = 4,
    SHARE_LOCATION = 5,
    MUTE_ALERTS = 6,
    KB_BLINK = 7,
    STARTUP_SOUND = 8,
    NAV_BAR = 9,
    CHANNEL_PANEL = 10,
    RX_BOOST = 11,
    CLIENT_REPEAT = 12,
    OVERWRITE_OLDEST = 13,
    USB_COMPANION = 14,
    OTA_BOOT_CHECK = 15,
    KEYBOARD_LIGHT = 16,
    SEND_ADVERT = 17,   // an action, not a switch
    HIGH_POWER = 18,
    COUNT = 19
};

constexpr int kSlots = 5;

extern const uint8_t kDefaultSlots[kSlots];  // {WIFI, BLUETOOTH, GPS, WEB_CONFIG, GLOBAL}

using SupportedFn = bool (*)(uint8_t id);

// Replaces each unsupported or duplicate slot with its default, or, when that is
// unsupported or taken, the lowest unused supported id. Never leaves a gap
// unless no supported id is left.
void sanitizeSlots(uint8_t slots[kSlots], SupportedFn supported);

// Ids that are supported and not in `slots`, ascending. Writes at most `max`
// and returns how many.
int pickerCandidates(const uint8_t slots[kSlots], SupportedFn supported, uint8_t *out, int max);

// Stable settings-file name for an id, or nullptr for an unknown id.
const char *key(uint8_t id);
// The id for a key, or -1.
int fromKey(const char *k);

// Comma-separated keys, e.g. "wifi,bluetooth,gps,web_config,global".
void formatSlots(const uint8_t slots[kSlots], char *out, size_t cap);
// Parses comma-separated keys (spaces trimmed). Unknown keys and missing
// trailing slots become 0xFF, for sanitizeSlots to fix. Returns false, leaving
// `slots` untouched, only for a null or empty input.
bool parseSlots(const char *in, uint8_t slots[kSlots]);

}  // namespace qtog
