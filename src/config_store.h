// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt's core/config_store and core/core_state (same
// author, GPL-3.0), reduced to the UI settings blob. Radio settings and node
// identity belong to mc/ (mc_prefs, the MeshCore identity store).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "config.h"
#include "config_io.h"

class Preferences;

// NVS namespace shared with mc/mc_prefs; the UI blob uses its own key.
static constexpr const char *kCmcNvsNs = "cmc";

extern McConfig s_cfg;
extern bool s_firstBoot;       // no stored settings were found this boot
extern bool s_radioReady;      // set once mcTargetInit() brought the radio up

// Debounced save: marks the blob for a write ~1.5 s after the last change.
void markConfigDirty();
extern bool     s_configDirty;
extern uint32_t s_configDirtyAtMs;

bool persistConfigToPrefs();
void flushConfigIfDirty();
void serviceConfigFlush(uint32_t nowMs);
// Everything debounced that must survive a reboot about to happen.
void flushPersistentState();
void loadConfigFromPrefs();
// The saved UI_ORIENT_*, or this build's seed. Its own key: the panel is turned
// before the settings blob is read, and it outlives a change of blob layout.
uint8_t cfgStoredOrientation();
// Coerces every loaded field into range and applies the ones that take effect
// on load (UI language). Run after any load path.
void applyLoadedConfigInvariants();
extern char s_cfgLoadReport[112];

size_t prefsGetBytesPrefix(Preferences &p, const char *key, void *buf, size_t maxLen);

// meshcomod seeds an unset clock to 1 Mar 2026 (RTC_TIME_MIN) so its advert
// timestamps keep rising; a day past that seed still counts as unset.
constexpr time_t kClockSetEpoch = 1772323200 + 86400;
inline bool clockIsSet() { return time(nullptr) >= kClockSetEpoch; }
inline bool timeSourceIsManual() { return s_cfg.timeSource == TIME_SOURCE_MANUAL; }
inline bool clockIsOursToSet() { return !timeSourceIsManual(); }
