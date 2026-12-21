// SPDX-License-Identifier: GPL-3.0-or-later
// OTA version rules, kept free of Arduino so the host tests can reach them:
// how release tags order, the version marker each image carries, and which
// versions an install may move to.
#pragma once

#include <stddef.h>
#include <ctype.h>
#include <stdint.h>
#include <string.h>

inline int parseNextVersionNumber(const char *s, int &idx) {
    if (!s) return -1;
    while (s[idx] && !isdigit((unsigned char)s[idx])) idx++;
    if (!s[idx]) return -1;

    int val = 0;
    while (isdigit((unsigned char)s[idx])) {
        val = val * 10 + (s[idx] - '0');
        idx++;
    }
    return val;
}

inline bool isPrereleaseTag(const char *tag);

// Compares the numeric components, then breaks a tie the SemVer way: a
// prerelease sorts *below* the release it leads to, so v4.7.8-alpha.3 < v4.7.8.
//
// That tail matters to a device on the alpha channel. Without it the numeric
// scan reads v4.7.8-alpha.3 as "4.7.8.3" and the finished v4.7.8 as "4.7.8.0",
// making the stable release look older — so a tester who had run every alpha of
// a version would be stranded on the last one and never offered the real thing.
inline int compareVersionTags(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    int ia = 0;
    int ib = 0;

    const bool aPre = isPrereleaseTag(a);
    const bool bPre = isPrereleaseTag(b);
    // Only the components before the '-' are the version proper; the digits
    // inside "alpha.3" are the prerelease counter and are compared separately.
    const char *aDash = strchr(a, '-');
    const char *bDash = strchr(b, '-');
    const int aLimit = aDash ? (int)(aDash - a) : (int)strlen(a);
    const int bLimit = bDash ? (int)(bDash - b) : (int)strlen(b);

    while (true) {
        int va = (ia < aLimit) ? parseNextVersionNumber(a, ia) : -1;
        int vb = (ib < bLimit) ? parseNextVersionNumber(b, ib) : -1;
        if (va >= 0 && ia > aLimit) va = -1;   // ran past the '-'
        if (vb >= 0 && ib > bLimit) vb = -1;

        if (va < 0 && vb < 0) break;
        if (va < 0) va = 0;
        if (vb < 0) vb = 0;

        if (va < vb) return -1;
        if (va > vb) return 1;
    }

    // Same release numbers. A prerelease loses to the finished release.
    if (aPre && !bPre) return -1;
    if (!aPre && bPre) return 1;
    if (!aPre && !bPre) return 0;

    // Both prereleases of the same version: compare their counters
    // ("alpha.3" vs "alpha.10") numerically, which is how release.sh numbers
    // them. A tag with no digits after the dash counts as 0.
    int ja = aDash ? (int)(aDash - a) + 1 : 0;
    int jb = bDash ? (int)(bDash - b) + 1 : 0;
    while (true) {
        int va = aDash ? parseNextVersionNumber(a, ja) : -1;
        int vb = bDash ? parseNextVersionNumber(b, jb) : -1;
        if (va < 0 && vb < 0) return 0;
        if (va < 0) va = 0;
        if (vb < 0) vb = 0;
        if (va < vb) return -1;
        if (va > vb) return 1;
    }
}

// A release tag is a prerelease when it carries a SemVer prerelease suffix,
// i.e. anything after a '-' (e.g. "v3.1.2-alpha.1"). Devices must never
// auto-update onto a prerelease — even when already running one — so these are
// never treated as an available update. Old-style suffixes without a hyphen
// (e.g. "v2.9.4a") are NOT prereleases and remain updatable.
inline bool isPrereleaseTag(const char *tag) {
    if (!tag) return false;
    for (const char *p = tag; *p; ++p) {
        if (*p == '-') return true;
    }
    return false;
}

