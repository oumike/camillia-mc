// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt's Config screen (08_cfg_panel, 09/11 cfg modals,
// 22_cfg_actions; same author, GPL-3.0), rewritten for MeshCore.
// Part of main_lvgl.cpp: Settings (radio, node name, Wi-Fi, web config,
// location, display, export/import, factory reset), the Help screen and the
// one-line notice popup the rest of the UI raises.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// ── Notice popup ─────────────────────────────────────────────────────────────
// A result line over whatever screen raised it; Bksp, Enter or a tap closes it
// (the s_cfgActionMsgModal arm of the key pump).
static void closeCfgActionMessageModal() {
    if (lvObjValid(s_cfgActionMsgBackdrop)) {
        lv_obj_del(s_cfgActionMsgBackdrop);
    } else if (lvObjValid(s_cfgActionMsgModal)) {
        lv_obj_del(s_cfgActionMsgModal);
    }
    s_cfgActionMsgBackdrop = nullptr;
    s_cfgActionMsgModal = nullptr;
    s_cfgActionMsgOpenedMs = 0;
}

static void onCfgActionMessageBackdropPressed(lv_event_t *e) {
    if (lv_event_get_target_obj(e) == s_cfgActionMsgBackdrop) closeCfgActionMessageModal();
}

static void openCfgActionMessageModal(const char *msg, const char *titleText) {
    if (!s_rootScreen) return;
    const char *displayMsg = msg;
    while (displayMsg && *displayMsg && isspace((unsigned char)*displayMsg)) displayMsg++;
    if (!displayMsg || !displayMsg[0]) displayMsg = TR("No result details available.");
    Serial.printf("[ui] notice: %s\n", displayMsg);

    closeCfgActionMessageModal();

    const int screenW = lv_disp_get_hor_res(NULL);
    const int screenH = lv_disp_get_ver_res(NULL);
    int modalW = screenW - 28;
    if (modalW < 180) modalW = screenW - 8;
    if (modalW > 320) modalW = 320;
    lv_coord_t contentW = (lv_coord_t)(modalW - 18);
    if (contentW < 64) contentW = 64;

    const bool lightUi = (s_cfg.uiMode == UI_MODE_LIGHT);
    const lv_color_t modalBg = lightUi ? lv_color_hex(0xEAF1FB) : lv_color_hex(0x0E285B);
    const lv_color_t modalBorder = lightUi ? lv_color_hex(0x6E8FB8) : lv_color_hex(0x5C86C6);
    const lv_color_t titleColor = lightUi ? lv_color_hex(0x16233A) : lv_color_hex(0xD9E8FF);
    const lv_color_t bodyPanelBg = lightUi ? lv_color_hex(0xF5F9FF) : lv_color_hex(0x123266);
    const lv_color_t bodyColor = lightUi ? lv_color_hex(0x13243D) : lv_color_hex(0xFFFFFF);
    const lv_color_t hintColor = lightUi ? lv_color_hex(0x35567E) : lv_color_hex(0xA7C7FF);

    s_cfgActionMsgBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_cfgActionMsgBackdrop, screenW, screenH);
    lv_obj_align(s_cfgActionMsgBackdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_cfgActionMsgBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_cfgActionMsgBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_cfgActionMsgBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_cfgActionMsgBackdrop, LV_OPA_40, 0);
    lv_obj_set_style_border_width(s_cfgActionMsgBackdrop, 0, 0);
    lv_obj_set_style_pad_all(s_cfgActionMsgBackdrop, 0, 0);
    lv_obj_add_event_cb(s_cfgActionMsgBackdrop, onCfgActionMessageBackdropPressed,
                        LV_EVENT_CLICKED, nullptr);

    s_cfgActionMsgModal = lv_obj_create(s_cfgActionMsgBackdrop);
    lv_obj_set_size(s_cfgActionMsgModal, modalW, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(s_cfgActionMsgModal, screenH - 14, 0);
    lv_obj_align(s_cfgActionMsgModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(s_cfgActionMsgModal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_cfgActionMsgModal, modalBg, 0);
    lv_obj_set_style_bg_opa(s_cfgActionMsgModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_cfgActionMsgModal, 1, 0);
    lv_obj_set_style_border_color(s_cfgActionMsgModal, modalBorder, 0);
    lv_obj_set_style_pad_all(s_cfgActionMsgModal, 8, 0);
    lv_obj_set_style_pad_row(s_cfgActionMsgModal, 6, 0);
    lv_obj_set_flex_flow(s_cfgActionMsgModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_cfgActionMsgModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    lv_obj_t *title = lv_label_create(s_cfgActionMsgModal);
    lv_obj_set_width(title, contentW);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(title, titleColor, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(title, (titleText && titleText[0]) ? titleText : TR("Notice"));

    lv_obj_t *bodyPanel = lv_obj_create(s_cfgActionMsgModal);
    lv_obj_set_width(bodyPanel, contentW);
    lv_coord_t bodyMaxH = (lv_coord_t)(screenH / 2);
    if (bodyMaxH < 44) bodyMaxH = 44;
    lv_obj_set_height(bodyPanel, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(bodyPanel, bodyMaxH, 0);
    lv_obj_add_flag(bodyPanel, LV_OBJ_FLAG_SCROLLABLE);
    setupVScroll(bodyPanel);
    lv_obj_set_scrollbar_mode(bodyPanel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(bodyPanel, bodyPanelBg, 0);
    lv_obj_set_style_bg_opa(bodyPanel, LV_OPA_60, 0);
    lv_obj_set_style_border_width(bodyPanel, 1, 0);
    lv_obj_set_style_border_color(bodyPanel, modalBorder, 0);
    lv_obj_set_style_pad_left(bodyPanel, 6, 0);
    lv_obj_set_style_pad_right(bodyPanel, 6, 0);
    lv_obj_set_style_pad_top(bodyPanel, 4, 0);
    lv_obj_set_style_pad_bottom(bodyPanel, 4, 0);

    lv_obj_t *body = lv_label_create(bodyPanel);
    lv_obj_set_width(body, lv_pct(100));
    lv_obj_set_style_text_font(body, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(body, bodyColor, 0);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_label_set_text(body, displayMsg);

#if UI_TOUCH_ONLY_PROFILE
    // No key to name: an X instead of the hint, the title kept clear of it.
    LV_UNUSED(hintColor);
    lv_obj_set_style_pad_left(title, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_pad_right(title, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_min_height(title, kHeltecCloseXSize, 0);
    appendHeltecCloseX(s_cfgActionMsgModal, [](lv_event_t *) { closeCfgActionMessageModal(); });
#else
    lv_obj_t *hint = lv_label_create(s_cfgActionMsgModal);
    lv_obj_set_width(hint, contentW);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, hintColor, 0);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text_fmt(hint, TR("%s = Close"), modalCloseKeyLabel());
#endif

    lv_obj_move_foreground(s_cfgActionMsgBackdrop);
    s_cfgActionMsgOpenedMs = millis();
}

// ── Text entry ───────────────────────────────────────────────────────────────
// One line of text over Settings. The commit callback checks the text and
// returns false with a reason to keep the box open.
typedef bool (*SetTextCommitFn)(const char *text, char *err, size_t errCap);
static lv_obj_t *s_setTextBackdrop = nullptr;
static lv_obj_t *s_setTextInput = nullptr;
static lv_obj_t *s_setTextStatus = nullptr;
static SetTextCommitFn s_setTextCommit = nullptr;
#if UI_TOUCH_ONLY_PROFILE
static lv_obj_t *s_setTextKeyboard = nullptr;
#endif

static void closeSetTextModal() {
    lvObjDeleteSafe(s_setTextBackdrop);
    s_setTextBackdrop = nullptr;
    s_setTextInput = nullptr;
#if UI_TOUCH_ONLY_PROFILE
    s_setTextKeyboard = nullptr;
#endif
    s_setTextStatus = nullptr;
    s_setTextCommit = nullptr;
}

static void onSetTextBackdropPressed(lv_event_t *e) {
    if (lv_event_get_target_obj(e) == s_setTextBackdrop) closeSetTextModal();
}

static void refreshCfgRows();

static void commitSetTextModal() {
    if (!s_setTextInput || !s_setTextCommit) return;
    const char *text = lv_textarea_get_text(s_setTextInput);
    char err[96] = "";
    SetTextCommitFn fn = s_setTextCommit;
    // The callback may open a notice or another box; it runs with this one
    // still up only so a refusal can say why in it.
    if (!fn(text ? text : "", err, sizeof err)) {
        if (s_setTextStatus) lv_label_set_text(s_setTextStatus, err[0] ? err : TR("Not valid"));
        return;
    }
    if (s_setTextCommit == fn) closeSetTextModal();
    refreshCfgRows();
}

static void openSetTextModal(const char *title, const char *initial, uint32_t maxLen,
                             bool password, const char *placeholder, SetTextCommitFn commit) {
    closeSetTextModal();
    if (!s_rootScreen) return;
    lv_obj_t *modal = chanModalCreate(s_setTextBackdrop, onSetTextBackdropPressed, 300, LV_OPA_50);
    lv_obj_set_flex_align(modal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    s_setTextCommit = commit;

    lv_obj_t *titleLbl = lv_label_create(modal);
    lv_obj_set_width(titleLbl, lv_pct(100));
    lv_obj_set_style_text_font(titleLbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(titleLbl, lv_color_hex(0xD9E8FF), 0);
    lv_obj_set_style_text_align(titleLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(titleLbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(titleLbl, title ? title : "");

    s_setTextInput = lv_textarea_create(modal);
    lv_obj_set_width(s_setTextInput, lv_pct(100));
    lv_obj_set_height(s_setTextInput, 42);
    lv_obj_set_style_text_font(s_setTextInput, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_setTextInput, lv_color_hex(0xE8F1FF), 0);
    lv_obj_set_style_bg_color(s_setTextInput, lv_color_hex(0x102B61), 0);
    lv_obj_set_style_bg_opa(s_setTextInput, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_setTextInput, 1, 0);
    lv_obj_set_style_border_color(s_setTextInput, lv_color_hex(0x4C76BA), 0);
    lv_textarea_set_one_line(s_setTextInput, true);
    lv_textarea_set_max_length(s_setTextInput, maxLen);
    if (password) lv_textarea_set_password_mode(s_setTextInput, true);
    if (placeholder) lv_textarea_set_placeholder_text(s_setTextInput, placeholder);
    lv_textarea_set_text(s_setTextInput, initial ? initial : "");
    showTextareaCursor(s_setTextInput);

    s_setTextStatus = lv_label_create(modal);
    lv_obj_set_width(s_setTextStatus, lv_pct(100));
    lv_obj_set_style_text_font(s_setTextStatus, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_setTextStatus, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(s_setTextStatus, LV_LABEL_LONG_WRAP);
#if UI_TOUCH_ONLY_PROFILE
    // Left empty for a refusal reason; the keyboard's OK and Cancel speak for themselves.
    lv_label_set_text(s_setTextStatus, "");
    // Full screen, on-screen keyboard below: the box is a fixed size, not its
    // content's. With a physical keyboard there is nothing to make room for.
    const int w = lv_disp_get_hor_res(NULL);
    const int h = lv_disp_get_ver_res(NULL);
    lv_obj_set_size(modal, UI_EDGE_TO_EDGE_TEXT_ENTRY ? w : w - 8,
                    keyboardAttached() ? LV_SIZE_CONTENT : textBoxHeight(h));
    if (textBoxIsTight()) lv_obj_set_style_max_height(modal, h, 0);   // past the dialog's own cap
    lv_obj_clear_flag(modal, LV_OBJ_FLAG_SCROLLABLE);
#if UI_EDGE_TO_EDGE_TEXT_ENTRY
    lv_obj_set_style_pad_left(modal, 2, 0);
    lv_obj_set_style_pad_right(modal, 2, 0);
#endif
    s_setTextKeyboard = appendTouchTextEntry(
        modal, s_setTextInput,
        [](lv_event_t *) { commitSetTextModal(); },
        [](lv_event_t *) { closeSetTextModal(); });
#else
    lv_label_set_text_fmt(s_setTextStatus, TR("Enter=OK  %s=Erase/Back"), modalCloseKeyLabel());
#endif
}

static bool handleSetTextKey(int k) {
    if (!s_setTextBackdrop) return false;
    if (k == KEY_ENTER) {
        commitSetTextModal();
    } else if (isBackspaceKey(k)) {
        if (s_setTextInput && k == KEY_BACKSPACE) {
            // Backspace on an empty field backs out.
            const char *cur = lv_textarea_get_text(s_setTextInput);
            if (!cur || !cur[0]) closeSetTextModal();
            else                 lv_textarea_delete_char(s_setTextInput);
        } else {
            closeSetTextModal();
        }
    } else if (isModalCloseKey(k)) {
        closeSetTextModal();
    } else if (k == KEY_PREV_CHAN && s_setTextInput) {
        lv_textarea_cursor_left(s_setTextInput);
    } else if (k == KEY_NEXT_CHAN && s_setTextInput) {
        lv_textarea_cursor_right(s_setTextInput);
    } else if (k >= 0x20 && k < 0x7F && s_setTextInput) {
        char one[2] = {(char)k, '\0'};
        lv_textarea_add_text(s_setTextInput, one);
    }
    return true;
}

// ── Rows ─────────────────────────────────────────────────────────────────────
enum SetRowId : int8_t {
    SET_HEADER = -1,
    SET_NAME = 0,
    SET_PRESET,
    SET_FREQ,
    SET_BW,
    SET_SF,
    SET_CR,
    SET_TX,
    SET_LORA_MODULE,
    SET_HIGH_POWER,
    SET_ANTENNA,
    SET_ADVERT,
    SET_CHANNELS,
    SET_WIFI,
    SET_WIFI_NET,
    SET_WEBCFG,
    SET_BLE,
    SET_BLE_PIN,
    SET_USB_COMP,
    SET_GPS,
    SET_SHARE,
    SET_THEME,
    SET_BRIGHT,
    SET_SCREEN_TO,
    SET_CLOCK,
    SET_TZ,
    SET_UNITS,
    SET_TEXT_SIZE,
    SET_OTA_CHECK,
    SET_OTA_CHANNEL,
    SET_OTA_BOOT,
    SET_EXPORT,
    SET_IMPORT,
    SET_FACTORY,
    SET_HELP,
    SET_WIFI_IP,      // display only: the station's address
    SET_MAN_POS,
    SET_AA_MODE,
    SET_AA_TYPES,
    SET_AA_OVERWRITE,
    SET_AA_HOPS,
    SET_HEARD,
    SET_TM_BASE,
    SET_TM_LOC,
    SET_TM_ENV,
    SET_AIRTIME,
    SET_RX_DELAY,
    SET_ACKS,
    SET_RX_BOOST,
    SET_REPEAT,
    SET_PATH_HASH,
    SET_SCOPE,
    SET_ALERT_MUTE,
    SET_STARTUP_SOUND,
    SET_ALERT_SOUND,
    SET_VOLUME,
    SET_VIBRATION,
    SET_KB_BLINK,
    SET_KB_LEVEL,
    SET_KB_TIMEOUT,
    SET_BLINK_TIMEOUT,
    SET_ABOUT,
    SET_NAV_BAR,
    SET_NAV_ALIGN,
    SET_CHAN_PANEL,
    SET_GLOBAL,
    SET_CHAT_STYLE,
    SET_ORIENT,
};

static void openAboutModal();
static void cfgOpenSection(int sec);
static void cfgShowGrid();
static void buildCfgBody();

struct SetRowSpec {
    SetRowId id;
    const char *label;   // English key; translated where it is drawn
    const char *icon;    // headers only: the section's button on the grid
};

static const SetRowSpec kSetRows[] = {
    {SET_HEADER,      TR_NOOP("Radio & Identity"), LV_SYMBOL_HOME},
    {SET_NAME,        TR_NOOP("Node name")},
    {SET_PRESET,      TR_NOOP("Preset")},
    {SET_FREQ,        TR_NOOP("Frequency")},
    {SET_BW,          TR_NOOP("Bandwidth")},
    {SET_SF,          TR_NOOP("Spreading factor")},
    {SET_CR,          TR_NOOP("Coding rate")},
    {SET_TX,          TR_NOOP("TX power")},
#if defined(DEVICE_MESH_DECK)
    {SET_LORA_MODULE, TR_NOOP("LoRa module")},
    {SET_HIGH_POWER,  TR_NOOP("High power")},
#endif
#if defined(DEVICE_TDISPLAY_P4)
    {SET_ANTENNA,     TR_NOOP("Antenna")},
#endif
    {SET_ADVERT,      TR_NOOP("Send advert")},
    // Its button opens the channel list itself (cfgOpenSection()).
    {SET_HEADER,      TR_NOOP("Channels"), "#"},
    {SET_CHANNELS,    TR_NOOP("Channels")},
    {SET_HEADER,      TR_NOOP("Connections"), LV_SYMBOL_WIFI},
    {SET_WIFI,        TR_NOOP("Wi-Fi")},
    {SET_WIFI_NET,    TR_NOOP("Wi-Fi network")},
    {SET_WIFI_IP,     TR_NOOP("IP address")},
    {SET_GLOBAL,      TR_NOOP("Global channel")},
    {SET_WEBCFG,      TR_NOOP("Web config")},
    {SET_HEADER,      TR_NOOP("Companion"), LV_SYMBOL_BLUETOOTH},
    {SET_BLE,         TR_NOOP("Bluetooth")},
    {SET_BLE_PIN,     TR_NOOP("Bluetooth PIN")},
    {SET_USB_COMP,    TR_NOOP("USB companion")},
    {SET_HEADER,      TR_NOOP("Location"), LV_SYMBOL_GPS},
    {SET_GPS,         TR_NOOP("GPS")},
    {SET_SHARE,       TR_NOOP("Share location")},
    {SET_MAN_POS,     TR_NOOP("Manual position")},
    {SET_HEADER,      TR_NOOP("Contacts"), LV_SYMBOL_LIST},
    {SET_AA_MODE,     TR_NOOP("Auto-add")},
    {SET_AA_TYPES,    TR_NOOP("Auto-add types")},
    {SET_AA_OVERWRITE,TR_NOOP("Overwrite oldest")},
    {SET_AA_HOPS,     TR_NOOP("Auto-add max hops")},
    {SET_HEARD,       TR_NOOP("Heard nodes")},
    {SET_HEADER,      TR_NOOP("Telemetry"), LV_SYMBOL_BATTERY_FULL},
    {SET_TM_BASE,     TR_NOOP("Battery")},
    {SET_TM_LOC,      TR_NOOP("Location")},
    {SET_TM_ENV,      TR_NOOP("Environment")},
    {SET_HEADER,      TR_NOOP("MeshCore advanced"), LV_SYMBOL_LOOP},
    {SET_AIRTIME,     TR_NOOP("Airtime factor")},
    {SET_RX_DELAY,    TR_NOOP("RX delay base")},
    {SET_ACKS,        TR_NOOP("Extra ACKs")},
    {SET_RX_BOOST,    TR_NOOP("RX boosted gain")},
    {SET_REPEAT,      TR_NOOP("Client repeat")},
    {SET_PATH_HASH,   TR_NOOP("Path hash size")},
    {SET_SCOPE,       TR_NOOP("Flood scope")},
    {SET_HEADER,      TR_NOOP("Display"), LV_SYMBOL_IMAGE},
#if HAS_UI_THEMES
    {SET_THEME,       TR_NOOP("Theme")},
#endif
#if HAS_RUNTIME_ORIENTATION
    {SET_ORIENT,      TR_NOOP("Screen orientation")},
#endif
    {SET_BRIGHT,      TR_NOOP("Brightness")},
    {SET_SCREEN_TO,   TR_NOOP("Screen timeout")},
    {SET_CLOCK,       TR_NOOP("Clock")},
#if !HAS_SYSTEM_SETTINGS   // the system's zone
    {SET_TZ,          TR_NOOP("Time zone")},
#endif
    {SET_UNITS,       TR_NOOP("Units")},
    {SET_TEXT_SIZE,   TR_NOOP("Text size")},
    {SET_CHAT_STYLE,  TR_NOOP("Chat style")},
#if HAS_NAV_BAR_TOGGLE
    {SET_NAV_BAR,     TR_NOOP("Nav bar")},
#endif
#if HAS_NAV_ALIGN_SETTING
    {SET_NAV_ALIGN,   TR_NOOP("Nav alignment")},
#endif
#if HAS_CHANNEL_PANEL_LOCK
    {SET_CHAN_PANEL,  TR_NOOP("Channel panel")},
#endif
    // The T-Deck Pro has no speaker, only the keyboard blink.
#if HAS_AUDIO_ALERTS || HAS_KB_BLINK
    {SET_HEADER,      TR_NOOP("Sound & Alerts"), LV_SYMBOL_BELL},
#endif
#if HAS_AUDIO_ALERTS
    {SET_ALERT_MUTE,  TR_NOOP("Mute alerts")},
    {SET_ALERT_SOUND, TR_NOOP("Alert sound")},
    {SET_STARTUP_SOUND, TR_NOOP("Startup sound")},
#if HAS_VOLUME_CONTROL
    {SET_VOLUME,      TR_NOOP("Volume")},
#endif
#if HAS_HAPTIC
    {SET_VIBRATION,   TR_NOOP("Vibration")},
#endif
#endif
#if HAS_KB_BLINK
    {SET_KB_BLINK,    TR_NOOP("Keyboard blink")},
    {SET_BLINK_TIMEOUT, TR_NOOP("Blink timeout")},
#endif
#if HAS_KB_LIGHT_TIMEOUT
    {SET_HEADER,      TR_NOOP("Keyboard"), LV_SYMBOL_KEYBOARD},
#if HAS_KB_BACKLIGHT_LEVEL
    {SET_KB_LEVEL,    TR_NOOP("Brightness")},
#endif
    {SET_KB_TIMEOUT,  TR_NOOP("Light timeout")},
#endif
    {SET_HEADER,      TR_NOOP("Firmware Update"), LV_SYMBOL_DOWNLOAD},
    {SET_OTA_CHECK,   TR_NOOP("Check for updates")},
    {SET_OTA_CHANNEL, TR_NOOP("Release channel")},
    {SET_OTA_BOOT,    TR_NOOP("Check on boot")},
    {SET_HEADER,      TR_NOOP("Data & Reset"), LV_SYMBOL_TRASH},
    {SET_EXPORT,      TR_NOOP("Export settings")},
    {SET_IMPORT,      TR_NOOP("Import settings")},
    {SET_FACTORY,     TR_NOOP("Factory reset")},
    {SET_HEADER,      TR_NOOP("Help"), "?"},
    {SET_HELP,        TR_NOOP("Keys and symbols")},
    {SET_ABOUT,       TR_NOOP("About")},
};
static constexpr int kSetRowCount = (int)(sizeof(kSetRows) / sizeof(kSetRows[0]));

// Whether a row applies to the hardware fitted. Only the Mesh Deck varies: its
// LoRa Pager brings the sound, vibration and amplifier rows. A section with no
// row left is not offered either (setSectionHeader()).
static bool setRowShown(SetRowId id) {
    switch (id) {
#if defined(DEVICE_MESH_DECK)
        case SET_LORA_MODULE: return meshDeckPagerPresent();
        case SET_HIGH_POWER:  return meshDeckPagerPresent() && the_mesh.pager1w();
#endif
        case SET_ALERT_MUTE: case SET_ALERT_SOUND: case SET_STARTUP_SOUND: case SET_VOLUME:
            return boardAudioPresent();
        case SET_VIBRATION:   return boardHapticPresent();
        // The T-Display P4's keyboard is an attachment.
        case SET_KB_LEVEL: case SET_KB_TIMEOUT: return keyboardAttached();
#if HAS_SYSTEM_SETTINGS
        // The system's: set there, followed here (config.h). Updates come from
        // its app store. The phone link has no transport on it.
        case SET_WIFI: case SET_WIFI_NET: case SET_WIFI_IP: case SET_GPS:
        case SET_BRIGHT: case SET_SCREEN_TO:
        case SET_OTA_CHECK: case SET_OTA_CHANNEL: case SET_OTA_BOOT:
        case SET_BLE: case SET_BLE_PIN: case SET_USB_COMP:
            return false;
#endif
        default:              return true;
    }
}

static lv_obj_t *s_setRowObj[kSetRowCount] = {};
static lv_obj_t *s_setRowValue[kSetRowCount] = {};
static uint32_t s_setRefreshMs = 0;
// Runtime only, and off at each export: a file with the key in it is
// something to ask for each time, not a standing choice.
static bool s_setExportKey = false;
static constexpr const char *kSetExportDir = "/camillia";
static constexpr const char *kSetExportPath = "/camillia/mc-config.yaml";

static const char *onOff(bool on) { return on ? TR("On") : TR("Off"); }

static int setThemePresetIndex() {
    for (int i = 0; i < kUiThemePresetCount; i++) {
        if (kUiThemePresets[i].theme == s_cfg.uiTheme
            && (kUiThemePresets[i].mode == s_cfg.uiMode
                || kUiThemePresets[i].theme == UI_THEME_CAMELLIA_BLACK)) {
            return i;
        }
    }
    return -1;
}

// ── MeshCore options ─────────────────────────────────────────────────────────
static const char *setTelemModeLabel(uint8_t m) {
    switch (m) {
        case MC_TELEM_FLAGS: return TR("Per contact");
        case MC_TELEM_ALL:   return TR("Everyone");
        default:             return TR("Deny");
    }
}

static void setAutoAddTypesText(uint8_t cfg, char *out, size_t cap) {
    static const struct { uint8_t bit; const char *name; } kTypes[] = {
        {MC_AUTOADD_CHAT, TR_NOOP("Chat")}, {MC_AUTOADD_REPEATER, TR_NOOP("Repeater")},
        {MC_AUTOADD_ROOM, TR_NOOP("Room")}, {MC_AUTOADD_SENSOR, TR_NOOP("Sensor")},
    };
    out[0] = '\0';
    size_t len = 0;
    for (const auto &t : kTypes) {
        if (!(cfg & t.bit) || len >= cap) continue;
        len += snprintf(out + len, cap - len, "%s%s", len ? ", " : "", TR(t.name));
    }
    if (!out[0]) snprintf(out, cap, "%s", TR("None"));
}

static void setOptsValueText(SetRowId id, char *out, size_t cap) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    switch (id) {
        case SET_MAN_POS:
            if (o.manual_lat == 0 && o.manual_lon == 0) snprintf(out, cap, "%s", TR("Not set"));
            else snprintf(out, cap, "%.5f, %.5f", o.manual_lat / 1e6, o.manual_lon / 1e6);
            break;
        case SET_AA_MODE:
            snprintf(out, cap, "%s", o.manual_add ? TR("Selected types") : TR("All"));
            break;
        case SET_AA_TYPES:
            if (!o.manual_add) snprintf(out, cap, "%s", TR("All"));
            else setAutoAddTypesText(o.autoadd_config, out, cap);
            break;
        case SET_AA_OVERWRITE:
            snprintf(out, cap, "%s", onOff(o.autoadd_config & MC_AUTOADD_OVERWRITE));
            break;
        case SET_AA_HOPS:
            if (o.autoadd_max_hops == 0) snprintf(out, cap, "%s", TR("No limit"));
            else if (o.autoadd_max_hops == 1) snprintf(out, cap, "%s", TR("Direct only"));
            else snprintf(out, cap, TR("Up to %u hops"), (unsigned)(o.autoadd_max_hops - 1));
            break;
        case SET_HEARD:
            snprintf(out, cap, "%d", the_mesh.heardCount());
            break;
        case SET_TM_BASE: snprintf(out, cap, "%s", setTelemModeLabel(o.telem_base)); break;
        case SET_TM_LOC:  snprintf(out, cap, "%s", setTelemModeLabel(o.telem_loc)); break;
        case SET_TM_ENV:  snprintf(out, cap, "%s", setTelemModeLabel(o.telem_env)); break;
        case SET_AIRTIME: snprintf(out, cap, "%.1f", (double)o.airtime_factor); break;
        case SET_RX_DELAY:
            if (o.rx_delay_base <= 0.0f) snprintf(out, cap, "%s", TR("Off"));
            else snprintf(out, cap, "%.1f", (double)o.rx_delay_base);
            break;
        case SET_ACKS:    snprintf(out, cap, "%u", (unsigned)o.multi_acks); break;
        case SET_RX_BOOST: snprintf(out, cap, "%s", onOff(o.rx_boost)); break;
        case SET_REPEAT:  snprintf(out, cap, "%s", onOff(o.client_repeat)); break;
        case SET_PATH_HASH:
            snprintf(out, cap, TR("%u byte(s)"), (unsigned)(o.path_hash_mode + 1));
            break;
        case SET_SCOPE:
            snprintf(out, cap, "%s", o.scope_name[0] ? o.scope_name : TR("None"));
            break;
        default:
            break;
    }
}

#if HAS_HAPTIC
static const char *setVibrationName(uint8_t style) {
    static const char *const kNames[HAPTIC_CFG_COUNT] = {
        TR_NOOP("Off"), TR_NOOP("Pulse"), TR_NOOP("Gentle"), TR_NOOP("Long"), TR_NOOP("Heartbeat")};
    return TR(kNames[style < HAPTIC_CFG_COUNT ? style : HAPTIC_CFG_PULSE]);
}
#endif

static void setRowValueText(SetRowId id, char *out, size_t cap) {
    out[0] = '\0';
    McRadioParams rp;
    switch (id) {
        case SET_NAME:
            the_mesh.nodeName(out, cap);
            break;
        case SET_PRESET: {
            the_mesh.radioParams(rp);
            const int p = mcRadioPresetMatch(rp);
            snprintf(out, cap, "%s", p >= 0 ? kMcRadioPresets[p].label : TR("Custom"));
            break;
        }
        case SET_FREQ:
            the_mesh.radioParams(rp);
            snprintf(out, cap, "%.3f MHz", (double)rp.freq);
            break;
        case SET_BW:
            the_mesh.radioParams(rp);
            snprintf(out, cap, "%g kHz", (double)rp.bw);
            break;
        case SET_SF:
            the_mesh.radioParams(rp);
            snprintf(out, cap, "SF%u", (unsigned)rp.sf);
            break;
        case SET_CR:
            the_mesh.radioParams(rp);
            snprintf(out, cap, "4/%u", (unsigned)rp.cr);
            break;
        case SET_TX:
            the_mesh.radioParams(rp);
            snprintf(out, cap, "%d dBm", (int)rp.tx_power + the_mesh.txStage().gain_db);
            break;
        case SET_LORA_MODULE:
            snprintf(out, cap, "%s", the_mesh.pager1w() ? "LoRa Pager 1W" : "LoRa Pager");
            break;
        case SET_HIGH_POWER:
            snprintf(out, cap, "%s", onOff(the_mesh.pagerHighPower()));
            break;
        case SET_ANTENNA:
            snprintf(out, cap, "%s", the_mesh.externalAntenna() ? TR("External") : TR("Internal"));
            break;
        case SET_WIFI:
            snprintf(out, cap, "%s", onOff(s_cfg.wifiEnabled));
            break;
        case SET_WIFI_NET:
            if (wifiForceApMode()) {
                snprintf(out, cap, "%s", TR("Hotspot"));
            } else if (wifiActiveSsid()[0]) {
                snprintf(out, cap, "%s%s", wifiActiveSsid(),
                         WiFi.status() == WL_CONNECTED ? " " LV_SYMBOL_OK : "");
            } else {
                snprintf(out, cap, "%s", TR("None"));
            }
            break;
        case SET_WIFI_IP:
            if (WiFi.status() == WL_CONNECTED) {
                snprintf(out, cap, "%s", WiFi.localIP().toString().c_str());
            } else if (s_cfg.wifiEnabled && wifiHasActiveCreds() && !s_powerWifiHold) {
                snprintf(out, cap, "%s", TR("Connecting..."));
            } else {
                snprintf(out, cap, "-");
            }
            break;
        case SET_WEBCFG:
            if (!webCfgRunning()) snprintf(out, cap, "%s", TR("Off"));
            else snprintf(out, cap, "%s", TR("On"));
            break;
        case SET_BLE:
            snprintf(out, cap, "%s%s", onOff(mcCompanionBleOn()),
                     mcCompanionBleConnected() ? " " LV_SYMBOL_OK : "");
            break;
        case SET_BLE_PIN:
            snprintf(out, cap, "%06lu", (unsigned long)mcCompanionPin());
            break;
        case SET_USB_COMP:
            snprintf(out, cap, "%s%s", onOff(mcCompanionUsbOn()),
                     mcCompanionUsbConnected() ? " " LV_SYMBOL_OK : "");
            break;
        case SET_GPS:
            snprintf(out, cap, "%s", onOff(the_mesh.gpsEnabled()));
            break;
        case SET_GLOBAL:
            snprintf(out, cap, "%s%s", onOff(the_mesh.globalEnabled()),
                     gcConnected() ? " " LV_SYMBOL_OK : "");
            break;
        case SET_SHARE:
            snprintf(out, cap, "%s", onOff(the_mesh.shareLocation()));
            break;
        case SET_THEME: {
            const int t = setThemePresetIndex();
            snprintf(out, cap, "%s", t >= 0 ? kUiThemePresets[t].name : TR("Custom"));
            break;
        }
#if HAS_RUNTIME_ORIENTATION
        case SET_ORIENT:
            snprintf(out, cap, "%s", uiOrientName(s_cfg.uiOrientation));
            break;
#endif
        case SET_BRIGHT:
            snprintf(out, cap, "%u%%", (unsigned)s_cfg.brightness);
            break;
        case SET_SCREEN_TO:
            if (s_cfg.screenOnSecs == 0) snprintf(out, cap, "%s", TR("Never"));
            else cfgScreenTimeoutLabel(s_cfg.screenOnSecs, out, cap);
            break;
        case SET_CLOCK:
            snprintf(out, cap, "%s",
                     s_cfg.clockFormat == CLOCK_FORMAT_12H ? TR("12-hour") : TR("24-hour"));
            break;
        case SET_TZ: {
            const int i = tzOptionIndex(s_cfg.tzDef);
            snprintf(out, cap, "%s", i >= 0 ? kTzOptions[i].label : TR("Custom"));
            break;
        }
        case SET_UNITS:
            snprintf(out, cap, "%s", s_cfg.displayUnits ? TR("Imperial") : TR("Metric"));
            break;
        case SET_CHAT_STYLE:
            snprintf(out, cap, "%s", chatStyleName(s_cfg.chatStyle));
            break;
        case SET_TEXT_SIZE:
            snprintf(out, cap, "%s", fontSizeName(s_cfg.fontSize));
            break;
        case SET_NAV_BAR:
            snprintf(out, cap, "%s", onOff(s_cfg.navBarEnabled));
            break;
        case SET_CHAN_PANEL:
            snprintf(out, cap, "%s", cfgChannelPanelLocked(s_cfg) ? TR("Locked") : TR("Unlocked"));
            break;
        case SET_NAV_ALIGN:
            snprintf(out, cap, "%s", navAlignName(cfgNavAlign(s_cfg)));
            break;
        case SET_ALERT_MUTE:
            snprintf(out, cap, "%s", onOff(cfgAlertMuted(s_cfg.msgAlertSound)));
            break;
        case SET_STARTUP_SOUND:
            snprintf(out, cap, "%s", onOff(s_cfg.splashMelodyEnabled));
            break;
        case SET_ALERT_SOUND:
            snprintf(out, cap, "%s", msgAlertSoundName(cfgAlertStyle(s_cfg.msgAlertSound)));
            break;
        case SET_VOLUME:
            snprintf(out, cap, "%u%%", (unsigned)s_cfg.volumePct);
            break;
#if HAS_HAPTIC
        case SET_VIBRATION:
            snprintf(out, cap, "%s", setVibrationName(cfgHapticStyle(s_cfg)));
            break;
#endif
        case SET_KB_BLINK:
            snprintf(out, cap, "%s", onOff(s_cfg.kbBlinkEnabled));
            break;
        case SET_KB_LEVEL:
            snprintf(out, cap, "%s", TR(kbBacklightLevelName(s_cfg.kbBacklightLevel)));
            break;
        case SET_KB_TIMEOUT:
            snprintf(out, cap, "%s", TR(kbLightTimeoutName(s_cfg.kbLightTimeoutS)));
            break;
        case SET_BLINK_TIMEOUT:
            snprintf(out, cap, "%s", TR(notifyLightTimeoutName(s_cfg.notifyLightTimeoutS)));
            break;
        case SET_OTA_CHECK:
            snprintf(out, cap, "%s", s_otaCheckRowNote[0] ? s_otaCheckRowNote : APP_VERSION);
            break;
        case SET_OTA_CHANNEL: {
            const uint8_t c = otaCurrentChannel();
            if (c == OTA_CHANNEL_AUTO) {
                snprintf(out, cap, "%s (%s)", TR("Auto"),
                         otaResolveChannel(c) == OTA_CHANNEL_ALPHA ? TR("Alpha") : TR("Stable"));
            } else {
                snprintf(out, cap, "%s", c == OTA_CHANNEL_ALPHA ? TR("Alpha") : TR("Stable"));
            }
            break;
        }
        case SET_OTA_BOOT:
            snprintf(out, cap, "%s", onOff(otaBootCheckEnabled()));
            break;
        case SET_MAN_POS: case SET_AA_MODE: case SET_AA_TYPES: case SET_AA_OVERWRITE:
        case SET_AA_HOPS: case SET_HEARD: case SET_TM_BASE: case SET_TM_LOC: case SET_TM_ENV:
        case SET_AIRTIME: case SET_RX_DELAY: case SET_ACKS: case SET_RX_BOOST: case SET_REPEAT:
        case SET_PATH_HASH: case SET_SCOPE:
            setOptsValueText(id, out, cap);
            break;
        case SET_EXPORT:
        case SET_IMPORT:
            snprintf(out, cap, "%s", kSetExportPath);
            break;
        case SET_ABOUT:
            snprintf(out, cap, "%s", APP_VERSION);
            break;
        default:
            break;
    }
}

static void refreshCfgRows() {
    if (!s_cfgModal) return;
    char buf[64];
    for (int i = 0; i < kSetRowCount; i++) {
        if (!s_setRowValue[i]) continue;
        setRowValueText(kSetRows[i].id, buf, sizeof buf);
        const char *cur = lv_label_get_text(s_setRowValue[i]);
        if (!cur || strcmp(cur, buf) != 0) lv_label_set_text(s_setRowValue[i], buf);
    }
}

static void refreshCfgSelection() {
    if (!s_cfgModal) return;
    for (int i = 0; i < kSetRowCount; i++) {
        if (s_setRowObj[i]) paintPickerRow(s_setRowObj[i], i == s_cfgSelection);
    }
    if (s_cfgSelection >= 0 && s_cfgSelection < kSetRowCount && s_setRowObj[s_cfgSelection]) {
        lv_obj_scroll_to_view(s_setRowObj[s_cfgSelection], LV_ANIM_OFF);
    }
}

// The next row of the open section from `from` in direction dir (+1/-1), or
// from at either end.
static int setStepSelection(int from, int dir) {
    for (int i = from + dir; i >= 0 && i < kSetRowCount; i += dir) {
        if (kSetRows[i].id == SET_HEADER) return from;
        if (setRowShown(kSetRows[i].id)) return i;
    }
    return from;
}

static int setSectionHeader(int sec);

// Puts a selection that is not a row of the open section on its first one.
static void setNormaliseSelection() {
    if (s_cfgSelection < 0 || s_cfgSelection >= kSetRowCount || !s_setRowObj[s_cfgSelection]) {
        // Its first row may not be shown here (setRowShown()).
        s_cfgSelection = setStepSelection(setSectionHeader(s_cfgSection), 1);
    }
}

// ── Radio editors ────────────────────────────────────────────────────────────
static void setApplyRadio(const McRadioParams &rp) {
    if (!the_mesh.setRadio(rp)) {
        openCfgActionMessageModal(TR("Radio setting not accepted."), TR("Radio"));
    }
    refreshCfgRows();
}

static void onPresetPicked(int idx) {
    if (idx < 0 || idx >= kMcRadioPresetCount) return;
    McRadioParams rp;
    the_mesh.radioParams(rp);
    mcRadioApplyPreset(idx, rp);
    setApplyRadio(rp);
}

static void openPresetMenu() {
    static const char *labels[kPickMenuMaxRows];
    const int n = min(kMcRadioPresetCount, kPickMenuMaxRows);
    for (int i = 0; i < n; i++) labels[i] = kMcRadioPresets[i].label;
    McRadioParams rp;
    the_mesh.radioParams(rp);
    const int cur = mcRadioPresetMatch(rp);
    openPickMenu(TR("Radio preset"), labels, n, "", onPresetPicked, cur >= 0 ? cur : 0);
}

static void onBwPicked(int idx) {
    if (idx < 0 || idx >= kMcRadioBandwidthCount) return;
    McRadioParams rp;
    the_mesh.radioParams(rp);
    rp.bw = kMcRadioBandwidths[idx];
    setApplyRadio(rp);
}

static void openBwMenu() {
    static char text[kPickMenuMaxRows][12];
    static const char *labels[kPickMenuMaxRows];
    const int n = min(kMcRadioBandwidthCount, kPickMenuMaxRows);
    for (int i = 0; i < n; i++) {
        snprintf(text[i], sizeof text[i], "%g kHz", (double)kMcRadioBandwidths[i]);
        labels[i] = text[i];
    }
    McRadioParams rp;
    the_mesh.radioParams(rp);
    const int cur = mcRadioBwIndex(rp.bw);
    openPickMenu(TR("Bandwidth"), labels, n, "", onBwPicked, cur >= 0 ? cur : 0);
}

static void onSfPicked(int idx) {
    McRadioParams rp;
    the_mesh.radioParams(rp);
    rp.sf = (uint8_t)(kMcSfMin + idx);
    setApplyRadio(rp);
}

static void openSfMenu() {
    static char text[kMcSfMax - kMcSfMin + 1][6];
    static const char *labels[kMcSfMax - kMcSfMin + 1];
    const int n = kMcSfMax - kMcSfMin + 1;
    for (int i = 0; i < n; i++) {
        snprintf(text[i], sizeof text[i], "SF%d", kMcSfMin + i);
        labels[i] = text[i];
    }
    McRadioParams rp;
    the_mesh.radioParams(rp);
    openPickMenu(TR("Spreading factor"), labels, n, "", onSfPicked, (int)rp.sf - kMcSfMin);
}

static void onCrPicked(int idx) {
    McRadioParams rp;
    the_mesh.radioParams(rp);
    rp.cr = (uint8_t)(kMcCrMin + idx);
    setApplyRadio(rp);
}

static void openCrMenu() {
    static const char *labels[] = {"4/5", "4/6", "4/7", "4/8"};
    McRadioParams rp;
    the_mesh.radioParams(rp);
    openPickMenu(TR("Coding rate"), labels, 4, "", onCrPicked, (int)rp.cr - kMcCrMin);
}

static bool commitNodeName(const char *text, char *err, size_t errCap) {
    if (!the_mesh.setNodeName(text)) {
        snprintf(err, errCap, "%s", TR("1 to 31 bytes, not blank"));
        return false;
    }
    return true;
}

static bool commitFreq(const char *text, char *err, size_t errCap) {
    char *end = nullptr;
    const double f = strtod(text, &end);
    McRadioParams rp;
    the_mesh.radioParams(rp);
    rp.freq = (float)f;
    if (!end || end == text || *end != '\0' || !mcRadioValid(rp)) {
        snprintf(err, errCap, TR("MHz, %.0f to %.0f"), (double)kMcFreqMin, (double)kMcFreqMax);
        return false;
    }
    setApplyRadio(rp);
    return true;
}

static bool commitTx(const char *text, char *err, size_t errCap) {
    char *end = nullptr;
    const long v = strtol(text, &end, 10);
    // Typed and shown as output power; stored as the chip's.
    const McTxStage st = the_mesh.txStage();
    const int lo = kMcTxPowerMin + st.gain_db, hi = st.chip_max + st.gain_db;
    if (!end || end == text || *end != '\0' || v < lo || v > hi) {
        snprintf(err, errCap, TR("dBm, %d to %d"), lo, hi);
        return false;
    }
    McRadioParams rp;
    the_mesh.radioParams(rp);
    rp.tx_power = (int8_t)(v - st.gain_db);
    setApplyRadio(rp);
    return true;
}

#if defined(DEVICE_MESH_DECK)
// The stored chip power stays put, so the TX power row moves by the amplifier's
// gain. High power is a row only for the 1W, so the list is rebuilt; deferred,
// because that deletes the row this runs on.
static void setTogglePagerModule() {
    the_mesh.setPager(!the_mesh.pager1w(), the_mesh.pagerHighPower());
    lv_async_call([](void *) { if (s_cfgModal && !cfgGridShown()) buildCfgBody(); }, nullptr);
}

static void setTogglePagerHighPower() {
    the_mesh.setPager(the_mesh.pager1w(), !the_mesh.pagerHighPower());
}
#endif

#if defined(DEVICE_TDISPLAY_P4)
// ── Antenna ──────────────────────────────────────────────────────────────────
// The on-board antenna or the external socket (from camillia-mt). Going to
// external asks first; coming back never does.
static void setApplyAntenna(bool external) {
    if (!the_mesh.setExternalAntenna(external)) {
        openCfgActionMessageModal(TR("The antenna could not be switched."), TR("Antenna"));
    }
    refreshCfgRows();
}

static void onAntennaConfirmed(int idx) {
    if (idx == 0) setApplyAntenna(true);
}

static void openAntennaAttachedMenu(void (*onPicked)(int)) {
    static const char *labels[2];
    labels[0] = TR("Yes, the antenna is attached");
    labels[1] = TR("No");
    openPickMenu(TR("Switching to external can damage the radio if the antenna is not attached. "
                    "Attach the external antenna first."),
                 labels, 2, "yn", onPicked, 1);
}

static void setToggleAntenna() {
    if (the_mesh.externalAntenna()) setApplyAntenna(false);
    else openAntennaAttachedMenu(onAntennaConfirmed);
}
#endif

// ── Companion ────────────────────────────────────────────────────────────────
static void setToggleBle() {
    if (!s_radioReady) {
        openCfgActionMessageModal(TR("No radio: the phone app has nothing to drive."), TR("Bluetooth"));
        return;
    }
    const bool on = !mcCompanionBleOn();
    if (!mcCompanionSetBle(on)) {
        openCfgActionMessageModal(TR("Not enough free memory to start Bluetooth. Turn Wi-Fi off "
                                     "and try again."),
                                  TR("Bluetooth"));
    }
}

static void setToggleUsbCompanion() {
    if (!s_radioReady) return;
    const bool on = !mcCompanionUsbOn();
    mcCompanionSetUsb(on);
    if (on) {
        openCfgActionMessageModal(TR("The phone app can now connect over USB. The serial console "
                                     "stops taking commands until this is off."),
                                  TR("USB companion"));
    }
}

static bool commitBlePin(const char *text, char *err, size_t errCap) {
    char *end = nullptr;
    const unsigned long v = strtoul(text, &end, 10);
    if (!end || end == text || *end != '\0' || strlen(text) != 6 || v < 100000
        || !mcCompanionSetPin((uint32_t)v)) {
        snprintf(err, errCap, "%s", TR("Six digits, not starting with 0"));
        return false;
    }
    return true;
}

static void onBlePinPicked(int idx) {
    if (idx == 0) {
        char buf[8];
        snprintf(buf, sizeof buf, "%06lu", (unsigned long)mcCompanionPin());
        openSetTextModal(TR("Bluetooth PIN"), buf, 6, false, "123456", commitBlePin);
    } else {
        mcCompanionSetPin(0);
    }
    refreshCfgRows();
}

static void openBlePinMenu() {
    if (!s_radioReady) return;
    static const char *labels[2];
    labels[0] = TR("(C)hange PIN");
    labels[1] = TR("(N)ew random PIN");
    openPickMenu(TR("Bluetooth PIN"), labels, 2, "cn", onBlePinPicked);
}

// Left/right on a radio row: one step, applied at once.
static void setStepRadio(SetRowId id, int dir) {
    McRadioParams rp;
    the_mesh.radioParams(rp);
    if (id == SET_TX) {
        const int v = (int)rp.tx_power + dir;
        if (v < kMcTxPowerMin || v > the_mesh.txStage().chip_max) return;
        rp.tx_power = (int8_t)v;
    } else if (id == SET_SF) {
        const int v = (int)rp.sf + dir;
        if (v < kMcSfMin || v > kMcSfMax) return;
        rp.sf = (uint8_t)v;
    } else if (id == SET_CR) {
        const int v = (int)rp.cr + dir;
        if (v < kMcCrMin || v > kMcCrMax) return;
        rp.cr = (uint8_t)v;
    } else if (id == SET_BW) {
        const int v = mcRadioBwIndex(rp.bw) + dir;
        if (v < 0 || v >= kMcRadioBandwidthCount) return;
        rp.bw = kMcRadioBandwidths[v];
    } else if (id == SET_PRESET) {
        int v = mcRadioPresetMatch(rp);
        v = (v < 0) ? (dir > 0 ? 0 : kMcRadioPresetCount - 1) : v + dir;
        if (v < 0 || v >= kMcRadioPresetCount) return;
        mcRadioApplyPreset(v, rp);
    } else {
        return;
    }
    setApplyRadio(rp);
}

// ── Wi-Fi ────────────────────────────────────────────────────────────────────
static void startWebCfg();

// The station follows s_cfg.wifiEnabled; a web config on its own hotspot keeps
// the radio up whatever the switch says.
static void setWifiEnabled(bool on) {
    if (s_cfg.wifiEnabled != on) {
        s_cfg.wifiEnabled = on;
        markConfigDirty();
    }
    if (on) {
        s_wifiStaKickMs = 0;
        return;
    }
    if (webCfgRunning() && !webCfgApMode()) webCfgStop();
    if (webCfgApMode()) {
        WiFi.disconnect(false);
        WiFi.mode(WIFI_AP);
    } else if (WiFi.getMode() != WIFI_OFF) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
    }
}

// Drops the current association so serviceWifiStation() joins whatever the
// active credentials now say, promptly.
static void wifiRejoin() {
    if (!s_cfg.wifiEnabled) setWifiEnabled(true);
    if (WiFi.getMode() != WIFI_OFF) WiFi.disconnect(false);
    s_wifiStaKickMs = 0;
}

static void wifiClearOverride() {
    s_wifiUsingKnownOverride = false;
    memset(s_wifiSelectedSsid, 0, sizeof(s_wifiSelectedSsid));
    memset(s_wifiSelectedPass, 0, sizeof(s_wifiSelectedPass));
}

// Picks from the known list map to these; anything >= 0 is a known-list slot.
static constexpr int kSetWifiPickScan = -2;
static int s_setWifiPickMap[kPickMenuMaxRows] = {};
static bool s_setWifiScanRetried = false;
static bool s_setWifiScanWasOff = false;
static uint32_t s_setWifiScanStartMs = 0;
static char s_setWifiJoinSsid[33] = "";

static void setWifiJoin(const char *ssid, const char *pass) {
    s_wifiUsingKnownOverride = true;
    utf8util::copyTruncate(s_wifiSelectedSsid, sizeof(s_wifiSelectedSsid), ssid);
    utf8util::copyTruncate(s_wifiSelectedPass, sizeof(s_wifiSelectedPass), pass ? pass : "");
    // Writes "not AP", dropping a saved hotspot choice.
    persistWifiForceAp();
    wifiRejoin();
    char msg[96];
    snprintf(msg, sizeof msg, TR("Joining %s. It is saved once connected."), ssid);
    openCfgActionMessageModal(msg, TR("Wi-Fi"));
}

static bool commitWifiPass(const char *text, char *err, size_t errCap) {
    if (text[0] && strlen(text) < 8) {
        snprintf(err, errCap, "%s", TR("WPA passwords are 8 to 63 characters"));
        return false;
    }
    // text is the box's own buffer, freed when the box closes.
    char pass[64];
    utf8util::copyTruncate(pass, sizeof pass, text);
    closeSetTextModal();
    setWifiJoin(s_setWifiJoinSsid, pass);
    memset(pass, 0, sizeof pass);
    return true;
}

static void onScannedWifiPicked(int idx) {
    if (idx < 0 || idx >= s_cfgScannedWifiCount) return;
    const ScannedWifiEntry &e = s_cfgScannedWifi[idx];
    utf8util::copyTruncate(s_setWifiJoinSsid, sizeof s_setWifiJoinSsid, e.ssid);
    if (!e.secure) {
        setWifiJoin(e.ssid, "");
        return;
    }
    // A remembered network needs no password typed again.
    for (int i = 0; i < min(s_cfgKnownWifiCount, kKnownWifiMaxCount); i++) {
        if (i != 1 && !strcmp(s_cfgKnownWifi[i].ssid, e.ssid) && s_cfgKnownWifi[i].pass[0]) {
            setWifiJoin(e.ssid, s_cfgKnownWifi[i].pass);
            return;
        }
    }
    // Shown in clear: a typo on a small keyboard is otherwise invisible.
    openSetTextModal(e.ssid, "", 63, false, TR("Password"), commitWifiPass);
}

static void startWifiScan() {
    if (s_powerWifiHold) {
        openCfgActionMessageModal(TR("Wi-Fi is off to save the battery."), TR("Wi-Fi"));
        return;
    }
    // A scan needs a station interface, and coming from OFF or AP-only it is
    // not ready the moment the mode changes; an association attempt in flight
    // makes the scan fail outright. Same steps as camillia-mt.
    s_setWifiScanWasOff = (WiFi.getMode() == WIFI_OFF);
    if (s_setWifiScanWasOff) {
        WiFi.mode(WIFI_STA);
        delay(150);
    } else if (WiFi.getMode() == WIFI_AP) {
        WiFi.mode(WIFI_AP_STA);
        delay(150);
    }
    if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false);
    WiFi.scanDelete();
    int rc = WiFi.scanNetworks(/*async=*/true);
    if (rc == WIFI_SCAN_FAILED) {
        Serial.printf("[wifi] scan start returned %d, retrying\n", rc);
        WiFi.scanDelete();
        delay(400);
        rc = WiFi.scanNetworks(/*async=*/true);
    }
    if (rc == WIFI_SCAN_FAILED) {
        Serial.printf("[wifi] scan start failed (%d)\n", rc);
        if (s_setWifiScanWasOff && !s_cfg.wifiEnabled) WiFi.mode(WIFI_OFF);
        openCfgActionMessageModal(TR("Wi-Fi scan failed."), TR("Wi-Fi"));
        return;
    }
    s_setWifiScanRetried = false;
    s_setWifiScanning = true;
    s_setWifiScanStartMs = millis();
    openCfgActionMessageModal(TR("Scanning for networks..."), TR("Wi-Fi"));
}

static void finishWifiScan(int n) {
    s_setWifiScanning = false;
    s_cfgScannedWifiCount = 0;
    for (int i = 0; i < n && s_cfgScannedWifiCount < kScannedWifiMaxCount; i++) {
        const String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;
        bool dup = false;
        for (int j = 0; j < s_cfgScannedWifiCount; j++) {
            if (!strcmp(s_cfgScannedWifi[j].ssid, ssid.c_str())) {
                if (WiFi.RSSI(i) > s_cfgScannedWifi[j].rssi) s_cfgScannedWifi[j].rssi = WiFi.RSSI(i);
                dup = true;
                break;
            }
        }
        if (dup) continue;
        ScannedWifiEntry &e = s_cfgScannedWifi[s_cfgScannedWifiCount++];
        utf8util::copyTruncate(e.ssid, sizeof e.ssid, ssid.c_str());
        e.rssi = WiFi.RSSI(i);
        e.secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
    if (s_setWifiScanWasOff && !s_cfg.wifiEnabled && !webCfgRunning()) WiFi.mode(WIFI_OFF);

    // Strongest first.
    for (int i = 1; i < s_cfgScannedWifiCount; i++) {
        for (int j = i; j > 0 && s_cfgScannedWifi[j].rssi > s_cfgScannedWifi[j - 1].rssi; j--) {
            const ScannedWifiEntry t = s_cfgScannedWifi[j];
            s_cfgScannedWifi[j] = s_cfgScannedWifi[j - 1];
            s_cfgScannedWifi[j - 1] = t;
        }
    }

    closeCfgActionMessageModal();
    if (!s_cfgModal) return;
    if (s_cfgScannedWifiCount == 0) {
        openCfgActionMessageModal(TR("No networks found."), TR("Wi-Fi"));
        return;
    }
    static char text[kScannedWifiMaxCount][48];
    static const char *labels[kScannedWifiMaxCount];
    for (int i = 0; i < s_cfgScannedWifiCount; i++) {
        snprintf(text[i], sizeof text[i], "%s%s  %d", s_cfgScannedWifi[i].ssid,
                 s_cfgScannedWifi[i].secure ? "" : " (open)", (int)s_cfgScannedWifi[i].rssi);
        labels[i] = text[i];
    }
    openPickMenu(TR("Join network"), labels, s_cfgScannedWifiCount, "", onScannedWifiPicked);
}

static void serviceWifiScan(uint32_t now) {
    if (!s_setWifiScanning) return;
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) {
        // `now` is read at the top of the loop pass, so a scan started later in
        // the same pass is "in the future"; unsigned, that wrapped to a timeout.
        if ((int32_t)(now - s_setWifiScanStartMs) < 20000) return;
        WiFi.scanDelete();
        finishWifiScan(0);
        return;
    }
    if (n == WIFI_SCAN_FAILED && !s_setWifiScanRetried) {
        // Usually the driver still settling after a mode change. One retry
        // beats telling the user there are no networks when we never looked.
        Serial.println("[wifi] scan failed, retrying");
        s_setWifiScanRetried = true;
        WiFi.scanDelete();
        if (WiFi.scanNetworks(/*async=*/true) != WIFI_SCAN_FAILED) {
            s_setWifiScanStartMs = now;
            return;
        }
    }
    Serial.printf("[wifi] scan found %d network(s)\n", n);
    finishWifiScan(n < 0 ? 0 : n);
}

static void onWifiNetPicked(int idx) {
    if (idx < 0 || idx >= kPickMenuMaxRows) return;
    const int slot = s_setWifiPickMap[idx];
    if (slot == kSetWifiPickScan) {
        startWifiScan();
        return;
    }
    if (slot < 0 || slot >= s_cfgKnownWifiCount) return;
    if (slot == 1) {
        // The hotspot: the device hosts its own network for web config.
        restoreWifiForceAp();
        persistWifiForceAp();
        if (WiFi.getMode() != WIFI_OFF) WiFi.disconnect(false);
        if (webCfgRunning() && !webCfgApMode()) startWebCfg();
        openCfgActionMessageModal(TR("Web config will run on the device's own hotspot."),
                                  TR("Wi-Fi"));
    } else if (slot == 0) {
        wifiClearOverride();
        persistWifiForceAp();
        wifiRejoin();
    } else {
        char ssid[sizeof(s_cfgKnownWifi[0].ssid)];
        utf8util::copyTruncate(ssid, sizeof ssid, s_cfgKnownWifi[slot].ssid);
        cfgSavedWifiActivate(ssid);
        wifiRejoin();
    }
    refreshCfgRows();
}

static void openWifiNetMenu() {
    populateKnownWifiEntries();
    static char text[kPickMenuMaxRows][48];
    static const char *labels[kPickMenuMaxRows];
    int n = 0;
    int cur = 0;
    for (int i = 0; i < s_cfgKnownWifiCount && n < kPickMenuMaxRows - 1; i++) {
        if (i == 0 && !s_cfgKnownWifi[0].ssid[0]) continue;
        if (i == 1) {
            snprintf(text[n], sizeof text[n], "%s", TR("Device hotspot (web config)"));
            if (wifiForceApMode()) cur = n;
        } else {
            snprintf(text[n], sizeof text[n], "%s", s_cfgKnownWifi[i].ssid);
            if (!wifiForceApMode() && !strcmp(wifiActiveSsid(), s_cfgKnownWifi[i].ssid)) cur = n;
        }
        labels[n] = text[n];
        s_setWifiPickMap[n++] = i;
    }
    snprintf(text[n], sizeof text[n], "%s", TR("Scan for networks..."));
    labels[n] = text[n];
    s_setWifiPickMap[n++] = kSetWifiPickScan;
    openPickMenu(TR("Wi-Fi network"), labels, n, "", onWifiNetPicked, cur);
}

// Called when the station joins and saves a network (03_wifi.inc).
static void refreshCfgWifiPickerModal() { refreshCfgRows(); }

// ── Web config ───────────────────────────────────────────────────────────────
static void applyTextSize(int size);
static void applyChatStyle(int style);
static void webHookDisplayChanged() {
    applyBrightness();
    applyTextSize(s_cfg.fontSize);
    applyChatStyle(s_cfg.chatStyle);
    refreshCfgRows();
}

static void webHookKbLightChanged() {
#if HAS_KB_LIGHT_TIMEOUT
    kbLightApplyResting();
#endif
    refreshCfgRows();
}

static void webHookSetWifi(const char *ssid, const char *pass) {
    char s[sizeof(s_cfg.wifiSsid)];
    char p[sizeof(s_cfg.wifiPass)];
    utf8util::copyTruncate(s, sizeof s, ssid);
    utf8util::copyTruncate(p, sizeof p, pass);
    wifiSetConfiguredNetwork(s, p);
    wifiClearOverride();
    persistWifiForceAp();
    markConfigDirty();
    if (!webCfgApMode()) {
        // The page is served over this link; the reply went out already.
        s_wifiStaKickMs = 0;
        if (WiFi.getMode() != WIFI_OFF) WiFi.disconnect(false);
    }
    refreshCfgRows();
}

static void webHookWifiEnabledChanged() {
    setWifiEnabled(s_cfg.wifiEnabled);
    refreshCfgRows();
}

static void webHookGpsChanged(bool on) {
    gpsSetEnabled(on);
    refreshCfgRows();
}

static bool webHookThemeColors(WebThemeColors *out) {
    if (!out || s_appliedUiTheme == 0xFF) return false;
    out->bg = s_ui.bgMain;
    out->panel = s_ui.panelBg;
    out->panelAlt = s_ui.panelAlt;
    out->panelStrong = s_ui.panelStrong;
    out->divider = s_ui.divider;
    out->dividerHi = s_ui.dividerHi;
    out->inputBg = s_ui.inputBg;
    out->accent = s_ui.accent;
    out->text = s_ui.textMain;
    out->textDim = s_ui.textDim;
    out->onAccent = s_ui.textOnAccent;
    out->good = s_ui.battGood;
    out->warn = s_ui.battWarn;
    out->bad = s_ui.battBad;
    out->isLight = (s_cfg.uiMode == UI_MODE_LIGHT);
    return true;
}

// The web page restarts the device once its answer has gone out. The palette is
// taken now so that answer is drawn in the new colors.
static void webHookThemeChanged() {
    applyUiThemePalette();
    openCfgActionMessageModal(TR("Rebooting..."), TR("Web config"));
}

static int webHookChartSnapshot(int which, float *out, int cap) {
    const ChartHist *h = nullptr;
    switch (which) {
        case WEBCFG_CHART_CHUTIL: h = &s_chUtilHist; break;
        case WEBCFG_CHART_AIRTX:  h = &s_airUtilHist; break;
        case WEBCFG_CHART_SNR:    h = &s_snrHist; break;
        case WEBCFG_CHART_RSSI:   h = &s_rssiHist; break;
        default: return 0;
    }
    if (!out || cap <= 0) return 0;
    const int n = h->count < cap ? h->count : cap;
    const int skip = h->count - n;   // keep the newest
    for (int i = 0; i < n; i++) out[i] = h->v[(h->head + skip + i) % ChartHist::CAP];
    return n;
}

static void showWebCfgInfo() {
    char url[40];
    webCfgUrl(url, sizeof url);
    char msg[224];
    if (webCfgApMode()) {
        snprintf(msg, sizeof msg,
                 TR("Join Wi-Fi \"%s\", then open %s\nAllow the browser here when asked."),
                 webCfgApSsid(), url);
    } else if (url[0]) {
        snprintf(msg, sizeof msg, TR("Open %s\nAllow the browser here when asked."), url);
    } else {
        snprintf(msg, sizeof msg,
                 TR("Waiting for Wi-Fi \"%s\". The address shows here once it joins."),
                 wifiActiveSsid());
    }
    openCfgActionMessageModal(msg, TR("Web config"));
}

// ── Web config approval ──────────────────────────────────────────────────────
// A browser asking to connect gets a pick menu, wherever the user is. Backing
// out of it denies, the same as letting it time out.
static bool s_webApprovalShown = false;

static void onWebApprovalPicked(int idx) {
    s_webApprovalShown = false;
    webCfgDecide(idx == 0 ? WEBCFG_ALLOW : idx == 1 ? WEBCFG_ALWAYS : WEBCFG_DENY);
}

static void webHookApprovalRequested(const char *ip) {
    wakeScreen();
    if (s_lockScreenActive) exitLockScreen();
    static char title[48];
    snprintf(title, sizeof title, TR("%s wants to connect"), ip);
    static const char *labels[3];
    labels[0] = TR("(A)llow");
    labels[1] = TR("Al(w)ays allow");
    labels[2] = TR("(D)eny");
    openPickMenu(title, labels, 3, "awd", onWebApprovalPicked, 2);
    s_webApprovalShown = true;
}

static void webHookApprovalEnded() {
    if (s_webApprovalShown && s_pickMenuOnPick == onWebApprovalPicked) closePickMenu();
    s_webApprovalShown = false;
}

// From loop(), after webCfgLoop().
static void serviceWebApprovalPrompt() {
    if (!s_webApprovalShown || s_pickMenuOnPick == onWebApprovalPicked) return;
    s_webApprovalShown = false;   // closed without a choice, or replaced
    webCfgDecide(WEBCFG_DENY);
}

static uint8_t *captureScreenPng(size_t *lenOut);  // 25_time_touch.inc

static void startWebCfg() {
    if (s_powerWifiHold) {
        openCfgActionMessageModal(TR("Wi-Fi is off to save the battery."), TR("Web config"));
        return;
    }
    WebCfgHooks hooks;
    hooks.displayChanged = webHookDisplayChanged;
    hooks.kbLightChanged = webHookKbLightChanged;
    hooks.setWifi = webHookSetWifi;
    hooks.wifiEnabledChanged = webHookWifiEnabledChanged;
    hooks.gpsChanged = webHookGpsChanged;
    hooks.globalChanged = applyGlobalEnabledChange;
    hooks.approvalRequested = webHookApprovalRequested;
    hooks.approvalEnded = webHookApprovalEnded;
    hooks.themeColors = webHookThemeColors;
    hooks.themeChanged = webHookThemeChanged;
    hooks.chartSnapshot = webHookChartSnapshot;
    hooks.screenshotPng = captureScreenPng;
    webCfgSetHooks(hooks);
    // The station when there is one to join; the device's own hotspot when
    // there is not, or when it was asked for.
    const bool ap = wifiForceApMode() || !s_cfg.wifiEnabled || !wifiHasActiveCreds();
    if (!ap) s_wifiStaKickMs = 0;
    if (!webCfgStart(ap)) {
        openCfgActionMessageModal(TR("Web config could not start."), TR("Web config"));
        return;
    }
    showWebCfgInfo();
}

static void onWebCfgMenuPicked(int idx) {
    if (idx == 0) {
        showWebCfgInfo();
    } else if (idx == 1) {
        webCfgForgetBrowsers();
        openCfgActionMessageModal(TR("Every browser will have to be allowed again."),
                                  TR("Web config"));
    } else if (idx == 2) {
        webCfgStop();
        if (!s_cfg.wifiEnabled && WiFi.getMode() != WIFI_OFF) WiFi.mode(WIFI_OFF);
        else if (s_cfg.wifiEnabled) s_wifiStaKickMs = 0;
        refreshCfgRows();
    }
}

static void activateWebCfgRow() {
    if (!webCfgRunning()) {
        startWebCfg();
        refreshCfgRows();
        return;
    }
    static const char *labels[3];
    labels[0] = TR("(S)how address");
    labels[1] = TR("(F)orget allowed browsers");
    labels[2] = TR("(T)urn off");
    openPickMenu(TR("Web config"), labels, 3, "sft", onWebCfgMenuPicked);
}

// ── Display ──────────────────────────────────────────────────────────────────
// Changing the theme restarts, as on camillia-mt: every screen is built from the
// palette, and starting up is the one path that reads all of it.
static int s_setThemePick = -1;

static void onThemeConfirmed(int idx) {
    UiThemeChoice c;
    if (idx != 0 || !uiThemeChoiceAt(s_setThemePick, c)) return;
    openCfgActionMessageModal(TR("Changing theme - rebooting..."), TR("Theme"));
    uiRefreshNow();   // before the change: no screen is drawn half in each
    s_cfg.uiTheme = c.theme;
    s_cfg.uiMode = c.mode;
    persistConfigToPrefs();   // not debounced: the restart would beat it
    flushPersistentState();
    the_mesh.saveNow();
    gcSaveNow();
    delay(900);
    ESP.restart();
}

static void onThemePicked(int idx) {
    UiThemeChoice c;
    if (!uiThemeChoiceAt(idx, c)) return;
    if (c.theme == s_cfg.uiTheme && c.mode == s_cfg.uiMode) return;
    s_setThemePick = idx;
    static char title[96];
    snprintf(title, sizeof title, TR("Switch to theme %s and reboot?"), c.name);
    static const char *labels[2];
    labels[0] = TR("Switch and reboot");
    labels[1] = TR("Cancel");
    openPickMenu(title, labels, 2, "sc", onThemeConfirmed, 0);
}

static void openThemeMenu() {
    static const char *labels[kPickMenuMaxRows];
    static_assert(kUiThemePresetCount + UI_CUSTOM_THEME_SLOTS <= kPickMenuMaxRows,
                  "the theme menu must fit every theme");
    UiThemeChoice c;
    int n = 0;
    while (n < kPickMenuMaxRows && uiThemeChoiceAt(n, c)) labels[n++] = c.name;
    openPickMenu(TR("Theme"), labels, n, "", onThemePicked, uiThemePresetIndexFromCfg());
    for (int i = 0; i < n; i++) {
        if (!uiThemeChoiceAt(i, c)) break;
        pickMenuAddSwatches(i, {c.bgMain, c.panelAlt, c.accent});
    }
}

#if HAS_RUNTIME_ORIENTATION
// The panel is turned once, before anything is drawn, so this restarts too.
static uint8_t s_setOrientPick = UI_ORIENT_LANDSCAPE;

static void orientSaveAndRestart(uint8_t orient) {
    openCfgActionMessageModal(TR("Rebooting..."), TR("Screen orientation"));
    uiRefreshNow();
    s_cfg.uiOrientation = orient;
    persistConfigToPrefs();
    flushPersistentState();
    the_mesh.saveNow();
    gcSaveNow();
    delay(900);
    ESP.restart();
}

static void onOrientConfirmed(int idx) {
    if (idx == 0) orientSaveAndRestart(s_setOrientPick);
}

static void onOrientPicked(int idx) {
    if (idx < 0 || idx >= UI_ORIENT_COUNT || idx == s_cfg.uiOrientation) return;
    s_setOrientPick = (uint8_t)idx;
    static char title[96];
    snprintf(title, sizeof title, TR("Switch to %s and reboot?"), uiOrientName(s_setOrientPick));
    static const char *labels[2];
    labels[0] = TR("Switch and reboot");
    labels[1] = TR("Cancel");
    openPickMenu(title, labels, 2, "sc", onOrientConfirmed, 0);
}

static void openOrientMenu() {
    static const char *labels[UI_ORIENT_COUNT];
    for (uint8_t i = 0; i < UI_ORIENT_COUNT; i++) labels[i] = uiOrientName(i);
    openPickMenu(TR("Screen orientation"), labels, UI_ORIENT_COUNT, "", onOrientPicked,
                 s_cfg.uiOrientation);
}
#endif

// The nav bar on or off, and which edge it is on. Every screen is laid out
// around it, so both rebuild the UI and put Settings back.
static void setToggleNavBar() {
    s_cfg.navBarEnabled = !s_cfg.navBarEnabled;
    markConfigDirty();
    scheduleUiRebuild(true);
}

// Channels beside the chat, or in the drawer.
static void setToggleChannelPanel() {
    cfgSetChannelPanelLocked(s_cfg, !cfgChannelPanelLocked(s_cfg));
    markConfigDirty();
    scheduleUiRebuild(true);
}

static void setNavAlign(NavAlign a) {
    if (cfgNavAlign(s_cfg) == a) return;
    s_cfg.navAlign = navAlignCode(a);
    markConfigDirty();
    if (bottomNavEnabled()) scheduleUiRebuild(true);
    else refreshCfgRows();
}

static void onNavAlignPicked(int idx) {
    if (idx >= NAV_ALIGN_LEFT && idx <= NAV_ALIGN_RIGHT) setNavAlign((NavAlign)idx);
}

static void openNavAlignMenu() {
    static const char *labels[3];
    for (int i = 0; i < 3; i++) labels[i] = navAlignName((NavAlign)i);
    openPickMenu(TR("Nav alignment"), labels, 3, "", onNavAlignPicked, (int)cfgNavAlign(s_cfg));
}

static void onTimezonePicked(int idx) {
    if (idx < 0 || idx >= kTzOptionCount) return;
    utf8util::copyTruncate(s_cfg.tzDef, sizeof s_cfg.tzDef, kTzOptions[idx].posix);
    applyTimezoneFromConfig();
    markConfigDirty();
    refreshHeaderTime(true);
    refreshCfgRows();
}

static void openTimezoneMenu() {
    static const char *labels[kTzOptionCount];
    static_assert(kTzOptionCount <= kPickMenuMaxRows, "the menu must fit every zone");
    for (int i = 0; i < kTzOptionCount; i++) labels[i] = kTzOptions[i].label;
    const int cur = tzOptionIndex(s_cfg.tzDef);
    openPickMenu(TR("Time zone"), labels, kTzOptionCount, "", onTimezonePicked, cur >= 0 ? cur : 0);
}

static void setStepNavAlign(int dir) {
    onNavAlignPicked(((int)cfgNavAlign(s_cfg) + dir + 3) % 3);
}

static void setStepBrightness(int dir) {
    const int v = (int)s_cfg.brightness + dir * BRIGHTNESS_PCT_STEP;
    if (v < BRIGHTNESS_PCT_MIN || v > BRIGHTNESS_PCT_MAX) return;
    s_cfg.brightness = cfgCoerceBrightness(v);
    markConfigDirty();
    applyBrightness();
    refreshCfgRows();
}

// ── Sound ────────────────────────────────────────────────────────────────────
static void setToggleAlertMute() {
    s_cfg.msgAlertSound = cfgAlertSoundPack(s_cfg.msgAlertSound, !cfgAlertMuted(s_cfg.msgAlertSound));
    markConfigDirty();
}

static void setToggleStartupSound() {
    s_cfg.splashMelodyEnabled = !s_cfg.splashMelodyEnabled;
    markConfigDirty();
}

static void setToggleKbBlink() {
    s_cfg.kbBlinkEnabled = !s_cfg.kbBlinkEnabled;   // serviceKbBlink() ends one under way
    markConfigDirty();
}

// ── Keyboard light ───────────────────────────────────────────────────────────
#if HAS_KB_LIGHT_TIMEOUT
static int setKbLevelIndex() {
    for (int i = 0; i < kKbBacklightLevelCount; i++) {
        if (kKbBacklightLevels[i].level == s_cfg.kbBacklightLevel) return i;
    }
    return 0;
}

static void onKbLevelPicked(int idx) {
    if (idx < 0 || idx >= kKbBacklightLevelCount) return;
    s_cfg.kbBacklightLevel = kKbBacklightLevels[idx].level;
    markConfigDirty();
    kbLightApplyResting();
    refreshCfgRows();
}

static void openKbLevelMenu() {
    static const char *labels[kPickMenuMaxRows];
    const int n = min(kKbBacklightLevelCount, kPickMenuMaxRows);
    for (int i = 0; i < n; i++) labels[i] = TR(kKbBacklightLevels[i].label);
    openPickMenu(TR("Keyboard light"), labels, n, "", onKbLevelPicked, setKbLevelIndex());
}

static int setKbTimeoutIndex() {
    for (int i = 0; i < kKbLightTimeoutCount; i++) {
        if (kKbLightTimeouts[i].secs == s_cfg.kbLightTimeoutS) return i;
    }
    return 0;
}

static void onKbTimeoutPicked(int idx) {
    if (idx < 0 || idx >= kKbLightTimeoutCount) return;
    s_cfg.kbLightTimeoutS = kKbLightTimeouts[idx].secs;   // serviceKbLightTimeout() acts on it
    markConfigDirty();
    refreshCfgRows();
}

static void openKbTimeoutMenu() {
    static const char *labels[kPickMenuMaxRows];
    const int n = min(kKbLightTimeoutCount, kPickMenuMaxRows);
    for (int i = 0; i < n; i++) labels[i] = TR(kKbLightTimeouts[i].label);
    openPickMenu(TR("Light timeout"), labels, n, "", onKbTimeoutPicked, setKbTimeoutIndex());
}

static int setBlinkTimeoutIndex() {
    for (int i = 0; i < kNotifyLightTimeoutCount; i++) {
        if (kNotifyLightTimeouts[i].secs == s_cfg.notifyLightTimeoutS) return i;
    }
    return 0;
}

static void onBlinkTimeoutPicked(int idx) {
    if (idx < 0 || idx >= kNotifyLightTimeoutCount) return;
    s_cfg.notifyLightTimeoutS = kNotifyLightTimeouts[idx].secs;
    markConfigDirty();
    refreshCfgRows();
}

static void openBlinkTimeoutMenu() {
    static const char *labels[kPickMenuMaxRows];
    const int n = min(kNotifyLightTimeoutCount, kPickMenuMaxRows);
    for (int i = 0; i < n; i++) labels[i] = TR(kNotifyLightTimeouts[i].label);
    openPickMenu(TR("Blink timeout"), labels, n, "", onBlinkTimeoutPicked, setBlinkTimeoutIndex());
}
#endif

static void onAlertSoundPicked(int idx) {
    if (idx < 0 || idx >= MSG_ALERT_SOUND_OFF) return;
    s_cfg.msgAlertSound = cfgAlertSoundPack((uint8_t)idx, cfgAlertMuted(s_cfg.msgAlertSound));
    markConfigDirty();
    playAlertSound((uint8_t)idx);
    refreshCfgRows();
}

static void openAlertSoundMenu() {
    static const char *labels[MSG_ALERT_SOUND_OFF];
    for (int i = 0; i < MSG_ALERT_SOUND_OFF; i++) labels[i] = msgAlertSoundName((uint8_t)i);
    openPickMenu(TR("Alert sound"), labels, MSG_ALERT_SOUND_OFF, "", onAlertSoundPicked,
                 cfgAlertStyle(s_cfg.msgAlertSound));
}

static void setStepAlertSound(int dir) {
    const int n = MSG_ALERT_SOUND_OFF;
    onAlertSoundPicked(((int)cfgAlertStyle(s_cfg.msgAlertSound) + dir + n) % n);
}

// Steps the volume and plays a sample at the new level, muted or not.
static void setStepVolume(int dir, bool wrap) {
    int v = (int)s_cfg.volumePct + dir * VOLUME_PCT_STEP;
    if (v > VOLUME_PCT_MAX) {
        if (!wrap) return;
        v = VOLUME_PCT_MIN;
    }
    if (v < VOLUME_PCT_MIN) return;
    s_cfg.volumePct = cfgCoerceVolume(v);
    markConfigDirty();
    playVolumePreviewTone();
    refreshCfgRows();
}

#if HAS_HAPTIC
// Steps the style and buzzes once in it, so it can be felt.
static void setStepVibration(int dir) {
    const uint8_t next = (uint8_t)((cfgHapticStyle(s_cfg) + dir + HAPTIC_CFG_COUNT) % HAPTIC_CFG_COUNT);
    cfgSetHapticStyle(s_cfg, next);
    markConfigDirty();
    hapticPlay(next, 1);
}
#endif

static int setScreenTimeoutIndex() {
    for (int i = 0; i < kCfgScreenTimeoutCount; i++) {
        if (kCfgScreenTimeouts[i] == s_cfg.screenOnSecs) return i;
    }
    return -1;
}

static void onScreenTimeoutPicked(int idx) {
    if (idx < 0 || idx >= kCfgScreenTimeoutCount) return;
    s_cfg.screenOnSecs = kCfgScreenTimeouts[idx];
    markConfigDirty();
    refreshCfgRows();
}

static void openScreenTimeoutMenu() {
    static char text[kCfgScreenTimeoutCount][16];
    static const char *labels[kCfgScreenTimeoutCount];
    for (int i = 0; i < kCfgScreenTimeoutCount; i++) {
        if (kCfgScreenTimeouts[i] == 0) snprintf(text[i], sizeof text[i], "%s", TR("Never"));
        else cfgScreenTimeoutLabel(kCfgScreenTimeouts[i], text[i], sizeof text[i]);
        labels[i] = text[i];
    }
    const int cur = setScreenTimeoutIndex();
    openPickMenu(TR("Screen timeout"), labels, kCfgScreenTimeoutCount, "", onScreenTimeoutPicked,
                 cur >= 0 ? cur : 0);
}

static void setStepScreenTimeout(int dir) {
    int i = setScreenTimeoutIndex();
    i = (i < 0) ? 0 : i + dir;
    if (i < 0 || i >= kCfgScreenTimeoutCount) return;
    onScreenTimeoutPicked(i);
}

// Chat, DM and room text (scaledChatFont()). The views cache what they drew, so
// a change clears that cache and redraws them now rather than on the next message.
static void applyTextSize(int size) {
    if (size < 0 || size > FONT_SIZE_MAX) return;
    s_cfg.fontSize = (uint8_t)size;
    if (s_cfg.fontSize == s_appliedFontSize) return;
    s_appliedFontSize = s_cfg.fontSize;
    markConfigDirty();
    s_lastRenderedChannel = -1;
    s_lastRenderedCount = -1;
    refreshChatView(true);
    refreshLiveView(true);
}

static void onTextSizePicked(int idx) {
    applyTextSize(idx);
    refreshCfgRows();
}

static void openTextSizeMenu() {
    static const char *labels[FONT_SIZE_MAX + 1];
    for (int i = 0; i <= FONT_SIZE_MAX; i++) labels[i] = fontSizeName((uint8_t)i);
    openPickMenu(TR("Text size"), labels, FONT_SIZE_MAX + 1, "", onTextSizePicked,
                 s_cfg.fontSize <= FONT_SIZE_MAX ? s_cfg.fontSize : FONT_SIZE_MEDIUM);
}

static void setStepTextSize(int dir) {
    const int i = (int)s_cfg.fontSize + dir;
    if (i < 0 || i > FONT_SIZE_MAX) return;
    onTextSizePicked(i);
}

// How messages are drawn, on the channel, DM and room screens. All three
// compare the style with what they last drew, so this redraws only on a change.
static void applyChatStyle(int style) {
    s_cfg.chatStyle = cfgCoerceChatStyle(style);
    refreshChatView(false);
}

static void onChatStylePicked(int idx) {
    if (idx == s_cfg.chatStyle || !cfgChatStyleAllowed(idx)) return;
    applyChatStyle(idx);
    markConfigDirty();
    refreshCfgRows();
}

static uint8_t s_chatStyleMenu[CHAT_STYLE_MAX + 1];   // the style of each menu row

static void onChatStyleRowPicked(int row) {
    if (row >= 0 && row <= CHAT_STYLE_MAX) onChatStylePicked(s_chatStyleMenu[row]);
}

static void openChatStyleMenu() {
    static const char *labels[CHAT_STYLE_MAX + 1];
    int n = 0, current = 0;
    for (int i = 0; i <= CHAT_STYLE_MAX; i++) {
        if (!cfgChatStyleAllowed(i)) continue;   // no filled bubbles on e-paper
        if (i == s_cfg.chatStyle) current = n;
        s_chatStyleMenu[n] = (uint8_t)i;
        labels[n++] = chatStyleName((uint8_t)i);
    }
    openPickMenu(TR("Chat style"), labels, n, "", onChatStyleRowPicked, current);
}

// ── Export / import ──────────────────────────────────────────────────────────
// Fields left out of an export and ignored in an import: the system's, not ours.
#if HAS_SYSTEM_SETTINGS
static constexpr uint64_t kSetSystemFields =
    MC_CFG_GPS | MC_CFG_WIFI_ON | MC_CFG_WIFI_SSID | MC_CFG_WIFI_PASS | MC_CFG_BRIGHTNESS
    | MC_CFG_SCREEN_ON | MC_CFG_TZ | MC_CFG_NTP | MC_CFG_BLE | MC_CFG_BLE_PIN | MC_CFG_USB_COMP
    | MC_CFG_VOLUME | MC_CFG_WIFI_AP | MC_CFG_WIFI_SAVED | MC_CFG_OTA_CHANNEL | MC_CFG_OTA_BOOT;
#else
static constexpr uint64_t kSetSystemFields = 0;
#endif

static void *setAlloc(size_t n) {
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_malloc(n, MALLOC_CAP_8BIT);
}

static void setFillSnapshot(McCfgSnapshot &s, bool withKey) {
    memset(&s, 0, sizeof s);
    the_mesh.nodeName(s.node_name, sizeof s.node_name);
    the_mesh.radioParams(s.radio);
    s.share_loc = the_mesh.shareLocation();
    s.gps_on = the_mesh.gpsEnabled();
    s.wifi_on = s_cfg.wifiEnabled;
    s.global_on = the_mesh.globalEnabled();
    s.kb_blink = s_cfg.kbBlinkEnabled;
    utf8util::copyTruncate(s.wifi_ssid, sizeof s.wifi_ssid, s_cfg.wifiSsid);
    utf8util::copyTruncate(s.wifi_pass, sizeof s.wifi_pass, s_cfg.wifiPass);
    s.brightness = s_cfg.brightness;
    s.screen_on_secs = s_cfg.screenOnSecs;
    s.ui_theme = s_cfg.uiTheme;
    s.ui_mode = s_cfg.uiMode;
    s.clock_format = s_cfg.clockFormat;
    s.display_units = s_cfg.displayUnits;
    s.text_size = s_cfg.fontSize;
    s.chat_style = s_cfg.chatStyle;
    utf8util::copyTruncate(s.tz, sizeof s.tz, s_cfg.tzDef);
    utf8util::copyTruncate(s.ntp, sizeof s.ntp, s_cfg.ntpServer);
    s.has = MC_CFG_NAME | MC_CFG_RADIO | MC_CFG_SHARE_LOC | MC_CFG_GPS | MC_CFG_WIFI_ON
          | MC_CFG_WIFI_SSID | MC_CFG_WIFI_PASS | MC_CFG_BRIGHTNESS | MC_CFG_SCREEN_ON
          | MC_CFG_THEME | MC_CFG_UI_MODE | MC_CFG_CLOCK | MC_CFG_UNITS | MC_CFG_TZ | MC_CFG_NTP
          | MC_CFG_TEXT_SIZE | MC_CFG_GLOBAL | MC_CFG_CHAT_STYLE | MC_CFG_WIFI_AP
          | MC_CFG_WIFI_SAVED | MC_CFG_OTA_CHANNEL | MC_CFG_OTA_BOOT | MC_CFG_QUICK;
    s.wifi_ap = wifiForceApMode();
    static_assert(kMcCfgMaxWifi == CFG_SAVED_WIFI_MAX, "every remembered network fits");
    for (int i = 0; i < cfgSavedWifiCount() && i < kMcCfgMaxWifi; i++) {
        McCfgWifi &w = s.wifi_saved[s.wifi_saved_count++];
        cfgSavedWifiAt(i, w.ssid, sizeof w.ssid, w.pass, sizeof w.pass);
    }
    s.ota_channel = otaCurrentChannel();
    s.ota_boot_check = otaBootCheckEnabled();
    memcpy(s.quick_tiles, s_cfg.quickToggles, sizeof s.quick_tiles);
#if HAS_NAV_BAR_TOGGLE
    s.nav_bar = s_cfg.navBarEnabled;
    s.has |= MC_CFG_NAV_BAR;
#endif
#if HAS_NAV_ALIGN_SETTING
    s.nav_align = cfgNavAlign(s_cfg);
    s.has |= MC_CFG_NAV_ALIGN;
#endif
#if HAS_CHANNEL_PANEL_LOCK
    s.chan_panel_locked = cfgChannelPanelLocked(s_cfg);
    s.has |= MC_CFG_CHAN_PANEL;
#endif
#if HAS_KB_BLINK
    s.blink_timeout_secs = s_cfg.notifyLightTimeoutS;
    s.has |= MC_CFG_KB_BLINK | MC_CFG_BLINK_TIMEOUT;
#endif
#if HAS_KB_LIGHT_TIMEOUT
    s.kb_timeout_secs = s_cfg.kbLightTimeoutS;
    s.has |= MC_CFG_KB_TIMEOUT;
#if HAS_KB_BACKLIGHT_LEVEL
    s.kb_level = s_cfg.kbBacklightLevel;
    s.has |= MC_CFG_KB_LEVEL;
#endif
#if defined(DEVICE_TDECK_PRO) || defined(DEVICE_TDISPLAY_P4)
    s.kb_light_on = s_cfg.kbBacklightEnabled;
    s.has |= MC_CFG_KB_LIGHT_ON;
#endif
#endif
#if HAS_RUNTIME_ORIENTATION
    s.orientation = s_cfg.uiOrientation;
    s.has |= MC_CFG_ORIENT;
#endif
#if HAS_AUDIO_ALERTS
    if (boardAudioPresent()) {
        s.alert_sound = cfgAlertStyle(s_cfg.msgAlertSound);
        s.alert_muted = cfgAlertMuted(s_cfg.msgAlertSound);
        s.startup_sound = s_cfg.splashMelodyEnabled;
        s.has |= MC_CFG_ALERT_SOUND | MC_CFG_ALERT_MUTE | MC_CFG_STARTUP_SOUND;
#if HAS_VOLUME_CONTROL
        s.volume_pct = s_cfg.volumePct;
        s.has |= MC_CFG_VOLUME;
#endif
    }
#endif
#if HAS_HAPTIC
    if (boardHapticPresent()) {
        s.vibration = cfgHapticStyle(s_cfg);
        s.has |= MC_CFG_VIBRATION;
    }
#endif
#if defined(DEVICE_TDISPLAY_P4)
    s.ext_antenna = the_mesh.externalAntenna();
    s.has |= MC_CFG_ANTENNA;
#endif
#if defined(DEVICE_MESH_DECK)
    if (meshDeckPagerPresent()) {
        s.pager_1w = the_mesh.pager1w();
        s.pager_high_power = the_mesh.pagerHighPower();
        s.has |= MC_CFG_PAGER | MC_CFG_PAGER_HP;
    }
#endif
    if (s_radioReady) {
        s.ble_on = mcCompanionBleOn();
        s.ble_pin = mcCompanionPin();
        s.usb_companion = mcCompanionUsbOn();
        s.has |= MC_CFG_BLE | MC_CFG_BLE_PIN | MC_CFG_USB_COMP;
    }
    s.has &= ~kSetSystemFields;
    the_mesh.meshOpts(s.opts);
    s.opts_has = MC_OPT_MANUAL_ADD | MC_OPT_AUTOADD_TYPES | MC_OPT_OVERWRITE | MC_OPT_MAX_HOPS
               | MC_OPT_TELEM_BASE | MC_OPT_TELEM_LOC | MC_OPT_TELEM_ENV | MC_OPT_MULTI_ACKS
               | MC_OPT_AIRTIME | MC_OPT_RX_DELAY | MC_OPT_RX_BOOST | MC_OPT_REPEAT
               | MC_OPT_PATH_HASH | MC_OPT_SCOPE | MC_OPT_POSITION;
    for (int slot = 0; slot < MESH_CHANNELS && s.channel_count < kMcCfgMaxChannels; slot++) {
        ChannelDetails d;
        if (!the_mesh.channelAt(slot, d) || !d.name[0]) continue;
        McCfgChannel &c = s.channels[s.channel_count++];
        utf8util::copyTruncate(c.name, sizeof c.name, d.name);
        memcpy(c.secret, d.channel.secret, sizeof c.secret);
        c.secret_len = (uint8_t)mcChannelKeyLen(c.secret);
    }
    static_assert(kMcCfgMaxContacts == MAX_CONTACTS, "every contact fits");
    ContactInfo ct;
    for (int i = 0; the_mesh.contactAt(i, ct) && s.contact_count < kMcCfgMaxContacts; i++) {
        if (!ct.type) continue;   // a guest's login, not a contact
        McCfgContact &c = s.contacts[s.contact_count++];
        memcpy(c.pub_key, ct.id.pub_key, sizeof c.pub_key);
        utf8util::copyTruncate(c.name, sizeof c.name, ct.name);
        c.type = ct.type;
        c.flags = ct.flags;
        c.lat = ct.gps_lat;
        c.lon = ct.gps_lon;
        c.last_advert = ct.last_advert_timestamp;
        c.lastmod = ct.lastmod;
    }
    if (withKey) {
        const size_t n = the_mesh.exportIdentity(s.identity, sizeof s.identity);
        if (mcIdentityLenValid(n)) {
            s.identity_len = (uint8_t)n;
            s.has |= MC_CFG_IDENTITY;
        }
    }
}

// The export name: plain, stamped with the local date and time, or, with no
// clock, the first free numbered name.
static char s_setExportName[48] = "";

static void exportSettingsTo(const char *path) {
    McCfgSnapshot *s = (McCfgSnapshot *)setAlloc(sizeof(McCfgSnapshot));
    char *text = (char *)setAlloc(kMcCfgTextCap);
    const char *result = nullptr;
    if (!s || !text) {
        result = TR("Out of memory.");
    } else {
        setFillSnapshot(*s, s_setExportKey);
        const size_t n = mcCfgWrite(*s, s_setExportKey, text, kMcCfgTextCap);
        NodesMapFsGuard fsGuard;
        if (n == 0) {
            result = TR("Settings did not fit the export buffer.");
        } else if (!fsGuard.locked() || !sdBegin(/*force=*/true)) {
            result = TR("No SD card.");
        } else {
            fs::FS &fs = storageFs();
            if (!fs.exists(kSetExportDir)) fs.mkdir(kSetExportDir);
            File f = fs.open(path, FILE_WRITE);
            const bool ok = f && f.write((const uint8_t *)text, n) == n;
            if (f) f.close();
            result = ok ? nullptr : TR("Could not write the file.");
        }
        // The key does not linger in RAM once it is on the card.
        memset(s, 0, sizeof *s);
        memset(text, 0, kMcCfgTextCap);
    }
    if (s) heap_caps_free(s);
    if (text) heap_caps_free(text);

    if (result) {
        openCfgActionMessageModal(result, TR("Export settings"));
        return;
    }
    char msg[192];
    snprintf(msg, sizeof msg, "%s %s%s", TR("Saved to"), path,
             s_setExportKey ? TR("\nIt holds your private key: keep the card safe.") : "");
    openCfgActionMessageModal(msg, TR("Export settings"));
}

static void onExportNamePicked(int idx) {
    char path[64];
    // Row 0 is the private key checkbox, which never gets here.
    if (idx == 1) snprintf(path, sizeof path, "%s", kSetExportPath);
    else if (idx == 2 && s_setExportName[0]) snprintf(path, sizeof path, "%s/%s", kSetExportDir, s_setExportName);
    else return;
    exportSettingsTo(path);
}

static void exportSettings() {
    s_setExportKey = false;   // asked for on each export, never remembered
    s_setExportName[0] = '\0';
    if (clockIsSet()) {
        const time_t now = time(nullptr);
        struct tm lt;
        localtime_r(&now, &lt);
        strftime(s_setExportName, sizeof s_setExportName, "mc-config-%Y%m%d-%H%M%S.yaml", &lt);
    } else {
        NodesMapFsGuard fsGuard;
        if (fsGuard.locked() && sdBegin(/*force=*/true)) {
            fs::FS &fs = storageFs();
            for (int i = 1; i < 1000 && !s_setExportName[0]; i++) {
                char path[64];
                snprintf(path, sizeof path, "%s/mc-config-%d.yaml", kSetExportDir, i);
                if (!fs.exists(path)) snprintf(s_setExportName, sizeof s_setExportName, "mc-config-%d.yaml", i);
            }
        }
    }
    static const char *labels[4];
    int count = 0;
    labels[count++] = TR("Export private key");
    const int plainRow = count;
    labels[count++] = "mc-config.yaml";
    if (s_setExportName[0]) labels[count++] = s_setExportName;
    labels[count++] = TR("Cancel");
    openPickMenu(TR("Save settings as"), labels, count, count == 4 ? "kpdc" : "kpc", onExportNamePicked,
                 plainRow);   // so Enter saves; the key is only ever ticked on purpose
    pickMenuSetCheckbox(0, &s_setExportKey);
}

// The settings being imported. For a JSON backup s_setImport points at s_setBackup->cfg.
static McCfgSnapshot *s_setImport = nullptr;
static McBackup *s_setBackup = nullptr;

static void setDropImport() {
    if (s_setBackup) {
        memset(s_setBackup, 0, sizeof *s_setBackup);
        heap_caps_free(s_setBackup);
        s_setBackup = nullptr;
        s_setImport = nullptr;
        return;
    }
    if (!s_setImport) return;
    memset(s_setImport, 0, sizeof *s_setImport);
    heap_caps_free(s_setImport);
    s_setImport = nullptr;
}

// Adds the file's channels to free slots, leaving any already here (same key)
// alone. Returns how many were added.
static int applyImportChannels(const McCfgSnapshot &s) {
    int added = 0;
    for (int i = 0; i < s.channel_count; i++) {
        const McCfgChannel &bc = s.channels[i];
        int freeSlot = -1;
        bool known = false;
        for (int slot = 0; slot < MESH_CHANNELS && !known; slot++) {
            ChannelDetails cur;
            if (!the_mesh.channelAt(slot, cur) || !cur.name[0]) {
                if (freeSlot < 0) freeSlot = slot;
                continue;
            }
            bool same = memcmp(cur.channel.secret, bc.secret, bc.secret_len) == 0;
            for (size_t k = bc.secret_len; same && k < sizeof cur.channel.secret; k++) {
                same = cur.channel.secret[k] == 0;
            }
            known = same;
        }
        if (known || freeSlot < 0) continue;
        char b64[48];
        if (mcBase64Encode(bc.secret, bc.secret_len, b64, sizeof b64) < 0) continue;
        if (the_mesh.setChannel(freeSlot, bc.name, b64)) added++;
    }
    return added;
}

// The same for its contacts.
static int applyImportContacts(const McCfgSnapshot &s) {
    int added = 0;
    const uint32_t now = the_mesh.rtcNow();
    for (int i = 0; i < s.contact_count; i++) {
        const McCfgContact &bk = s.contacts[i];
        ContactInfo c;
        if (the_mesh.contactByKey(bk.pub_key, c)) {
            // One heard again since keeps what it has, and gets back its star and permissions.
            the_mesh.setContactFlags(bk.pub_key, c.flags | bk.flags);
            continue;
        }
        memset(&c, 0, sizeof c);
        c.id = mesh::Identity(bk.pub_key);
        memcpy(c.name, bk.name, sizeof c.name);
        c.type = bk.type;
        c.flags = bk.flags;
        c.out_path_len = MC_OUT_PATH_UNKNOWN;
        c.shared_secret_valid = false;
        c.last_advert_timestamp = bk.last_advert;
        c.lastmod = bk.lastmod ? bk.lastmod : now;
        c.gps_lat = bk.lat;
        c.gps_lon = bk.lon;
        c.sync_since = 0;
        if (the_mesh.addOrUpdateContact(c)) added++;   // refused when the table is full
    }
    return added;
}

static void onboardingMarkDone();   // 33_onboarding.inc

static void applyImport() {
    McCfgSnapshot &s = *s_setImport;
    int failed = 0;
    if (s.has & MC_CFG_NAME) failed += !the_mesh.setNodeName(s.node_name);
#if defined(DEVICE_MESH_DECK)
    // Before the radio settings, whose TX power it limits.
    if ((s.has & (MC_CFG_PAGER | MC_CFG_PAGER_HP)) && meshDeckPagerPresent()) {
        failed += !the_mesh.setPager(
            (s.has & MC_CFG_PAGER) ? s.pager_1w : the_mesh.pager1w(),
            (s.has & MC_CFG_PAGER_HP) ? s.pager_high_power : the_mesh.pagerHighPower());
    }
#endif
#if defined(DEVICE_TDISPLAY_P4)
    // To external only once importAfterAntenna() has asked.
    if (s.has & MC_CFG_ANTENNA) failed += !the_mesh.setExternalAntenna(s.ext_antenna);
#endif
    if (s.has & MC_CFG_RADIO) failed += !the_mesh.setRadio(s.radio);
    if (s.has & MC_CFG_GLOBAL) {
        failed += !the_mesh.setGlobalEnabled(s.global_on);
        applyGlobalEnabledChange();
    }
    if (s.has & MC_CFG_SHARE_LOC) failed += !the_mesh.setShareLocation(s.share_loc);
    if (s.opts_has) {
        McMeshOpts o;
        the_mesh.meshOpts(o);
        mcOptsMerge(o, s.opts, s.opts_has);
        // Client repeat refused on this frequency must not take the rest with it.
        if (o.client_repeat && !the_mesh.repeatAllowedHere()) {
            o.client_repeat = false;
            failed++;
        }
        failed += !the_mesh.setMeshOpts(o);
    }
    if (s_radioReady) {
        if (s.has & MC_CFG_BLE_PIN) failed += !mcCompanionSetPin(s.ble_pin);
        if ((s.has & MC_CFG_BLE) && s.ble_on != mcCompanionBleOn()) failed += !mcCompanionSetBle(s.ble_on);
        if ((s.has & MC_CFG_USB_COMP) && s.usb_companion != mcCompanionUsbOn()) mcCompanionSetUsb(s.usb_companion);
    }
    if (s.has & MC_CFG_GPS) {
        failed += !the_mesh.setGpsEnabled(s.gps_on);
        gpsSetEnabled(s.gps_on);
    }
    if (s.has & MC_CFG_WIFI_SSID) {
        if (s.wifi_ssid[0]) {
            wifiSetConfiguredNetwork(s.wifi_ssid, (s.has & MC_CFG_WIFI_PASS) ? s.wifi_pass : "");
            wifiClearOverride();
            persistWifiForceAp();
        }
    }
    for (int i = 0; i < s.wifi_saved_count && (s.has & MC_CFG_WIFI_SAVED); i++) {
        cfgSavedWifiRemember(s.wifi_saved[i].ssid, s.wifi_saved[i].pass);
    }
    if (s.has & MC_CFG_WIFI_AP) {
        if (s.wifi_ap) restoreWifiForceAp();
        else if (wifiForceApMode()) wifiClearOverride();
        persistWifiForceAp();
    }
    if (s.has & MC_CFG_OTA_CHANNEL) otaSaveChannel(s.ota_channel);
    if (s.has & MC_CFG_OTA_BOOT) otaSetBootCheckEnabled(s.ota_boot_check);
    if (s.has & MC_CFG_QUICK) memcpy(s_cfg.quickToggles, s.quick_tiles, sizeof s_cfg.quickToggles);
#if HAS_NAV_BAR_TOGGLE
    if (s.has & MC_CFG_NAV_BAR) s_cfg.navBarEnabled = s.nav_bar;
#endif
#if HAS_NAV_ALIGN_SETTING
    if (s.has & MC_CFG_NAV_ALIGN) s_cfg.navAlign = navAlignCode((NavAlign)s.nav_align);
#endif
#if HAS_CHANNEL_PANEL_LOCK
    if (s.has & MC_CFG_CHAN_PANEL) cfgSetChannelPanelLocked(s_cfg, s.chan_panel_locked);
#endif
    if (s.has & MC_CFG_BRIGHTNESS) s_cfg.brightness = cfgCoerceBrightness(s.brightness);
    if (s.has & MC_CFG_SCREEN_ON) s_cfg.screenOnSecs = s.screen_on_secs;
    if (s.has & (MC_CFG_ALERT_SOUND | MC_CFG_ALERT_MUTE)) {
        s_cfg.msgAlertSound = cfgAlertSoundPack(
            (s.has & MC_CFG_ALERT_SOUND) ? s.alert_sound : cfgAlertStyle(s_cfg.msgAlertSound),
            (s.has & MC_CFG_ALERT_MUTE) ? s.alert_muted : cfgAlertMuted(s_cfg.msgAlertSound));
    }
    if (s.has & MC_CFG_STARTUP_SOUND) s_cfg.splashMelodyEnabled = s.startup_sound;
    if (s.has & MC_CFG_KB_BLINK) s_cfg.kbBlinkEnabled = s.kb_blink;
#if HAS_KB_BLINK
    if (s.has & MC_CFG_BLINK_TIMEOUT)
        s_cfg.notifyLightTimeoutS = cfgCoerceNotifyLightTimeout(s.blink_timeout_secs);
#endif
#if HAS_KB_LIGHT_TIMEOUT
    if (s.has & MC_CFG_KB_TIMEOUT) s_cfg.kbLightTimeoutS = cfgCoerceKbLightTimeout(s.kb_timeout_secs);
#if HAS_KB_BACKLIGHT_LEVEL
#if defined(DEVICE_TDECK_PRO) || defined(DEVICE_TDISPLAY_P4)
    if (s.has & MC_CFG_KB_LIGHT_ON) s_cfg.kbBacklightEnabled = s.kb_light_on;
#endif
    if (s.has & MC_CFG_KB_LEVEL) s_cfg.kbBacklightLevel = cfgCoerceKbBacklightLevel(s.kb_level);
#endif
    kbLightApplyResting();
#endif
#if HAS_HAPTIC
    if (s.has & MC_CFG_VIBRATION) cfgSetHapticStyle(s_cfg, s.vibration);
#endif
    if (s.has & MC_CFG_VOLUME) s_cfg.volumePct = cfgCoerceVolume(s.volume_pct);
#if HAS_UI_THEMES
    if ((s.has & MC_CFG_THEME) && uiThemeIdValid(s.ui_theme)) s_cfg.uiTheme = s.ui_theme;
    if ((s.has & MC_CFG_UI_MODE) && s.ui_mode <= UI_MODE_LIGHT) s_cfg.uiMode = s.ui_mode;
#endif
#if HAS_RUNTIME_ORIENTATION
    if ((s.has & MC_CFG_ORIENT) && s.orientation < UI_ORIENT_COUNT) s_cfg.uiOrientation = s.orientation;
#endif
    if (s.has & MC_CFG_CLOCK) s_cfg.clockFormat = cfgCoerceClockFormat(s.clock_format);
    if (s.has & MC_CFG_UNITS) s_cfg.displayUnits = s.display_units ? 1 : 0;
    if (s.has & MC_CFG_TEXT_SIZE) applyTextSize(s.text_size);
    if (s.has & MC_CFG_CHAT_STYLE) onChatStylePicked(s.chat_style);
    if (s.has & MC_CFG_TZ) {
        utf8util::copyTruncate(s_cfg.tzDef, sizeof s_cfg.tzDef, s.tz);
        applyTimezoneFromConfig();
    }
    if (s.has & MC_CFG_NTP) utf8util::copyTruncate(s_cfg.ntpServer, sizeof s_cfg.ntpServer, s.ntp);
    markConfigDirty();
    applyBrightness();
    if (s.has & MC_CFG_WIFI_ON) setWifiEnabled(s.wifi_on);
    else if (s.has & MC_CFG_WIFI_SSID) wifiRejoin();

    const int chAdded = applyImportChannels(s);
    const int ctAdded = applyImportContacts(s);
    const bool hadLists = s.channel_count > 0 || s.contact_count > 0;

    if (s.has & MC_CFG_IDENTITY) {
        const bool ok = the_mesh.importIdentity(s.identity, s.identity_len);
        setDropImport();
        if (ok) {
            // The mesh holds the key it booted with; the new one needs a fresh start.
            onboardingMarkDone();
            flushPersistentState();
            the_mesh.saveNow();
            gcSaveNow();
            openCfgActionMessageModal(TR("Settings and private key imported. Restarting..."),
                                      TR("Import settings"));
            uiRefreshNow();
            delay(1500);
            ESP.restart();
            return;
        }
        failed++;
    }
    setDropImport();

    char msg[192];
    if (failed) snprintf(msg, sizeof msg, TR("Imported; %d setting(s) were refused."), failed);
    else        snprintf(msg, sizeof msg, "%s", TR("Settings imported."));
    size_t used = strlen(msg);
    msg[used++] = '\n';
    if (hadLists) snprintf(msg + used, sizeof msg - used, TR("Added %d channel(s) and %d contact(s)."), chAdded, ctAdded);
    else          snprintf(msg + used, sizeof msg - used, "%s", TR("This file holds no channels or contacts."));
    // Always restarts: starting up is the one path that reads every setting.
    used = strlen(msg);
    snprintf(msg + used, sizeof msg - used, "\n%s", TR("Rebooting..."));
    openCfgActionMessageModal(msg, TR("Import settings"));
    uiRefreshNow();
    onboardingMarkDone();
    persistConfigToPrefs();
    flushPersistentState();
    the_mesh.saveNow();
    gcSaveNow();
    delay(failed ? 5000 : 2500);   // longer when there is something to read
    ESP.restart();
}

#if defined(DEVICE_TDISPLAY_P4)
static void onImportAntennaPicked(int idx) {
    if (!s_setImport) return;
    if (idx != 0) s_setImport->has &= ~MC_CFG_ANTENNA;   // stays on the internal one
    applyImport();
}
#endif

// Applies the import, first asking whether an external antenna the file calls
// for is attached: transmitting without one can damage the radio.
static void importAfterAntenna() {
#if defined(DEVICE_TDISPLAY_P4)
    if ((s_setImport->has & MC_CFG_ANTENNA) && s_setImport->ext_antenna && !the_mesh.externalAntenna()) {
        openAntennaAttachedMenu(onImportAntennaPicked);
        return;
    }
#endif
    applyImport();
}

// What each row of the import confirm menu does.
enum : uint8_t { kImpApply, kImpApplyNoKey, kImpCancel };
static uint8_t s_setImportActs[3];

static void onImportConfirmPicked(int idx) {
    const uint8_t act = (idx >= 0 && idx < 3) ? s_setImportActs[idx] : kImpCancel;
    if (!s_setImport || act == kImpCancel) {
        setDropImport();
        return;
    }
    if (act == kImpApplyNoKey) {
        s_setImport->has &= ~MC_CFG_IDENTITY;
        memset(s_setImport->identity, 0, sizeof s_setImport->identity);
        s_setImport->identity_len = 0;
    }
    importAfterAntenna();
}

// Settings files on the card: our own under /camillia, and the JSON backups
// wadamesh writes (and the MeshCore app's) at the root or under /SETTINGS.
static constexpr int kSetImportMaxFiles = 31;
static constexpr size_t kSetJsonCap = 512 * 1024;
struct SetImportFile {
    char path[64];
    char label[48];
    time_t when;   // 0: not known
    bool json;
};
static SetImportFile *s_setImportFiles = nullptr;
static int s_setImportFileCount = 0;

static bool setNameEndsWith(const char *name, const char *ext) {
    const size_t n = strlen(name), e = strlen(ext);
    return n > e && strcasecmp(name + n - e, ext) == 0;
}

static void setScanImportDir(fs::FS &fs, const char *dirPath, bool camillia) {
    File dir = fs.open(dirPath);
    if (!dir) return;
    if (!dir.isDirectory()) { dir.close(); return; }
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        const char *nm = f.name();
        char base[48];
        const char *slash = nm ? strrchr(nm, '/') : nullptr;
        snprintf(base, sizeof base, "%s", slash ? slash + 1 : (nm ? nm : ""));
        const bool isDir = f.isDirectory();
        const time_t modified = f.getLastWrite();
        f.close();
        if (isDir || !base[0] || base[0] == '.') continue;
        const bool json = setNameEndsWith(base, ".json");
        if (!json && !(camillia && (setNameEndsWith(base, ".yaml") || setNameEndsWith(base, ".yml")))) continue;
        SetImportFile e;
        snprintf(e.path, sizeof e.path, "%s/%s", dirPath[1] ? dirPath : "", base);
        snprintf(e.label, sizeof e.label, "%s", base);
        e.when = settingsFileTime(base, modified);
        e.json = json;
        s_setImportFileCount = settingsFileInsert(s_setImportFiles, s_setImportFileCount, kSetImportMaxFiles, e);
    }
    dir.close();
}

static void setFreeImportFiles() {
    if (s_setImportFiles) heap_caps_free(s_setImportFiles);
    s_setImportFiles = nullptr;
    s_setImportFileCount = 0;
}

static void setImportDateText(const SetImportFile &file, char *out, size_t cap) {
    if (file.when) settingsFileDateText(out, cap, file.when, s_cfg.clockFormat == CLOCK_FORMAT_12H);
    else           snprintf(out, cap, "%s", TR("No date"));
}

// Reads one settings file into s_setImport (and s_setBackup for JSON).
// Returns an error message, or nullptr.
static const char *setLoadImport(const SetImportFile &file) {
    setDropImport();
    const size_t cap = file.json ? kSetJsonCap : kMcCfgTextCap;
    char *text = (char *)setAlloc(cap);
    if (file.json) {
        s_setBackup = (McBackup *)setAlloc(sizeof(McBackup));
        if (s_setBackup) s_setImport = &s_setBackup->cfg;
    } else {
        s_setImport = (McCfgSnapshot *)setAlloc(sizeof(McCfgSnapshot));
    }
    const char *err = nullptr;
    size_t n = 0;
    if (!text || !s_setImport) {
        err = TR("Out of memory.");
    } else {
        NodesMapFsGuard fsGuard;
        if (!fsGuard.locked() || !sdBegin(/*force=*/true)) {
            err = TR("No SD card.");
        } else {
            File f = storageFs().open(file.path, FILE_READ);
            if (!f) {
                err = TR("No settings file on the card.");
            } else if (f.size() >= cap) {
                err = TR("The settings file is too large.");
            } else {
                n = f.read((uint8_t *)text, cap - 1);
            }
            if (f) f.close();
        }
        if (!err) {
            text[n] = '\0';
            if (file.json) {
                if (!mcBackupJsonParse(text, n, *s_setBackup)) err = TR("Not a MeshCore backup file.");
            } else if (!mcCfgParse(text, n, *s_setImport)) {
                err = TR("Not a complete Camillia for MeshCore settings file.");
            }
            if (!err) s_setImport->has &= ~kSetSystemFields;
        }
    }
    if (text) {
        memset(text, 0, cap);
        heap_caps_free(text);
    }
    if (err) setDropImport();
    return err;
}

static void importSettingsFrom(const SetImportFile &file) {
    const char *err = setLoadImport(file);
    if (err) {
        openCfgActionMessageModal(err, TR("Import settings"));
        return;
    }
    static const char *labels[3];
    static char summary[64];
    const bool hasKey = (s_setImport->has & MC_CFG_IDENTITY) != 0;
    int count = 0;
    if (s_setBackup) {
        snprintf(summary, sizeof summary, TR("Import (%d channels, %d contacts)"),
                 s_setImport->channel_count, s_setImport->contact_count);
        s_setImportActs[count] = kImpApplyNoKey;
        labels[count++] = summary;
        if (hasKey) {
            s_setImportActs[count] = kImpApply;
            labels[count++] = TR("Import, with private key (restarts)");
        }
    } else {
        s_setImportActs[count] = kImpApply;
        labels[count++] = hasKey ? TR("Import, with private key (restarts)") : TR("Import (restarts)");
    }
    s_setImportActs[count] = kImpCancel;
    labels[count++] = TR("Cancel");
    char when[32], lists[64], title[224];
    setImportDateText(file, when, sizeof when);
    snprintf(lists, sizeof lists, TR("Channels: %d, contacts: %d"), s_setImport->channel_count, s_setImport->contact_count);
    snprintf(title, sizeof title, "%s\n%s\n%s%s%s",
             HAS_SD_CARD || HAS_PAGER_SD ? TR("Replace settings from the card?") : TR("Replace settings from this file?"),
             file.label, when, s_setBackup ? "" : "\n", s_setBackup ? "" : lists);
    openPickMenu(title, labels, count,
                 count == 3 ? "ikc" : "ic", onImportConfirmPicked, count - 1);
}

static void onImportFilePicked(int idx) {
    if (s_setImportFiles && idx >= 0 && idx < s_setImportFileCount) {
        const SetImportFile file = s_setImportFiles[idx];
        setFreeImportFiles();
        importSettingsFrom(file);
        return;
    }
    setFreeImportFiles();
}

// Lists the settings files in s_setImportFiles, newest first. Returns an error
// message, or nullptr; the caller frees the list.
static const char *setCollectImportFiles() {
    setFreeImportFiles();
    s_setImportFiles = (SetImportFile *)setAlloc(sizeof(SetImportFile) * kSetImportMaxFiles);
    if (!s_setImportFiles) return TR("Out of memory.");
    {
        NodesMapFsGuard fsGuard;
        if (!fsGuard.locked() || !sdBegin(/*force=*/true)) {
            setFreeImportFiles();
            return TR("No SD card.");
        }
        fs::FS &fs = storageFs();
        setScanImportDir(fs, kSetExportDir, true);
        setScanImportDir(fs, "/", false);
        setScanImportDir(fs, "/SETTINGS", false);
    }
    if (s_setImportFileCount == 0) {
        setFreeImportFiles();
        return TR("No settings file on the card.");
    }
    return nullptr;
}

static void importSettings() {
    setDropImport();
    if (const char *err = setCollectImportFiles()) {
        openCfgActionMessageModal(err, TR("Import settings"));
        return;
    }
    if (s_setImportFileCount == 1) {
        onImportFilePicked(0);
        return;
    }
    static const char *labels[kSetImportMaxFiles + 1];
    for (int i = 0; i < s_setImportFileCount; i++) labels[i] = s_setImportFiles[i].label;
    labels[s_setImportFileCount] = TR("Cancel");
    openPickMenu(TR("Import which file?"), labels, s_setImportFileCount + 1, "", onImportFilePicked, 0);
    for (int i = 0; i < s_setImportFileCount; i++) {
        char when[32];
        setImportDateText(s_setImportFiles[i], when, sizeof when);
        pickMenuSetDetail(i, when);
    }
}

// ── Factory reset ────────────────────────────────────────────────────────────
// Only what this firmware owns: its NVS namespaces and its /cmc files. The
// rest of NVS (Launcher's, for one) is left alone.
static void onFactoryResetPicked(int idx) {
    if (idx != 1) return;
    webCfgStop();
    s_configDirty = false;   // nothing debounced may write back after the erase
    the_mesh.factoryErase();
    cfgFactoryEraseNvs();
    openCfgActionMessageModal(TR("Factory reset - rebooting..."), TR("Factory Reset"));
    uiRefreshNow();
    delay(1200);
    ESP.restart();
}

static void openFactoryResetMenu() {
    static const char *labels[2];
    labels[0] = TR("Cancel");
    labels[1] = TR("Erase everything and restart");
    openPickMenu(TR("Erase identity, contacts, channels, messages and settings?"), labels, 2, "",
                 onFactoryResetPicked, 0);
}

// ── Firmware update ──────────────────────────────────────────────────────────
// Adapted from camillia-mt's OTA check and prompt, without its worker mode:
// the image downloads in place, from loop() rather than inside
// lv_timer_handler(), with a progress box redrawn by hand while loop() is
// blocked. Under bmorcelli's Launcher it only points at Launcher (camillia-mt
// issue #160): the other OTA slot is not this firmware's to write.
static bool s_otaInstallPending = false;
static uint32_t s_otaStationUpSinceMs = 0;
static uint32_t s_otaProgressDrawnMs = 0;
static lv_obj_t *s_otaProgressLabel = nullptr;

// Why this device cannot update over the air, or null when it can.
static const char *otaUnavailableReason() {
    if (otaInstalledByLauncher()) return TR("Update with Launcher (installed by Launcher)");
    if (!otaLayoutSupportsUpdate()) return TR("OTA needs the factory image (flash layout)");
    return nullptr;
}

static void otaCloseProgress() {
    lvObjDeleteSafe(s_otaPromptBackdrop);
    s_otaPromptBackdrop = nullptr;
    s_otaPromptModal = nullptr;
    s_otaProgressLabel = nullptr;
}

static void otaSetProgressText(const char *text) {
    if (!lvObjValid(s_otaProgressLabel)) return;
    lv_label_set_text(s_otaProgressLabel, text);
    uiRefreshNow();
}

static void otaOpenProgress(const char *text) {
    otaCloseProgress();
    if (!s_rootScreen) return;
    s_otaPromptBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_remove_style_all(s_otaPromptBackdrop);
    lv_obj_set_size(s_otaPromptBackdrop, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_set_style_bg_color(s_otaPromptBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_otaPromptBackdrop, LV_OPA_60, 0);
    lv_obj_add_flag(s_otaPromptBackdrop, LV_OBJ_FLAG_CLICKABLE);

    s_otaPromptModal = lv_obj_create(s_otaPromptBackdrop);
    lv_obj_set_size(s_otaPromptModal, min(280, (int)lv_disp_get_hor_res(NULL) - 16), LV_SIZE_CONTENT);
    lv_obj_center(s_otaPromptModal);
    lv_obj_clear_flag(s_otaPromptModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_otaPromptModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_otaPromptModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_otaPromptModal, lv_color_hex(0x8FB5E6), 0);
    lv_obj_set_style_border_width(s_otaPromptModal, 1, 0);
    lv_obj_set_style_pad_all(s_otaPromptModal, 10, 0);

    s_otaProgressLabel = lv_label_create(s_otaPromptModal);
    lv_obj_set_width(s_otaProgressLabel, lv_pct(100));
    lv_label_set_long_mode(s_otaProgressLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(s_otaProgressLabel, lv_color_hex(0xD9E8FF), 0);
    lv_obj_set_style_text_font(s_otaProgressLabel, &lv_font_montserrat_14, 0);
    lv_label_set_text(s_otaProgressLabel, text);
    lv_obj_move_foreground(s_otaPromptBackdrop);
}

// Called from inside the download, a few times a second at most.
static void otaOnInstallProgress(size_t written, size_t total) {
    const uint32_t now = millis();
    // The download waits out each e-paper update (about 0.7 s).
    constexpr uint32_t kStepMs = HAS_UI_THEMES ? 250 : 8000;
    if (written < total && (uint32_t)(now - s_otaProgressDrawnMs) < kStepMs) return;
    s_otaProgressDrawnMs = now;
    char text[96];
    if (total > 0) {
        snprintf(text, sizeof text, TR("Installing %s\n%u%% of %u KB"), s_otaAutoCheckTag,
                 (unsigned)((uint64_t)written * 100 / total), (unsigned)(total / 1024));
    } else {
        snprintf(text, sizeof text, TR("Installing %s\n%u KB"), s_otaAutoCheckTag,
                 (unsigned)(written / 1024));
    }
    otaSetProgressText(text);
}

static void otaRunInstall() {
    webCfgStop();
    flushPersistentState();
    uiRefreshNow();
    s_otaProgressDrawnMs = HAS_UI_THEMES ? 0 : millis();
    char err[160] = "";
    const bool ok = otaInstallLatestRelease(s_otaAutoCheckTag, err, sizeof err,
                                            otaOnInstallProgress);
    if (ok) {
        otaSetProgressText(TR("Update installed - rebooting..."));
        delay(800);
        ESP.restart();
    }
    otaCloseProgress();
    snprintf(s_otaCheckRowNote, sizeof s_otaCheckRowNote, "%s", TR("Install failed"));
    openCfgActionMessageModal(err[0] ? err : TR("Install failed"), TR("Firmware Update"));
    refreshCfgRows();
}

static void onOtaInstallPicked(int idx) {
    if (idx != 0 || !s_otaAutoCheckTag[0]) return;
    char text[96];
    snprintf(text, sizeof text, TR("Installing %s\n%s"), s_otaAutoCheckTag,
             TR("Connecting..."));
    otaOpenProgress(text);
    // Run from serviceSettings(), outside the LVGL handler this pick came from.
    s_otaInstallPending = true;
}

static void otaOfferInstall() {
    static char title[96];
    static const char *labels[2];
    snprintf(title, sizeof title, TR("Firmware Update: Install %s"), s_otaAutoCheckTag);
    labels[0] = TR("Install and restart");
    labels[1] = TR("Not now");
    openPickMenu(title, labels, 2, "in", onOtaInstallPicked, 1);
}

// One release check. Blocks loop() for the HTTP request (up to ~12 s). The
// outcome goes on the Check row rather than a popup: keys pressed while the
// device looked frozen drain the moment it resumes and would dismiss one.
static void otaRunCheck() {
    OtaCheckResult r = {};
    if (!otaCheckLatestRelease(r)) {
        Serial.printf("[ota] check failed: %s\n", r.error);
        snprintf(s_otaCheckRowNote, sizeof s_otaCheckRowNote, TR("Update check failed: %s"),
                 r.error);
    } else if (!r.updateAvailable) {
        snprintf(s_otaCheckRowNote, sizeof s_otaCheckRowNote, TR("Up to date (%s)"), APP_VERSION);
    } else {
        snprintf(s_otaAutoCheckTag, sizeof s_otaAutoCheckTag, "%s", r.latestTag);
        snprintf(s_otaCheckRowNote, sizeof s_otaCheckRowNote, TR("%s available"), r.latestTag);
        otaOfferInstall();
    }
    refreshCfgRows();
}

static void otaRequestCheck() {
    const char *why = otaUnavailableReason();
    if (why) {
        openCfgActionMessageModal(why, TR("Firmware Update Check"));
        return;
    }
    if (!s_cfg.wifiEnabled) {
        openCfgActionMessageModal(TR("Update check needs WiFi on"), TR("Firmware Update Check"));
        return;
    }
    if (WiFi.status() != WL_CONNECTED) {
        openCfgActionMessageModal(TR("Update check needs WiFi connected"),
                                  TR("Firmware Update Check"));
        return;
    }
    snprintf(s_otaCheckRowNote, sizeof s_otaCheckRowNote, "%s", TR("Checking..."));
    // Picked up a beat later, after the row has redrawn as "Checking...".
    s_otaCheckRequested = true;
    s_otaCheckRequestedDueMs = millis() + 150;
}

static void otaStepChannel(int dir) {
    static const uint8_t order[] = {OTA_CHANNEL_AUTO, OTA_CHANNEL_STABLE, OTA_CHANNEL_ALPHA};
    int i = 0;
    while (i < 3 && order[i] != otaCurrentChannel()) i++;
    i = (i + (dir < 0 ? 2 : 1)) % 3;
    otaSaveChannel(order[i]);
    // A tag offered on the old channel is not this channel's answer.
    s_otaCheckRowNote[0] = '\0';
    s_otaAutoCheckTag[0] = '\0';
}

// Something is on screen that a boot-time prompt must not land on.
static bool otaUiBusy() {
    return s_screenAsleep || s_lockScreenActive || s_pickMenuModal || s_setTextBackdrop
           || lvObjValid(s_cfgActionMsgModal) || s_composeModal || s_otaPromptBackdrop;
}

static void serviceOta(uint32_t now) {
    if (HAS_SYSTEM_SETTINGS) return;   // the system's app store updates this app
    if (s_otaInstallPending) {
        s_otaInstallPending = false;
        otaRunInstall();
        return;
    }
    if (s_otaCheckRequested && (int32_t)(now - s_otaCheckRequestedDueMs) >= 0) {
        s_otaCheckRequested = false;
        otaRunCheck();
        return;
    }
    // Once per boot, kOtaAutoCheckSettleMs after the station first connects
    // (DNS is not always up the moment it associates).
    if (s_otaAutoCheckDone) return;
    if (!otaBootCheckEnabled()) {
        s_otaAutoCheckDone = true;
        return;
    }
    if (!s_cfg.wifiEnabled || WiFi.status() != WL_CONNECTED) {
        s_otaStationUpSinceMs = 0;
        return;
    }
    if (s_otaStationUpSinceMs == 0) s_otaStationUpSinceMs = now ? now : 1;
    if ((uint32_t)(now - s_otaStationUpSinceMs) < kOtaAutoCheckSettleMs || otaUiBusy()) return;
    s_otaAutoCheckDone = true;
    if (otaUnavailableReason()) return;
    otaRunCheck();
}

// ── MeshCore option editing ──────────────────────────────────────────────────
static bool setApplyOpts(const McMeshOpts &o) {
    if (the_mesh.setMeshOpts(o)) return true;
    openCfgActionMessageModal(TR("That setting was refused."), TR("MeshCore"));
    return false;
}

static void setToggleRepeat() {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    if (!o.client_repeat && !the_mesh.repeatAllowedHere()) {
        char msg[160];
        size_t len = snprintf(msg, sizeof msg, "%s",
                              TR("Client repeat only works on these frequencies (MHz):"));
        for (int i = 0; i < kMcRepeatFreqCount && len < sizeof msg; i++) {
            len += snprintf(msg + len, sizeof msg - len, "%s%.3f", i ? ", " : " ",
                            kMcRepeatFreqs[i].lo_khz / 1000.0);
        }
        openCfgActionMessageModal(msg, TR("Client repeat"));
        return;
    }
    o.client_repeat = !o.client_repeat;
    setApplyOpts(o);
}

static void setCycleTelem(SetRowId id, int dir) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    uint8_t *m = id == SET_TM_LOC ? &o.telem_loc : id == SET_TM_ENV ? &o.telem_env : &o.telem_base;
    *m = (uint8_t)((*m + (dir < 0 ? MC_TELEM_ALL : 1)) % (MC_TELEM_ALL + 1));
    setApplyOpts(o);
}

static void setStepOpts(SetRowId id, int dir) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    switch (id) {
        case SET_AA_MODE:      o.manual_add ^= 1; break;
        case SET_AA_OVERWRITE: o.autoadd_config ^= MC_AUTOADD_OVERWRITE; break;
        case SET_RX_BOOST:     o.rx_boost = !o.rx_boost; break;
        case SET_AA_HOPS: {
            const int v = (int)o.autoadd_max_hops + dir;
            o.autoadd_max_hops = (uint8_t)(v < 0 ? kMcAutoAddHopsMax : v > kMcAutoAddHopsMax ? 0 : v);
            break;
        }
        case SET_ACKS:
            o.multi_acks = (uint8_t)((o.multi_acks + (dir < 0 ? kMcMultiAcksMax : 1))
                                     % (kMcMultiAcksMax + 1));
            break;
        case SET_PATH_HASH:
            o.path_hash_mode = (uint8_t)((o.path_hash_mode + (dir < 0 ? kMcPathHashModeMax : 1))
                                         % (kMcPathHashModeMax + 1));
            break;
        case SET_AIRTIME: {
            float v = o.airtime_factor + 0.5f * (dir < 0 ? -1 : 1);
            o.airtime_factor = v < 0.0f ? 0.0f : v > kMcAirtimeMax ? (float)kMcAirtimeMax : v;
            break;
        }
        case SET_RX_DELAY: {
            float v = o.rx_delay_base + 1.0f * (dir < 0 ? -1 : 1);
            o.rx_delay_base = v < 0.0f ? 0.0f : v > kMcRxDelayMax ? (float)kMcRxDelayMax : v;
            break;
        }
        default: return;
    }
    setApplyOpts(o);
}

static bool setParseFloat(const char *text, float lo, float hi, float &out) {
    char *end = nullptr;
    const double v = strtod(text, &end);
    if (!end || end == text || *end != '\0' || !(v >= lo && v <= hi)) return false;
    out = (float)v;
    return true;
}

static bool commitAirtime(const char *text, char *err, size_t errCap) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    if (!setParseFloat(text, 0.0f, (float)kMcAirtimeMax, o.airtime_factor)
        || !the_mesh.setMeshOpts(o)) {
        snprintf(err, errCap, TR("A number from 0 to %d"), (int)kMcAirtimeMax);
        return false;
    }
    return true;
}

static bool commitRxDelay(const char *text, char *err, size_t errCap) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    if (!setParseFloat(text, 0.0f, (float)kMcRxDelayMax, o.rx_delay_base)
        || !the_mesh.setMeshOpts(o)) {
        snprintf(err, errCap, TR("A number from 0 to %d"), (int)kMcRxDelayMax);
        return false;
    }
    return true;
}

static bool commitScope(const char *text, char *err, size_t errCap) {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    while (*text == ' ') text++;
    if (strlen(text) > kMcScopeNameMax) {
        snprintf(err, errCap, TR("At most %d characters"), kMcScopeNameMax);
        return false;
    }
    utf8util::copyTruncate(o.scope_name, sizeof o.scope_name, text);
    if (!the_mesh.setMeshOpts(o)) {
        snprintf(err, errCap, "%s", TR("That scope was refused."));
        return false;
    }
    return true;
}

// "lat, lon" in decimal degrees; empty clears the manual position.
static bool commitManualPos(const char *text, char *err, size_t errCap) {
    while (*text == ' ') text++;
    if (!*text) return the_mesh.setManualPosition(0, 0);
    char *end = nullptr;
    const double lat = strtod(text, &end);
    const char *p = end;
    while (p && (*p == ' ' || *p == ',')) p++;
    char *end2 = nullptr;
    const double lon = (p && p != text) ? strtod(p, &end2) : 0.0;
    while (end2 && *end2 == ' ') end2++;
    if (!end || end == text || !end2 || end2 == p || *end2 != '\0'
        || !(lat >= -90.0 && lat <= 90.0) || !(lon >= -180.0 && lon <= 180.0)
        || !the_mesh.setManualPosition((int32_t)lround(lat * 1e6), (int32_t)lround(lon * 1e6))) {
        snprintf(err, errCap, "%s", TR("Latitude, longitude (e.g. 51.5, -0.12)"));
        return false;
    }
    return true;
}

static void openManualPosEditor() {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    char buf[40] = "";
    if (o.manual_lat != 0 || o.manual_lon != 0) {
        snprintf(buf, sizeof buf, "%.6f, %.6f", o.manual_lat / 1e6, o.manual_lon / 1e6);
    }
    openSetTextModal(TR("Manual position"), buf, 30, false, "51.5, -0.12", commitManualPos);
}

static const uint8_t kSetAutoAddTypeBits[] = {MC_AUTOADD_CHAT, MC_AUTOADD_REPEATER,
                                              MC_AUTOADD_ROOM, MC_AUTOADD_SENSOR};
static void openAutoAddTypesMenu(int sel = 0);

static void onAutoAddTypePicked(int idx) {
    if (idx < 0 || idx >= (int)sizeof kSetAutoAddTypeBits) return;
    McMeshOpts o;
    the_mesh.meshOpts(o);
    o.autoadd_config ^= kSetAutoAddTypeBits[idx];
    if (setApplyOpts(o)) openAutoAddTypesMenu(idx);   // stays open for more toggles
    refreshCfgRows();
}

static void openAutoAddTypesMenu(int sel) {
    static const char *kNames[] = {TR_NOOP("Chat"), TR_NOOP("Repeater"), TR_NOOP("Room"),
                                   TR_NOOP("Sensor")};
    static char text[4][40];
    static const char *labels[4];
    McMeshOpts o;
    the_mesh.meshOpts(o);
    for (int i = 0; i < 4; i++) {
        snprintf(text[i], sizeof text[i], "[%c] %s",
                 (o.autoadd_config & kSetAutoAddTypeBits[i]) ? 'x' : ' ', TR(kNames[i]));
        labels[i] = text[i];
    }
    openPickMenu(TR("Auto-add types"), labels, 4, "crms", onAutoAddTypePicked, sel);
}

static uint8_t s_setHeardPrefix[kPickMenuMaxRows][6];

static void onHeardPicked(int idx) {
    if (idx < 0 || idx >= kPickMenuMaxRows) return;
    if (the_mesh.addHeard(s_setHeardPrefix[idx])) {
        openCfgActionMessageModal(TR("Added to contacts."), TR("Heard nodes"));
    } else {
        openCfgActionMessageModal(TR("Could not add it: the node is gone or contacts are full."),
                                  TR("Heard nodes"));
    }
    refreshCfgRows();
}

static void openHeardMenu() {
    static char text[kPickMenuMaxRows][48];
    static const char *labels[kPickMenuMaxRows];
    static const char *kType[] = {"?", "Chat", "Rptr", "Room", "Sens"};
    int n = 0;
    const int count = the_mesh.heardCount();
    for (int i = 0; i < count && n < kPickMenuMaxRows; i++) {
        ContactInfo c;
        if (!the_mesh.heardAt(i, c)) continue;
        memcpy(s_setHeardPrefix[n], c.id.pub_key, 6);
        snprintf(text[n], sizeof text[n], "%s (%s)", c.name[0] ? c.name : "?",
                 c.type < 5 ? kType[c.type] : "?");
        labels[n] = text[n];
        n++;
    }
    if (n == 0) {
        openCfgActionMessageModal(TR("No unsaved nodes heard yet. Adverts from nodes that are "
                                     "not auto-added show up here."),
                                  TR("Heard nodes"));
        return;
    }
    openPickMenu(TR("Add a heard node"), labels, n, nullptr, onHeardPicked);
}

// ── Activation ───────────────────────────────────────────────────────────────
static void setActivateRow(int rowIdx) {
    if (rowIdx < 0 || rowIdx >= kSetRowCount) return;
    char buf[40];
    McRadioParams rp;
    switch (kSetRows[rowIdx].id) {
        case SET_NAME:
            the_mesh.nodeName(buf, sizeof buf);
            openSetTextModal(TR("Node name"), buf, 31, false, TR("Name in adverts"), commitNodeName);
            break;
        case SET_PRESET:    openPresetMenu(); break;
        case SET_FREQ:
            the_mesh.radioParams(rp);
            snprintf(buf, sizeof buf, "%.3f", (double)rp.freq);
            openSetTextModal(TR("Frequency (MHz)"), buf, 8, false, "869.525", commitFreq);
            break;
        case SET_BW:        openBwMenu(); break;
        case SET_SF:        openSfMenu(); break;
        case SET_CR:        openCrMenu(); break;
        case SET_TX:
            the_mesh.radioParams(rp);
            snprintf(buf, sizeof buf, "%d", (int)rp.tx_power + the_mesh.txStage().gain_db);
            openSetTextModal(TR("TX power (dBm)"), buf, 3, false, "22", commitTx);
            break;
#if defined(DEVICE_MESH_DECK)
        case SET_LORA_MODULE: setTogglePagerModule(); break;
        case SET_HIGH_POWER:  setTogglePagerHighPower(); break;
#endif
#if defined(DEVICE_TDISPLAY_P4)
        case SET_ANTENNA:   setToggleAntenna(); break;
#endif
        case SET_ADVERT:    openSendAdvertMenu(); break;
        case SET_WIFI:      setWifiEnabled(!s_cfg.wifiEnabled); break;
        case SET_WIFI_NET:  openWifiNetMenu(); break;
        case SET_WEBCFG:    activateWebCfgRow(); break;
        case SET_BLE:       setToggleBle(); break;
        case SET_BLE_PIN:   openBlePinMenu(); break;
        case SET_USB_COMP:  setToggleUsbCompanion(); break;
        case SET_GPS: {
            const bool on = !the_mesh.gpsEnabled();
            the_mesh.setGpsEnabled(on);
            gpsSetEnabled(on);
            break;
        }
        case SET_GLOBAL:    setGlobalChannelOn(!the_mesh.globalEnabled()); break;
        case SET_SHARE:     the_mesh.setShareLocation(!the_mesh.shareLocation()); break;
        case SET_THEME:     openThemeMenu(); break;
#if HAS_RUNTIME_ORIENTATION
        case SET_ORIENT:    openOrientMenu(); break;
#endif
        case SET_BRIGHT:
            s_cfg.brightness = (s_cfg.brightness >= BRIGHTNESS_PCT_MAX)
                                   ? BRIGHTNESS_PCT_MIN
                                   : cfgCoerceBrightness(s_cfg.brightness + BRIGHTNESS_PCT_STEP);
            markConfigDirty();
            applyBrightness();
            break;
        case SET_SCREEN_TO: openScreenTimeoutMenu(); break;
        case SET_TEXT_SIZE: openTextSizeMenu(); break;
        case SET_CHAT_STYLE: openChatStyleMenu(); break;
        case SET_NAV_BAR:   setToggleNavBar(); break;
        case SET_NAV_ALIGN: openNavAlignMenu(); break;
        case SET_CHAN_PANEL: setToggleChannelPanel(); break;
        case SET_TZ:        openTimezoneMenu(); break;
        case SET_CLOCK:
            s_cfg.clockFormat = (s_cfg.clockFormat == CLOCK_FORMAT_12H) ? CLOCK_FORMAT_24H
                                                                        : CLOCK_FORMAT_12H;
            markConfigDirty();
            refreshHeaderTime(true);
            break;
        case SET_UNITS:
            s_cfg.displayUnits = s_cfg.displayUnits ? 0 : 1;
            markConfigDirty();
            break;
        case SET_ALERT_MUTE:  setToggleAlertMute(); break;
        case SET_STARTUP_SOUND: setToggleStartupSound(); break;
        case SET_ALERT_SOUND: openAlertSoundMenu(); break;
        case SET_KB_BLINK:    setToggleKbBlink(); break;
#if HAS_KB_LIGHT_TIMEOUT
        case SET_KB_LEVEL:    openKbLevelMenu(); break;
        case SET_KB_TIMEOUT:  openKbTimeoutMenu(); break;
        case SET_BLINK_TIMEOUT: openBlinkTimeoutMenu(); break;
#endif
        case SET_VOLUME:      setStepVolume(1, /*wrap=*/true); break;
#if HAS_HAPTIC
        case SET_VIBRATION:   setStepVibration(1); break;
#endif
        case SET_OTA_CHECK:   otaRequestCheck(); break;
        case SET_OTA_CHANNEL: otaStepChannel(1); break;
        case SET_OTA_BOOT:    otaSetBootCheckEnabled(!otaBootCheckEnabled()); break;
        case SET_EXPORT:    exportSettings(); break;
        case SET_IMPORT:    importSettings(); break;
        case SET_FACTORY:   openFactoryResetMenu(); break;
        case SET_HELP:      openLegendModal(); return;   // Settings is gone
        case SET_ABOUT:     openAboutModal(); return;    // likewise
        case SET_MAN_POS:   openManualPosEditor(); break;
        case SET_AA_TYPES:  openAutoAddTypesMenu(); break;
        case SET_HEARD:     openHeardMenu(); break;
        case SET_REPEAT:    setToggleRepeat(); break;
        case SET_TM_BASE: case SET_TM_LOC: case SET_TM_ENV:
            setCycleTelem(kSetRows[rowIdx].id, 1);
            break;
        case SET_AIRTIME: {
            McMeshOpts o;
            the_mesh.meshOpts(o);
            snprintf(buf, sizeof buf, "%.1f", (double)o.airtime_factor);
            openSetTextModal(TR("Airtime factor"), buf, 4, false, "1.0", commitAirtime);
            break;
        }
        case SET_RX_DELAY: {
            McMeshOpts o;
            the_mesh.meshOpts(o);
            snprintf(buf, sizeof buf, "%.1f", (double)o.rx_delay_base);
            openSetTextModal(TR("RX delay base"), buf, 4, false, "0", commitRxDelay);
            break;
        }
        case SET_SCOPE: {
            McMeshOpts o;
            the_mesh.meshOpts(o);
            openSetTextModal(TR("Flood scope"), o.scope_name, kMcScopeNameMax, false,
                             TR("Empty for none"), commitScope);
            break;
        }
        case SET_AA_MODE: case SET_AA_OVERWRITE: case SET_AA_HOPS: case SET_ACKS:
        case SET_RX_BOOST: case SET_PATH_HASH:
            setStepOpts(kSetRows[rowIdx].id, 1);
            break;
        default:            break;
    }
    refreshCfgRows();
}

// Left/right on a row: steps a value in place, or flips an on/off.
static void setAdjustRow(int rowIdx, int dir) {
    if (rowIdx < 0 || rowIdx >= kSetRowCount) return;
    const SetRowId id = kSetRows[rowIdx].id;
    switch (id) {
        case SET_PRESET: case SET_BW: case SET_SF: case SET_CR: case SET_TX:
            setStepRadio(id, dir);
            break;
        case SET_BRIGHT:    setStepBrightness(dir); break;
        case SET_SCREEN_TO: setStepScreenTimeout(dir); break;
        case SET_TEXT_SIZE: setStepTextSize(dir); break;
        case SET_CHAT_STYLE: onChatStylePicked(chatStyleStepSelection(s_cfg.chatStyle, dir)); break;
        case SET_NAV_BAR:   setToggleNavBar(); break;
        case SET_NAV_ALIGN: setStepNavAlign(dir); break;
        case SET_CHAN_PANEL: setToggleChannelPanel(); break;
        case SET_ALERT_MUTE:  setToggleAlertMute(); break;
        case SET_STARTUP_SOUND: setToggleStartupSound(); break;
        case SET_ALERT_SOUND: setStepAlertSound(dir); break;
        case SET_KB_BLINK:    setToggleKbBlink(); break;
#if HAS_KB_LIGHT_TIMEOUT
        case SET_KB_LEVEL:    onKbLevelPicked(setKbLevelIndex() + dir); break;
        case SET_KB_TIMEOUT:  onKbTimeoutPicked(setKbTimeoutIndex() + dir); break;
        case SET_BLINK_TIMEOUT: onBlinkTimeoutPicked(setBlinkTimeoutIndex() + dir); break;
#endif
        case SET_VOLUME:      setStepVolume(dir, /*wrap=*/false); break;
#if HAS_HAPTIC
        case SET_VIBRATION:   setStepVibration(dir); break;
#endif
        case SET_OTA_CHANNEL: otaStepChannel(dir); break;
        case SET_TM_BASE: case SET_TM_LOC: case SET_TM_ENV: setCycleTelem(id, dir); break;
        case SET_AA_MODE: case SET_AA_OVERWRITE: case SET_AA_HOPS: case SET_ACKS:
        case SET_RX_BOOST: case SET_PATH_HASH: case SET_AIRTIME: case SET_RX_DELAY:
            setStepOpts(id, dir);
            break;
        case SET_REPEAT:    setToggleRepeat(); break;
        case SET_WIFI: case SET_GLOBAL: case SET_GPS: case SET_SHARE: case SET_CLOCK: case SET_UNITS:
        case SET_BLE: case SET_USB_COMP: case SET_OTA_BOOT:
        case SET_LORA_MODULE: case SET_HIGH_POWER: case SET_ANTENNA:
            setActivateRow(rowIdx);
            break;
        default:
            break;
    }
    refreshCfgRows();
}

static void activateCfgSelection() {
    if (!s_cfgModal) return;
    if (s_setTextBackdrop) {
        commitSetTextModal();
        return;
    }
    if (s_pickMenuModal) {
        handlePickMenuKey(KEY_ENTER);
        return;
    }
    if (lvObjValid(s_cfgActionMsgModal)) {
        closeCfgActionMessageModal();
        return;
    }
    if (cfgGridShown()) cfgOpenSection(s_cfgGridSelection);
    else setActivateRow(s_cfgSelection);
}

static void onSetRowPressed(lv_event_t *e) {
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= kSetRowCount) return;
    s_cfgSelection = idx;
    refreshCfgSelection();
    if (kSetRows[idx].id == SET_HELP) {
        // Help closes Settings, the parent of the row this event is running on.
        lv_async_call([](void *) { openLegendModal(); }, nullptr);
        return;
    }
    if (kSetRows[idx].id == SET_ABOUT) {
        lv_async_call([](void *) { openAboutModal(); }, nullptr);
        return;
    }
    setActivateRow(idx);
}

// ── Screen ───────────────────────────────────────────────────────────────────
static lv_obj_t *s_cfgTitle = nullptr;
static lv_obj_t *s_cfgBackRow = nullptr;   // touch boards: "Back", in a section
static lv_obj_t *s_cfgHint = nullptr;      // boards with keys

static void closeCfgModal() {
    closeSetTextModal();
    if (s_pickMenuModal) closePickMenu();
    setDropImport();
    lvObjDeleteSafe(s_cfgModal);
    s_cfgModal = nullptr;
    s_cfgActionList = nullptr;
    s_cfgTitle = nullptr;
    s_cfgBackRow = nullptr;
    s_cfgHint = nullptr;
    memset(s_setRowObj, 0, sizeof(s_setRowObj));
    memset(s_setRowValue, 0, sizeof(s_setRowValue));
}

// The kSetRows index of section `sec`'s header, or -1 past the last one. A
// section with no row to show is not counted.
static int setSectionHeader(int sec) {
    for (int i = 0; i < kSetRowCount; i++) {
        if (kSetRows[i].id != SET_HEADER) continue;
        bool any = false;
        for (int j = i + 1; j < kSetRowCount && kSetRows[j].id != SET_HEADER && !any; j++) {
            any = setRowShown(kSetRows[j].id);
        }
        if (any && sec-- == 0) return i;
    }
    return -1;
}

static int setSectionCount() {
    int n = 0;
    while (setSectionHeader(n) >= 0) n++;
    return n;
}

static void refreshCfgGridSelection() {
    if (!s_cfgActionList || !cfgGridShown()) return;
    const int n = (int)lv_obj_get_child_count(s_cfgActionList);
    for (int i = 0; i < n; i++) {
        lv_obj_t *btn = lv_obj_get_child(s_cfgActionList, i);
        paintPickerRow(btn, i == s_cfgGridSelection);
        if (i == s_cfgGridSelection) lv_obj_scroll_to_view(btn, LV_ANIM_OFF);
    }
}

// One button per section, as many to a row as the screen has the width for:
// two on a 240 or 320 px screen, three on the Tanmatsu's 400, four at most.
// A nav column at the side comes out of that width.
static void buildCfgGrid() {
#if defined(DEVICE_TDISPLAY_P4) || defined(DEVICE_CROWPANEL)
    const lv_font_t *font = &lv_font_montserrat_16;
    const int btnH = 72;
    const int btnMinW = 128;
#else
    // Room for an icon over a name that wraps to two lines.
    const lv_font_t *font = &lv_font_montserrat_12;
    const int btnH = 50;
    const int btnMinW = 108;   // the longest word a name has to fit, and padding
#endif
    const int gap = 4;
    lv_obj_update_layout(s_cfgModal);
    const int listW = (int)lv_obj_get_content_width(s_cfgActionList);
    const int cols = constrain((listW + gap) / (btnMinW + gap), 2, 4);
    s_cfgGridCols = cols;

    const int btnW = (listW - (cols - 1) * gap) / cols;

    // Placed by hand: a wrapping flex row drops its last button when rounding
    // makes it a pixel too long, and cfgGridStep() counts on `cols` being what
    // is drawn.
    lv_obj_set_layout(s_cfgActionList, LV_LAYOUT_NONE);

    const int n = setSectionCount();
    if (s_cfgGridSelection < 0 || s_cfgGridSelection >= n) s_cfgGridSelection = 0;
    for (int i = 0; i < n; i++) {
        const SetRowSpec &head = kSetRows[setSectionHeader(i)];
        lv_obj_t *btn = lv_btn_create(s_cfgActionList);
        lv_obj_set_size(btn, btnW, btnH);
        lv_obj_set_pos(btn, (i % cols) * (btnW + gap), (i / cols) * (btnH + gap));
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_set_style_pad_all(btn, 2, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        // Deferred: opening the section deletes the button this runs on.
        lv_obj_add_event_cb(btn, [](lv_event_t *e) {
            lv_async_call([](void *sec) { if (s_cfgModal) cfgOpenSection((int)(intptr_t)sec); },
                          lv_event_get_user_data(e));
        }, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *label = lv_label_create(btn);
        lv_obj_set_width(label, lv_pct(100));
        lv_obj_set_style_text_font(label, font, 0);
        lv_obj_set_style_text_color(label, chanModalRowTextColor(), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_label_set_text_fmt(label, "%s\n%s", head.icon, TR(head.label));
        lv_obj_center(label);
    }
}

// The open section's rows.
static void buildCfgRows() {
    const lv_color_t textColor = chanModalRowTextColor();
    const bool lightUi = (s_cfg.uiMode == UI_MODE_LIGHT);
    const lv_color_t valueColor = lightUi ? lv_color_hex(0x35567E) : lv_color_hex(0xA7C7FF);

#if defined(DEVICE_CROWPANEL) || defined(DEVICE_TDISPLAY_P4)
    // camillia-mt's sizes: 24 px is under 4 mm on these panels, too small to tap.
    const lv_font_t *font = &lv_font_montserrat_16;
    const int rowH = 47;
#else
    const lv_font_t *font = &lv_font_montserrat_12;
    const int rowH = 24;
#endif

    lv_obj_set_flex_flow(s_cfgActionList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_cfgActionList, 3, 0);
    lv_obj_update_layout(s_cfgModal);

    for (int i = setSectionHeader(s_cfgSection) + 1;
         i < kSetRowCount && kSetRows[i].id != SET_HEADER; i++) {
        if (!setRowShown(kSetRows[i].id)) continue;
        lv_obj_t *row = lv_btn_create(s_cfgActionList);
        s_setRowObj[i] = row;
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, rowH);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_left(row, 6, 0);
        lv_obj_set_style_pad_right(row, 6, 0);
        lv_obj_set_style_pad_ver(row, 0, 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_add_event_cb(row, onSetRowPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *label = lv_label_create(row);
        lv_obj_set_style_text_font(label, font, 0);
        lv_obj_set_style_text_color(label, textColor, 0);
        lv_label_set_text(label, TR(kSetRows[i].label));
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);

        lv_obj_t *value = lv_label_create(row);
        s_setRowValue[i] = value;
        lv_obj_set_width(value, lv_pct(55));
        if (uiPortrait()) {   // narrow: only what the name leaves it
            lv_point_t sz = {0, 0};
            lv_text_get_size(&sz, lv_label_get_text(label), font, 0, 0, LV_COORD_MAX,
                             LV_TEXT_FLAG_NONE);
            const int rowW = (int)lv_obj_get_content_width(s_cfgActionList) - 12;
            lv_obj_set_width(value, constrain(rowW - (int)sz.x - 6, rowW / 4, rowW * 55 / 100));
        }
        lv_obj_set_style_text_font(value, font, 0);
        lv_obj_set_style_text_color(value, valueColor, 0);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
        labelSingleLine(value);
        lv_label_set_text(value, "");
        lv_obj_align(value, LV_ALIGN_RIGHT_MID, 0, 0);
    }
}

// The grid or the open section, in the frame openCfgFrame() built.
static void buildCfgBody() {
    if (!s_cfgActionList) return;
    lv_obj_clean(s_cfgActionList);
    memset(s_setRowObj, 0, sizeof(s_setRowObj));
    memset(s_setRowValue, 0, sizeof(s_setRowValue));
    lv_obj_scroll_to_y(s_cfgActionList, 0, LV_ANIM_OFF);

    const bool grid = cfgGridShown();
    screenHeaderSetTitle(s_cfgTitle, grid ? TR("Settings")
                                          : TR(kSetRows[setSectionHeader(s_cfgSection)].label));
    if (s_cfgBackRow) {
        if (grid) lv_obj_add_flag(s_cfgBackRow, LV_OBJ_FLAG_HIDDEN);
        else      lv_obj_clear_flag(s_cfgBackRow, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_cfgHint) {
        lv_label_set_text_fmt(s_cfgHint, grid ? TR("Enter=Open  %s=Back")
                                              : TR("Enter=Change  Left/Right=Adjust  %s=Back"),
                              modalCloseKeyLabel());
    }
    if (grid) {
        buildCfgGrid();
        lv_obj_update_layout(s_cfgModal);
        refreshCfgGridSelection();
    } else {
        buildCfgRows();
        setNormaliseSelection();
        refreshCfgRows();
        lv_obj_update_layout(s_cfgModal);
        refreshCfgSelection();
    }
}

static void cfgOpenSection(int sec) {
    const int head = setSectionHeader(sec);
    if (head < 0) return;
    s_cfgGridSelection = sec;   // where the close key goes back to
    // Channels has a screen of its own, so it opens over the grid instead of
    // behind a list of one row.
    if (kSetRows[head + 1].id == SET_CHANNELS) {
        refreshCfgGridSelection();
        openChanCfgModal();
        return;
    }
    s_cfgSection = sec;
    s_cfgSelection = -1;        // the first row
    buildCfgBody();
}

static void cfgShowGrid() {
    s_cfgSection = -1;
    buildCfgBody();
}

// Left/Right walk the buttons in reading order. Up/Down move a row where the
// board has all four arrows, and otherwise walk them the same way.
static void cfgGridStep(int dRow, int dCol) {
    const int n = setSectionCount();
    int next = s_cfgGridSelection + dCol;
#if CFG_GRID_FOUR_WAY
    next += dRow * s_cfgGridCols;
    // Down onto a short last row takes its last button.
    if (dRow > 0 && next >= n && s_cfgGridSelection / s_cfgGridCols < (n - 1) / s_cfgGridCols) {
        next = n - 1;
    }
#else
    next += dRow;
#endif
    if (next < 0 || next >= n) return;
    s_cfgGridSelection = next;
    refreshCfgGridSelection();
}

static void openCfgFrame() {
    if (s_cfgModal && !lvObjAlive(s_cfgModal)) closeCfgModal();
    if (!s_rootScreen) return;
    if (s_cfgModal) {
        lv_obj_move_foreground(s_cfgModal);
        return;
    }
    if (s_composeModal) closeComposePrompt();
    if (s_pickMenuModal) closePickMenu();
    if (s_legendModal) closeLegendModal();
    closeChannelActionsModal();
    if (s_nodesModal) closeNodesModal();
    closeHomeDashboard();

    s_cfgModal = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_cfgModal, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_align(s_cfgModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_cfgModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_cfgModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_cfgModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_cfgModal, 0, 0);
    lv_obj_set_style_radius(s_cfgModal, 0, 0);
    lv_obj_set_style_pad_all(s_cfgModal, 4, 0);
    lv_obj_set_style_pad_row(s_cfgModal, 4, 0);
    lv_obj_set_flex_flow(s_cfgModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_cfgModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    s_cfgTitle = buildScreenHeader(s_cfgModal, TR("Settings"));

#if HAS_TOUCH
    // The way back to the grid for a finger; keys have the close key.
    {
        s_cfgBackRow = buildSecondaryHeader(s_cfgModal);
        char backText[32];
        snprintf(backText, sizeof backText, LV_SYMBOL_LEFT " %s", TR("Back"));
        secondaryHeaderBtn(s_cfgBackRow, backText, [](lv_event_t *) {
            lv_async_call([](void *) { if (s_cfgModal) cfgShowGrid(); }, nullptr);
        });
    }
#endif

    s_cfgActionList = lv_obj_create(s_cfgModal);
    lv_obj_set_width(s_cfgActionList, lv_pct(100));
    lv_obj_set_flex_grow(s_cfgActionList, 1);
    setupVScroll(s_cfgActionList);
    lv_obj_set_scrollbar_mode(s_cfgActionList, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_opa(s_cfgActionList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_cfgActionList, 0, 0);
    lv_obj_set_style_pad_all(s_cfgActionList, 0, 0);
    lv_obj_set_style_pad_right(s_cfgActionList, kListPadRight, 0);
    lv_obj_set_style_width(s_cfgActionList, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_cfgActionList, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_cfgActionList, LV_OPA_70, LV_PART_SCROLLBAR);

#if !UI_TOUCH_ONLY_PROFILE
    s_cfgHint = lv_label_create(s_cfgModal);
    lv_obj_set_width(s_cfgHint, lv_pct(100));
    lv_obj_set_style_text_font(s_cfgHint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_cfgHint, lv_color_hex(0xA7C7FF), 0);
    lv_obj_set_style_text_align(s_cfgHint, LV_TEXT_ALIGN_CENTER, 0);
#endif
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(s_cfgModal, HELTEC_NAV_CFG);
#endif

    buildCfgBody();
    s_setRefreshMs = millis();
}

// Settings from its first screen, the grid.
static void openCfgModal() {
    if (!s_cfgModal || !lvObjAlive(s_cfgModal)) {
        s_cfgSection = -1;
        s_cfgGridSelection = 0;
    }
    openCfgFrame();
}

// Settings where it was left: after a UI rebuild, or closing About.
static void reopenCfgModal() { openCfgFrame(); }

// Keys while Settings is up. Its text box comes first; the pick menu, the
// channel editor and the notice are dispatched above this in the key pump.
static bool handleCfgKey(int k) {
    if (handleSetTextKey(k)) return true;
    if (!s_cfgModal) return false;
    if (isModalCloseKey(k)) {
        if (cfgGridShown()) closeCfgModal();
        else cfgShowGrid();
    } else if (k == 'h' || k == 'H') {
        closeCfgModal();
        openHomeDashboard();
    } else if (cfgGridShown()) {
#if defined(DEVICE_TLORA_PAGER_TFT)
        // One axis: the wheel steps button to button.
        if (k == KEY_SCROLL_UP)      k = KEY_PREV_CHAN;
        else if (k == KEY_SCROLL_DN) k = KEY_NEXT_CHAN;
#endif
        if (k == KEY_SCROLL_UP || k == KEY_PAGE_UP) cfgGridStep(-1, 0);
        else if (k == KEY_SCROLL_DN || k == KEY_PAGE_DN) cfgGridStep(1, 0);
        else if (k == KEY_PREV_CHAN) cfgGridStep(0, -1);
        else if (k == KEY_NEXT_CHAN || k == KEY_TAB) cfgGridStep(0, 1);
        else if (k == KEY_ENTER || k == KEY_ROLLER) cfgOpenSection(s_cfgGridSelection);
    } else if (k == KEY_SCROLL_UP) {
        s_cfgSelection = setStepSelection(s_cfgSelection, -1);
        refreshCfgSelection();
    } else if (k == KEY_SCROLL_DN || k == KEY_TAB) {
        s_cfgSelection = setStepSelection(s_cfgSelection, 1);
        refreshCfgSelection();
    } else if (k == KEY_PAGE_UP || k == KEY_PAGE_DN) {
        const int dir = (k == KEY_PAGE_UP) ? -1 : 1;
        for (int i = 0; i < 6; i++) s_cfgSelection = setStepSelection(s_cfgSelection, dir);
        refreshCfgSelection();
    } else if (k == KEY_PREV_CHAN || k == KEY_NEXT_CHAN) {
        setAdjustRow(s_cfgSelection, k == KEY_NEXT_CHAN ? 1 : -1);
    } else if (k == KEY_ENTER || k == KEY_ROLLER) {
        setActivateRow(s_cfgSelection);
    }
    return true;
}

// Once per loop pass: the Wi-Fi scan, the firmware update check and install,
// and the rows that follow live state (Wi-Fi link, web config address).
static void serviceSettings(uint32_t now) {
    serviceWifiScan(now);
    serviceOta(now);
    if (s_cfgModal && (uint32_t)(now - s_setRefreshMs) >= 1000UL) {
        s_setRefreshMs = now;
        refreshCfgRows();
    }
}

// ── Help ─────────────────────────────────────────────────────────────────────
// About borrows Help's screen (and so its key routing); these are its extras.
static bool s_legendIsAbout = false;
static uint16_t *s_aboutQrBuf[3] = {};

static void closeLegendModal() {
    lvObjDeleteSafe(s_legendModal);
    s_legendModal = nullptr;
    s_legendScroll = nullptr;
    s_legendIsAbout = false;
    for (auto &b : s_aboutQrBuf) {
        heap_caps_free(b);
        b = nullptr;
    }
}

static void legendAddText(const char *text, const lv_font_t *font, lv_color_t color) {
    lv_obj_t *lbl = lv_label_create(s_legendScroll);
    lv_obj_set_width(lbl, lv_pct(100));
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    lv_label_set_text(lbl, text);
}

static void onLegendPressed(lv_event_t *e) {
    LV_UNUSED(e);
    const bool about = s_legendIsAbout;
    closeLegendModal();
    if (about) reopenCfgModal();
}

// Help's full-screen frame: header, then a body that scrolls. About uses it too.
static bool openLegendFrame(const char *title) {
    if (s_legendModal && !lvObjAlive(s_legendModal)) closeLegendModal();
    if (!s_rootScreen || s_legendModal) return false;
    if (s_composeModal) closeComposePrompt();
    if (s_pickMenuModal) closePickMenu();
    closeChannelActionsModal();
    if (s_cfgModal) closeCfgModal();
    if (s_nodesModal) closeNodesModal();
    closeHomeDashboard();

    s_legendModal = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_legendModal, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_align(s_legendModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_legendModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_legendModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_legendModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_legendModal, 0, 0);
    lv_obj_set_style_radius(s_legendModal, 0, 0);
    lv_obj_set_style_pad_all(s_legendModal, 4, 0);
    lv_obj_set_style_pad_row(s_legendModal, 4, 0);
    lv_obj_set_flex_flow(s_legendModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_legendModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_add_flag(s_legendModal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_legendModal, onLegendPressed, LV_EVENT_CLICKED, nullptr);

    buildScreenHeader(s_legendModal, title);

    // The body scrolls, not the screen, so the header stays put.
    s_legendScroll = lv_obj_create(s_legendModal);
    lv_obj_remove_style_all(s_legendScroll);
    lv_obj_set_width(s_legendScroll, lv_pct(100));
    lv_obj_set_flex_grow(s_legendScroll, 1);
    lv_obj_add_flag(s_legendScroll, LV_OBJ_FLAG_SCROLLABLE);
    setupVScroll(s_legendScroll);
    lv_obj_set_scrollbar_mode(s_legendScroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_right(s_legendScroll, kListPadRight, 0);
    lv_obj_set_style_width(s_legendScroll, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_legendScroll, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_legendScroll, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_row(s_legendScroll, 4, 0);
    lv_obj_set_flex_flow(s_legendScroll, LV_FLEX_FLOW_COLUMN);
    return true;
}

static lv_color_t legendBodyColor() {
    return s_cfg.uiMode == UI_MODE_LIGHT ? lv_color_hex(0x13233D) : lv_color_hex(0xD9E8FF);
}

static lv_color_t legendHeadColor() {
    return s_cfg.uiMode == UI_MODE_LIGHT ? lv_color_hex(0xB02F62) : lv_color_hex(0xFF9DB8);
}

static void openLegendModal() {
    if (!openLegendFrame(TR("Help"))) return;
    const lv_color_t bodyColor = legendBodyColor();
    const lv_color_t headColor = legendHeadColor();

    const lv_font_t *font = &lv_font_montserrat_12;
    legendAddText(TR("Keys"), &lv_font_montserrat_14, headColor);
    legendAddText(TR("H  Home          C  Chat\n"
                     "N  Contacts      F  Settings\n"
                     "A  Channel actions\n"
                     "L  Tools         P  Help\n"
                     "Space  Write a message\n"
                     "E  Emoji (in chat)\n"
                     "Enter  Pick / reply to the highlighted message\n"
                     "Bksp  Back"),
                  font, bodyColor);
    legendAddText(TR("Quick settings"), &lv_font_montserrat_14, headColor);
    legendAddText(quickSettingsHelpText(), font, bodyColor);
#if defined(DEVICE_CARDPUTER_ZERO)
    legendAddText(TR("Outside text boxes, the number row:\n"
                     "1 Home  2 Chat  3 Contacts\n"
                     "4 Tools  5 Settings  6 Quick settings  0 Help\n"
                     "Esc  Back; twice, Home; held, quit"),
                  font, bodyColor);
#endif
#if defined(DEVICE_TDISPLAY_P4)
    legendAddText(TR("With the clip-on keyboard:\n"
                     "F1 Home  F2 Chat  F3 Contacts\n"
                     "F4 Tools  F5 Settings  F6 Quick settings\n"
                     "F10 Help\n"
                     "F7 Keyboard light  F11 Its brightness"),
                  font, bodyColor);
    legendAddText(TR("BOOT  Tap: screen off. Hold: unlock"), font, bodyColor);
#endif
#if defined(DEVICE_TDECK_PRO)
    legendAddText(TR("J / K or Alt+E / Alt+X  Up / down\n"
                     "Alt+S / Alt+F  Left / right\n"
                     "Alt+Q  Esc   Alt+B  Keyboard light\n"
                     "Hold Space or BOOT  Screen off / on"),
                  font, bodyColor);
#endif
    legendAddText(TR("In Contacts"), &lv_font_montserrat_14, headColor);
    legendAddText(TR("D  Message   P  Path   R  Reset path\n"
                     "F  Favourite   L  Locate   X  Delete\n"
                     "T  Telemetry   I  Log in (repeaters, rooms)\n"
                     "M  Map   G  Location (GPS, sharing)"),
                  font, bodyColor);
    legendAddText(TR("Sent message marks"), &lv_font_montserrat_14, headColor);
    legendAddText(TR("...  Waiting for an acknowledgement\n"
                     "[A]  Delivered: the other node acknowledged it\n"
                     "!  Not acknowledged after every retry\n"
                     "Channel messages are not acknowledged."),
                  font, bodyColor);
    legendAddText(TR("Settings"), &lv_font_montserrat_14, headColor);
    legendAddText(TR("Up/Down choose a row, Enter changes it, Left/Right step a value. "
                     "Radio settings take effect at once and must match your mesh."),
                  font, bodyColor);
    char ver[64];
    snprintf(ver, sizeof ver, "Camillia for MeshCore %s", APP_VERSION);
    legendAddText(ver, &lv_font_montserrat_10, bodyColor);
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(s_legendModal, HELTEC_NAV_LEGEND);
#endif
}

// ── About ────────────────────────────────────────────────────────────────────
// Device-side quiet zone, in modules: the page's white canvas adds it.
static constexpr int kAboutQrQuietDev = 2;

// One QR code and its address under it. The modules come from about_qr_data.h
// (tools/gen_about_qr.py), drawn black on white at a whole number of pixels
// each so they stay sharp. Without memory for the canvas only the address shows.
static void aboutAddQr(lv_obj_t *parent, int slot, const AboutQrCode &q, int scale, int colW,
                       lv_color_t textColor) {
    lv_obj_t *col = lv_obj_create(parent);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, colW, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(col, 3, 0);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_CLICKABLE);

    // The canvas buffer is in LVGL's pixels, which the shim cannot scale.
    scale *= UI_COORD_SCALE;
    const int px = (q.size + 2 * kAboutQrQuietDev) * scale;
    uint16_t *buf = (uint16_t *)setAlloc((size_t)px * px * sizeof(uint16_t));
    if (buf) {
        s_aboutQrBuf[slot] = buf;
        // White and black are the same in either RGB565 byte order.
        for (int i = 0; i < px * px; i++) buf[i] = 0xFFFF;
        for (int my = 0; my < q.size; my++) {
            for (int mx = 0; mx < q.size; mx++) {
                if (!aboutQrModule(q, mx, my)) continue;
                const int x0 = (mx + kAboutQrQuietDev) * scale, y0 = (my + kAboutQrQuietDev) * scale;
                for (int y = y0; y < y0 + scale; y++) {
                    for (int x = x0; x < x0 + scale; x++) buf[y * px + x] = 0x0000;
                }
            }
        }
        lv_obj_t *cv = lv_canvas_create(col);
        lv_canvas_set_buffer(cv, buf, px, px, LV_COLOR_FORMAT_RGB565);
    }

    lv_obj_t *url = lv_label_create(col);
    lv_obj_set_width(url, colW);
    lv_obj_set_style_text_font(url, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(url, textColor, 0);
    lv_obj_set_style_text_align(url, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(url, LV_LABEL_LONG_WRAP);
    lv_label_set_text(url, q.url);
}

// Read-only: who made this and where to find more. Closes back to Settings.
static void openAboutModal() {
    if (!openLegendFrame(TR("About"))) return;
    s_legendIsAbout = true;
    const lv_color_t bodyColor = legendBodyColor();
    const lv_color_t headColor = legendHeadColor();

    legendAddText(kAboutName, &lv_font_montserrat_14, headColor);
    legendAddText(APP_VERSION, &lv_font_montserrat_12, bodyColor);
    legendAddText(mcBoardName(), &lv_font_montserrat_12, bodyColor);
    char madeBy[96];
    snprintf(madeBy, sizeof madeBy, TR(kAboutMadeBy), kAboutAuthor);
    legendAddText(madeBy, &lv_font_montserrat_12, bodyColor);
    legendAddText(TR(kAboutBio), &lv_font_montserrat_12, bodyColor);

    // The scroll body's width: the screen less the frame's padding and the
    // scrollbar gutter (openLegendFrame()).
    const int bodyW = navContentW() - 2 * 4 - 6;
    const int mods = (kAboutQrSite.size > kAboutQrGithub.size ? kAboutQrSite.size
                                                              : kAboutQrGithub.size) +
                     2 * kAboutQrQuietDev;
    auto scaleFor = [&](int w) {
        const int sc = w / mods;
        return sc < 1 ? 1 : (sc > 4 ? 4 : sc);
    };
    const int halfW = (bodyW - 8) / 2;
    const bool side = aboutQrSideBySide(bodyW, mods * scaleFor(halfW));
    const int colW = side ? halfW : bodyW;
    const int scale = scaleFor(colW);

    lv_obj_t *row = lv_obj_create(s_legendScroll);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, side ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(row, 4, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_style_pad_row(row, 8, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    aboutAddQr(row, 0, kAboutQrSite, scale, colW, bodyColor);
    aboutAddQr(row, 1, kAboutQrGithub, scale, colW, bodyColor);

    legendAddText(TR(kAboutThanksTitle), &lv_font_montserrat_14, headColor);
    legendAddText(TR(kAboutThanks), &lv_font_montserrat_12, bodyColor);
    aboutAddQr(s_legendScroll, 2, kAboutQrWadamesh, scale, bodyW, bodyColor);
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(s_legendModal, HELTEC_NAV_LEGEND);
#endif
}

// Up/down scroll Help; any other key closes it.
static bool handleLegendKey(int k) {
    if (!s_legendModal) return false;
    if (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN || k == KEY_PAGE_UP || k == KEY_PAGE_DN) {
        const int step = (k == KEY_PAGE_UP || k == KEY_PAGE_DN) ? 120 : 40;
        const int dy = (k == KEY_SCROLL_UP || k == KEY_PAGE_UP) ? step : -step;
        if (s_legendScroll) lv_obj_scroll_by_bounded(s_legendScroll, 0, dy, LV_ANIM_OFF);
        return true;
    }
    const bool about = s_legendIsAbout;
    closeLegendModal();
    if (k == 'h' || k == 'H') openHomeDashboard();
    else if (about) reopenCfgModal();   // back to Settings, About still selected
    return true;
}
