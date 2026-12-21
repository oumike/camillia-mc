// SPDX-License-Identifier: GPL-3.0-or-later
// Signed over-the-air updates from the Camillia release proxy.
// Adapted from camillia-mt's src/ota_update.h (same author, GPL-3.0).
#pragma once

#include <Arduino.h>

// Release channels. AUTO follows the running build: a prerelease image (its
// APP_VERSION carries a '-' suffix) is on the alpha track, anything else on
// stable.
enum : uint8_t {
    OTA_CHANNEL_AUTO   = 0,
    OTA_CHANNEL_STABLE = 1,
    OTA_CHANNEL_ALPHA  = 2,
};

struct OtaCheckResult {
    bool ok;
    bool updateAvailable;
    char latestTag[48];
    char downloadUrl[256];
    char error[160];
};

typedef void (*OtaInstallProgressCb)(size_t writtenBytes, size_t totalBytes);

// The channel the check and install follow. Values outside the enum are AUTO.
void otaSetChannel(uint8_t channel);
uint8_t otaCurrentChannel();

// The two preferences, in NVS: the release channel (applied through
// otaSetChannel()) and whether to check once the station connects at boot.
// Read on first use; otaPrefsLoad() reads them now.
void otaPrefsLoad();
bool otaBootCheckEnabled();
void otaSetBootCheckEnabled(bool on);
// otaSetChannel() and remembers it.
void otaSaveChannel(uint8_t channel);

// True when the running firmware is itself a prerelease build.
bool otaRunningPrerelease();

// AUTO resolved to STABLE or ALPHA from the running build; explicit channels
// pass through. The UI shows this rather than the stored value.
uint8_t otaResolveChannel(uint8_t storedChannel);

// Release artifact slug for this build (tdeck), or "" when it has none.
const char *otaCurrentDeviceAssetSlug();

// True on the dual-slot partition table this project ships, where an update
// writes the slot that is not running. False anywhere else.
bool otaLayoutSupportsUpdate();
// True when bmorcelli's Launcher installed this firmware: Launcher keeps its own
// app at 0x10000 and runs this one from an OTA slot it created (camillia-mt
// issue #160). Updates then come through Launcher, never over the air: the
// other OTA slot belongs to Launcher or another app it installed.
bool otaInstalledByLauncher();

// Asks the release proxy for the newest release on the current channel.
// Blocks for up to ~12 s.
bool otaCheckLatestRelease(OtaCheckResult &out);

// The error otaInstallLatestRelease() reports when the release is bigger than
// this device's app slot.
extern const char kOtaErrNeedsUsbInstall[];

// Downloads tag's OTA image (the latest release when tag is null or empty),
// checks its ECDSA signature against the key built into this firmware, checks
// the version the signed image carries is the tag and one the release check
// would offer (never an older release), and makes it the next boot partition. The caller restarts. Blocks for the whole
// download.
bool otaInstallLatestRelease(const char *tag,
                             char *errOut,
                             size_t errLen,
                             OtaInstallProgressCb progressCb = nullptr);
