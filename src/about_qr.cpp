// SPDX-License-Identifier: GPL-3.0-or-later
#include "about_qr.h"

#include <stdio.h>
#include <string.h>

#include "about_qr_data.h"
#include "i18n.h"

const char kAboutName[] = "Camillia for MeshCore";
const char kAboutAuthor[] = "Rhino (@oumike)";
const char *const kAboutMadeBy = TR_NOOP("Made by %s");
const char *const kAboutBio =
    TR_NOOP("Rhino builds Camillia: firmware for handheld LoRa devices, made so off-grid mesh "
            "chat feels like a real messaging app.");
const char *const kAboutThanksTitle = TR_NOOP("A big thank you to wadamesh!");
const char *const kAboutThanks =
    TR_NOOP("The wadamesh project, the touchscreen firmware for MeshCore, showed the way. Much of "
            "Camillia's MeshCore and radio support builds on its open source work.");
const char kAboutUrlSite[] = "https://camillia.sumat.org/mc/";
const char kAboutUrlGithub[] = "https://github.com/oumike";
const char kAboutUrlWadamesh[] = "https://github.com/ALLFATHER-BV/wadamesh";

bool aboutQrModule(const AboutQrCode &q, int x, int y) {
    if (x < 0 || y < 0 || x >= q.size || y >= q.size) return false;
    const int stride = (q.size + 7) / 8;
    return (q.bits[y * stride + x / 8] >> (7 - (x % 8))) & 1;
}

size_t aboutQrSvg(const AboutQrCode &q, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    const int full = q.size + 2 * kAboutQrQuiet;
    size_t n = 0;
    bool ok = true;
    auto put = [&](const char *fmt, int a, int b) {
        if (!ok) return;
        const int w = snprintf(out + n, cap - n, fmt, a, b);
        if (w < 0 || (size_t)w >= cap - n) {
            ok = false;
            return;
        }
        n += (size_t)w;
    };
    put("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 %d %d' shape-rendering='crispEdges'>",
        full, full);
    put("<rect width='%d' height='%d' fill='#fff'/><path fill='#000' d='", full, full);
    for (int y = 0; y < q.size; y++) {
        for (int x = 0; x < q.size; x++) {
            if (aboutQrModule(q, x, y)) put("M%d %dh1v1h-1z", x + kAboutQrQuiet, y + kAboutQrQuiet);
        }
    }
    if (ok) {
        const size_t tail = strlen("'/></svg>");
        if (cap - n <= tail) ok = false;
        else {
            memcpy(out + n, "'/></svg>", tail + 1);
            n += tail;
        }
    }
    if (!ok) {
        out[0] = '\0';
        return 0;
    }
    return n;
}

bool aboutQrSideBySide(int screenW, int qrPx) { return 2 * qrPx + 3 * 8 <= screenW; }
