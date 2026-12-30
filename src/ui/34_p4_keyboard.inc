// SPDX-License-Identifier: GPL-3.0-or-later
// The T-Display P4's clip-on keyboard: what changes when it comes or goes
// (from camillia-mt). Part of main_lvgl.cpp.
#if defined(DEVICE_TDISPLAY_P4)
// The bottom bar's height on the pixel-doubled P4. Portrait's 63 and landscape's
// 42 are sized for a thumb; landscape with the keyboard expansion on is driven
// from the keys, which the F-key beside each glyph names, so the bar gives most
// of that height back to the chat. 30 still clears the 18 px glyph by a few
// pixels top and bottom. The side column (Nav Alignment Left/Right) is not
// affected: it is sized by the screen's height, not by this.
static int p4NavBarHeight() {
    if (uiPortrait()) return 63;
    return keyboardAttached() ? 30 : 42;
}

// Whether the bar on screen was built with the keyboard on (buildUi()).
static bool s_navBuiltWithKeyboard = false;

// Once per loop: in landscape the bar's height and its F-key labels follow the
// keyboard, and every screen is laid out around the bar, so a change is a
// rebuild. It waits while something is being typed, which a rebuild would lose.
static void serviceP4NavBar() {
    if (!s_rootScreen || uiPortrait() || !bottomNavEnabled()) return;
    if (keyboardAttached() == s_navBuiltWithKeyboard) return;
    if (s_composeModal || s_chanTextModal || s_setTextBackdrop || s_onbStep != ONB_OFF
        || s_lockScreenActive || s_screenAsleep) return;
    scheduleUiRebuild(s_cfgModal != nullptr);
}

// ── Keyboard expansion -> landscape ──────────────────────────────────────────
// Clipping the keyboard on in portrait counts down ten seconds and reboots
// into landscape; Reboot now (or Enter) skips the wait, Cancel (or Esc) stays
// in portrait. Taking the keyboard off changes nothing -- landscape is usable
// without it.
//
// Only a change from absent to present counts, and the last state seen is kept
// in NVS (`kbSeen`) so that holds across power-offs too. Otherwise a keyboard
// left attached would undo a Portrait chosen in Settings at every boot. Kept out
// of the settings blob, like the antenna, so a restored backup cannot start a
// reboot.
static constexpr uint32_t kKbLandscapeCountdownSecs = 10;
static lv_obj_t   *s_kbLandscapeBackdrop = nullptr;
static lv_obj_t   *s_kbLandscapeText = nullptr;
static lv_timer_t *s_kbLandscapeTimer = nullptr;
static uint32_t    s_kbLandscapeSecsLeft = 0;
// 0 absent, 1 present, 0xFF not yet read from NVS.
static uint8_t     s_kbSeen = 0xFF;

static void kbSeenStore(bool present) {
    const uint8_t v = present ? 1 : 0;
    if (s_kbSeen == v) return;
    s_kbSeen = v;
    Preferences p;
    if (p.begin(kCmcNvsNs, false)) {
        p.putUChar("kbSeen", v);
        p.end();
    }
}

static void closeKbLandscapePrompt() {
    if (s_kbLandscapeTimer) {
        lv_timer_del(s_kbLandscapeTimer);
        s_kbLandscapeTimer = nullptr;
    }
    if (lvObjValid(s_kbLandscapeBackdrop)) lv_obj_del(s_kbLandscapeBackdrop);
    s_kbLandscapeBackdrop = nullptr;
    s_kbLandscapeText = nullptr;
}

static void kbLandscapeRebootNow() {
    Serial.println("[orient] keyboard attached - rebooting into Landscape");
    closeKbLandscapePrompt();
    orientSaveAndRestart(UI_ORIENT_LANDSCAPE);
}

static void kbLandscapeCancel() {
    Serial.println("[orient] keyboard landscape switch cancelled");
    closeKbLandscapePrompt();
}

static void refreshKbLandscapeText() {
    if (!s_kbLandscapeText) return;
    lv_label_set_text_fmt(s_kbLandscapeText,
                          TR("Keyboard attached. Switching to landscape in %u s."),
                          (unsigned)s_kbLandscapeSecsLeft);
}

static void onKbLandscapeTick(lv_timer_t *t) {
    LV_UNUSED(t);
    if (s_kbLandscapeSecsLeft > 0) s_kbLandscapeSecsLeft--;
    if (s_kbLandscapeSecsLeft == 0) {
        kbLandscapeRebootNow();
        return;
    }
    refreshKbLandscapeText();
}