// Whether an install may move from `running` to `candidate`, the version read
// out of the signed image. It mirrors what otaCheckLatestRelease offers, so a
// server (or anyone between it and the device) can pick which signed release
// to serve, but not one older than the device would have been offered:
//  - stable: newer only, plus the deliberate return from an alpha to stable;
//    never a prerelease.
//  - alpha: newer, or stepping onto the track from a stable build with an
//    alpha of the same version (which sorts below it), never further back.
//  - `allowSame` (the testing switch) also lets the running version reinstall.
inline bool otaInstallVersionAllowed(const char *running, const char *candidate,
                                     bool alphaChannel, bool allowSame) {
    if (!candidate || !candidate[0]) return false;
    const bool candPre = isPrereleaseTag(candidate);
    const bool runPre = isPrereleaseTag(running);
    if (!alphaChannel && candPre) return false;
    const int cmp = compareVersionTags(running, candidate);
    if (cmp < 0) return true;
    if (cmp == 0) return allowSame;
    if (!alphaChannel) return runPre;   // leaving the alpha track
    if (runPre || !candPre) return false;
    // Joining the track: only an alpha of this version or later, not any old
    // one. Compare the numbers before the '-' alone.
    char base[48];
    const char *dash = strchr(candidate, '-');
    size_t n = (size_t)(dash - candidate);
    if (n >= sizeof(base)) return false;
    memcpy(base, candidate, n);
    base[n] = '\0';
    return compareVersionTags(running, base) <= 0;
}

// Finds the version marker in an OTA image as it streams in.
//
// The release signature covers the image bytes only, and the image comes over
// plain HTTP from a tag the server chose. Each build therefore carries
// "CMC-APP-VERSION:<APP_VERSION>\n" (ota_update.cpp), which the signature
// covers too, so the device can tell which release it actually downloaded and
// refuse an older one replayed in place of the newest. The esp_app_desc_t
// version can't serve: on the prebuilt Arduino core it names the IDF build.
#define OTA_VERSION_MARKER "CMC-APP-VERSION:"

class OtaVersionScan {
public:
    static constexpr size_t kMaxVersion = 47;

    OtaVersionScan() {
        // KMP failure table: the needle overlaps itself ("CMC"), so a plain
        // restart after a partial match can miss a marker.
        fail_[0] = 0;
        for (size_t i = 1, k = 0; i < kNeedleLen; i++) {
            while (k && kNeedle[i] != kNeedle[k]) k = fail_[k - 1];
            if (kNeedle[i] == kNeedle[k]) k++;
            fail_[i] = k;
        }
    }

    void feed(const uint8_t *data, size_t len) {
        for (size_t i = 0; i < len && !found_; i++) step((char)data[i]);
    }

    bool found() const { return found_; }
    const char *version() const { return found_ ? ver_ : ""; }

private:
    static constexpr const char *kNeedle = OTA_VERSION_MARKER;
    static constexpr size_t kNeedleLen = sizeof(OTA_VERSION_MARKER) - 1;

    void step(char c) {
        if (capturing_) {
            if (c == '\n' && verLen_ > 0) {
                ver_[verLen_] = '\0';
                found_ = true;
            } else if (c == '\0' || c == '\n' || verLen_ >= kMaxVersion) {
                // The bare needle literal (NUL after it) or junk: keep looking.
                capturing_ = false;
                verLen_ = 0;
                matched_ = 0;
                match(c);
            } else {
                ver_[verLen_++] = c;
            }
            return;
        }
        match(c);
    }

    void match(char c) {
        while (matched_ && c != kNeedle[matched_]) matched_ = fail_[matched_ - 1];
        if (c == kNeedle[matched_]) matched_++;
        if (matched_ == kNeedleLen) {
            capturing_ = true;
            verLen_ = 0;
            matched_ = 0;
        }
    }

    size_t fail_[sizeof(OTA_VERSION_MARKER) - 1];
    size_t matched_ = 0;
    bool capturing_ = false;
    bool found_ = false;
    size_t verLen_ = 0;
    char ver_[kMaxVersion + 1] = {};
};
