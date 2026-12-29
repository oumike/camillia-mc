// SPDX-License-Identifier: GPL-3.0-or-later
// camillia-mc-gtk's web config, on the core thread (core_thread.h):
// startWebCfg() of src/ui/22_settings.inc, with the approval prompt a dialog
// of the window's (corehost::WebApproval).
#include <Arduino.h>

#include "config_store.h"
#include "core_thread.h"
#include "ui_theme_presets.h"
#include "web_config.h"

namespace {

// src/ui/02_theme_alerts.inc's: t/255 of the way from c1 to c2, in rgb565.
uint16_t blend565(uint16_t c1, uint16_t c2, uint8_t t) {
    const int r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
    const int r2 = (c2 >> 11) & 0x1F, g2 = (c2 >> 5) & 0x3F, b2 = c2 & 0x1F;
    const int r = r1 + ((r2 - r1) * t) / 255;
    const int g = g1 + ((g2 - g1) * t) / 255;
    const int b = b1 + ((b2 - b1) * t) / 255;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

// The palette ui::applyTheme() draws the window in.
bool themeColors(WebThemeColors *out) {
    if (!out) return false;
    const corehost::ThemeChanged t = settingsstore::theme();
    out->isLight = t.light;
    out->bg = t.bgMain;
    out->panel = t.panelBg;
    out->panelAlt = t.panelAlt;
    out->inputBg = t.panelAlt;
    out->accent = t.accent;
    out->panelStrong = blend565(t.panelAlt, t.accent, t.light ? 36 : 48);
    out->divider = blend565(t.panelAlt, t.bgMain, t.light ? 135 : 150);
    out->dividerHi = blend565(t.panelAlt, t.accent, t.light ? 60 : 80);
    out->text = t.light ? rgb565(0x1E, 0x24, 0x2C) : rgb565(0xF3, 0xF6, 0xFA);
    out->textDim = t.light ? rgb565(0x5E, 0x68, 0x76) : rgb565(0xB7, 0xC0, 0xCC);
    out->onAccent = t.light ? rgb565(0xFF, 0xFF, 0xFF) : rgb565(0x08, 0x0D, 0x14);
    out->good = rgb565(0x3A, 0xC7, 0x62);
    out->warn = rgb565(0xF2, 0xB5, 0x2E);
    out->bad = rgb565(0xE0, 0x4F, 0x4F);
    return true;
}

}  // namespace

const char *webhost::setEnabled(bool on) {
    if (!on) {
        webCfgStop();
        return nullptr;
    }
    WebCfgHooks hooks;
    hooks.globalChanged = [] { chatstore::dirty(); };
    hooks.approvalRequested = [](const char *ip) { corehost::push(corehost::WebApproval{ip ? ip : "?"}); };
    hooks.approvalEnded = [] { corehost::push(corehost::WebApproval{}); };
    hooks.themeColors = themeColors;
    hooks.chartSnapshot = toolstore::samples;
    webCfgSetHooks(hooks);
    // Never the hotspot: the network is the system's.
    return webCfgStart(/*apMode=*/false) ? nullptr : "Web config could not start.";
}

void webhost::service() {
    if (webCfgRunning()) webCfgLoop();
}

void corehost::decideWeb(WebDecision d) {
    post([d] {
        webCfgDecide(d == WebDecision::Allow    ? WEBCFG_ALLOW
                     : d == WebDecision::Always ? WEBCFG_ALWAYS
                                                : WEBCFG_DENY);
    });
}