static void openKbLandscapePrompt() {
    if (!s_rootScreen || s_kbLandscapeBackdrop) return;
    const int w = lv_disp_get_hor_res(NULL);
    const int h = lv_disp_get_ver_res(NULL);
    int modalW = w - 40;
    if (modalW > 320) modalW = 320;

    // The confirm dialog's colours, so it reads as one of the family.
    const bool lightUi = (s_cfg.uiMode == UI_MODE_LIGHT);
    const lv_color_t modalBg = lightUi ? lv_color_hex(0xEAF1FB) : lv_color_hex(0x0E285B);
    const lv_color_t modalBorder = lightUi ? lv_color_hex(0x6E8FB8) : lv_color_hex(0x5C86C6);
    const lv_color_t textColor = lightUi ? lv_color_hex(0x16233A) : lv_color_hex(0xD9E8FF);
    const uint32_t cancelBg = lightUi ? 0xC76565 : 0x6B3030;
    const uint32_t rebootBg = lightUi ? 0x429A56 : 0x2F6B30;

    s_kbLandscapeBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_kbLandscapeBackdrop, w, h);
    lv_obj_align(s_kbLandscapeBackdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_kbLandscapeBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_kbLandscapeBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_kbLandscapeBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_kbLandscapeBackdrop, LV_OPA_40, 0);
    lv_obj_set_style_border_width(s_kbLandscapeBackdrop, 0, 0);
    lv_obj_set_style_pad_all(s_kbLandscapeBackdrop, 0, 0);

    lv_obj_t *modal = lv_obj_create(s_kbLandscapeBackdrop);
    lv_obj_set_size(modal, modalW, LV_SIZE_CONTENT);
    lv_obj_align(modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(modal, modalBg, 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(modal, 1, 0);
    lv_obj_set_style_border_color(modal, modalBorder, 0);
    lv_obj_set_style_pad_all(modal, 12, 0);
    lv_obj_set_style_pad_row(modal, 12, 0);
    lv_obj_set_flex_flow(modal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(modal, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    s_kbLandscapeText = lv_label_create(modal);
    lv_obj_set_width(s_kbLandscapeText, lv_pct(100));
    lv_obj_set_style_text_font(s_kbLandscapeText, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_kbLandscapeText, textColor, 0);
    lv_obj_set_style_text_align(s_kbLandscapeText, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_kbLandscapeText, LV_LABEL_LONG_WRAP);

    lv_obj_t *row = lv_obj_create(modal);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 14, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    auto makeBtn = [](lv_obj_t *parent, const char *text, uint32_t bg, lv_event_cb_t cb) {
        lv_obj_t *btn = lv_btn_create(parent);
        lv_obj_set_height(btn, 40);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lbl = lv_label_create(btn);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
        lv_label_set_text(lbl, text);
        lv_obj_center(lbl);
    };
    makeBtn(row, TR("Cancel"), cancelBg,
            [](lv_event_t *e) { LV_UNUSED(e); kbLandscapeCancel(); });
    makeBtn(row, TR("Reboot now"), rebootBg,
            [](lv_event_t *e) { LV_UNUSED(e); kbLandscapeRebootNow(); });

    lv_obj_move_foreground(s_kbLandscapeBackdrop);
    s_kbLandscapeSecsLeft = kKbLandscapeCountdownSecs;
    refreshKbLandscapeText();
    s_kbLandscapeTimer = lv_timer_create(onKbLandscapeTick, 1000, nullptr);
    Serial.printf("[orient] keyboard attached in portrait - landscape in %u s\n",
                  (unsigned)kKbLandscapeCountdownSecs);
}

// Keys while the countdown is up: Enter reboots now, Esc cancels, everything
// else is swallowed so nothing underneath moves while it is deciding.
static bool kbLandscapePromptHandleKey(char k) {
    if (!s_kbLandscapeBackdrop) return false;
    if (k == KEY_ENTER) kbLandscapeRebootNow();
    else if (k == KEY_ESCAPE) kbLandscapeCancel();
    return true;
}

// Once per loop. Waits out first-time setup, the lock screen and a dark panel
// rather than counting down where nobody can see or cancel it; the attach is
// only recorded once the prompt is actually shown, so it is still pending then.
static void serviceKbLandscapeSwitch() {
    if (s_kbSeen == 0xFF) {
        Preferences p;
        s_kbSeen = 0;
        if (p.begin(kCmcNvsNs, true)) {
            s_kbSeen = p.getUChar("kbSeen", 0) ? 1 : 0;
            p.end();
        }
    }
    const bool present = keyboardAttached();
    if (!present) {
        // Pulled mid-countdown: whatever it was for is gone with it.
        if (s_kbLandscapeBackdrop) kbLandscapeCancel();
        kbSeenStore(false);
        return;
    }
    if (s_kbSeen == 1) return;
    if (!uiPortrait()) {           // already where the keyboard wants it
        kbSeenStore(true);
        return;
    }
    if (s_onbStep != ONB_OFF || s_lockScreenActive || s_screenAsleep) return;
    kbSeenStore(true);
    openKbLandscapePrompt();
}

static bool kbLandscapePromptUp() { return s_kbLandscapeBackdrop != nullptr; }
#endif   // DEVICE_TDISPLAY_P4
