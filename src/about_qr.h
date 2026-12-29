// SPDX-License-Identifier: GPL-3.0-or-later
// The About screen's text and QR codes, shared by the device page and the web
// config. The QR bitmaps come from tools/gen_about_qr.py (about_qr_data.h).
#pragma once
#include <stddef.h>
#include <stdint.h>

struct AboutQrCode {
    const char *url;
    uint8_t size;          // modules per side, without the quiet zone
    const uint8_t *bits;   // rows MSB first, each padded to whole bytes
};

extern const AboutQrCode kAboutQrSite;
extern const AboutQrCode kAboutQrGithub;
extern const AboutQrCode kAboutQrWadamesh;

extern const char kAboutName[];
extern const char kAboutAuthor[];   // "Made by %s" fills this in
// English translation keys: the device draws them through TR().
extern const char *const kAboutMadeBy;   // "%s" once
extern const char *const kAboutBio;
extern const char *const kAboutThanksTitle;
extern const char *const kAboutThanks;
extern const char kAboutUrlSite[];
extern const char kAboutUrlGithub[];
extern const char kAboutUrlWadamesh[];

// Quiet zone the SVG adds around the code, in modules.
constexpr int kAboutQrQuiet = 4;

bool aboutQrModule(const AboutQrCode &q, int x, int y);

// A complete <svg> (white quiet zone, one black <path>). Returns its length,
// or 0 when cap is too small; out is always NUL-terminated when cap > 0.
size_t aboutQrSvg(const AboutQrCode &q, char *out, size_t cap);

// Whether two codes qrPx wide fit side by side on a screen screenW wide.
bool aboutQrSideBySide(int screenW, int qrPx);
