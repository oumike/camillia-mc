// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: Quick settings, five tiles that drop from the top of
// the screen, their "Replace with..." picker, and the swipe.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

#include "quick_toggles.h"

LV_FONT_DECLARE(lv_font_quick_icons_24);
LV_FONT_DECLARE(lv_font_quick_icons_48);
LV_FONT_DECLARE(lv_font_quick_icons_eink_24);

// The icon face for a tile this wide.
static const lv_font_t *quickIconFont(int32_t tile) {
#if defined(DEVICE_TDECK_PRO)
    LV_UNUSED(tile);
    return &lv_font_quick_icons_eink_24;
#else
    // Not a face ui_coord_shim.h doubles, so it is picked in panel pixels.
    return (UI_COORD_SCALE > 1 || tile >= 64) ? &lv_font_quick_icons_48 : &lv_font_quick_icons_24;
#endif
}

// How far down from the top edge a press may start and still count as the
// start of the swipe that opens the panel. Same width as the drawer's edge.
static constexpr int32_t kQuickPanelEdgePx = 18;

// ── What each tile is ────────────────────────────────────────────────────────
// A tile is a Settings row by another name: it is there where its row is, and a
// tap runs the row's own action unless `run` says otherwise.
struct QuickToggleUi {
    uint8_t     id;          // qtog::Id; checked against the index below
    const char *glyph;       // UTF-8 Font Awesome codepoint (tools/gen_quick_icons.py)
    const char *name;        // TR_NOOP: the picker, and the status line
    SetRowId    row;
    void      (*run)();      // instead of the row's action
    bool      (*isOn)();     // nullptr: an action, never lit
    bool      (*blocked)();  // drawn faded; a tap still says why
};

static McMeshOpts quickOpts() {
    McMeshOpts o;
    the_mesh.meshOpts(o);
    return o;
}
static bool quickNoRadio() { return !s_radioReady; }
static bool quickWifiHeld() { return s_powerWifiHold; }
static bool quickRepeatBlocked() { return !quickOpts().client_repeat && !the_mesh.repeatAllowedHere(); }

// The row's menu offers turning it off; a tile just does it.
static void quickToggleWebCfg() {
    if (webCfgRunning()) onWebCfgMenuPicked(2);
    else                 activateWebCfgRow();
}

// Alt+B and F7's switch, which has no row of its own.
static void quickToggleKbLight() {
#if defined(DEVICE_TDECK_PRO)
    toggleTdeckProKeyboardBacklight();
#elif defined(DEVICE_TDISPLAY_P4)
    s_cfg.kbBacklightEnabled = !s_cfg.kbBacklightEnabled;
    markConfigDirty();
    kbLightApplyResting();
#endif
}

static constexpr QuickToggleUi kQuickToggles[qtog::COUNT] = {
    {qtog::WIFI, "\xEF\x87\xAB", TR_NOOP("Wi-Fi"), SET_WIFI, nullptr,
     [] { return (bool)s_cfg.wifiEnabled; }, quickWifiHeld},
    {qtog::BLUETOOTH, "\xEF\x8A\x94", TR_NOOP("Bluetooth"), SET_BLE, nullptr,
     mcCompanionBleOn, quickNoRadio},
    {qtog::GPS, "\xEF\x84\xA4", TR_NOOP("GPS"), SET_GPS, nullptr,
     [] { return the_mesh.gpsEnabled(); }, nullptr},
    {qtog::WEB_CONFIG, "\xEF\x82\xAC", TR_NOOP("Web config"), SET_WEBCFG, quickToggleWebCfg,
     webCfgRunning, quickWifiHeld},
    {qtog::GLOBAL, "\xEF\x95\xBD", TR_NOOP("Global channel"), SET_GLOBAL, nullptr,
     [] { return the_mesh.globalEnabled(); }, nullptr},
    {qtog::SHARE_LOCATION, "\xEF\x8F\x85", TR_NOOP("Share location"), SET_SHARE, nullptr,
     [] { return the_mesh.shareLocation(); }, nullptr},
    {qtog::MUTE_ALERTS, "\xEF\x87\xB6", TR_NOOP("Mute alerts"), SET_ALERT_MUTE, nullptr,
     [] { return cfgAlertMuted(s_cfg.msgAlertSound); }, nullptr},
    {qtog::KB_BLINK, "\xEF\x83\xAB", TR_NOOP("Keyboard blink"), SET_KB_BLINK, nullptr,
     [] { return (bool)s_cfg.kbBlinkEnabled; }, nullptr},
    {qtog::STARTUP_SOUND, "\xEF\x80\x81", TR_NOOP("Startup sound"), SET_STARTUP_SOUND, nullptr,
     [] { return (bool)s_cfg.splashMelodyEnabled; }, nullptr},
    {qtog::NAV_BAR, "\xEF\x83\x89", TR_NOOP("Nav bar"), SET_NAV_BAR, nullptr,
     [] { return (bool)s_cfg.navBarEnabled; }, nullptr},
    {qtog::CHANNEL_PANEL, "\xEF\x83\x9B", TR_NOOP("Channel panel"), SET_CHAN_PANEL, nullptr,
     [] { return cfgChannelPanelLocked(s_cfg); }, nullptr},
    {qtog::RX_BOOST, "\xEF\x94\x99", TR_NOOP("RX boosted gain"), SET_RX_BOOST, nullptr,
     [] { return quickOpts().rx_boost; }, nullptr},
    {qtog::CLIENT_REPEAT, "\xEF\x81\xB9", TR_NOOP("Client repeat"), SET_REPEAT, nullptr,
     [] { return quickOpts().client_repeat; }, quickRepeatBlocked},
    {qtog::OVERWRITE_OLDEST, "\xEF\x86\xB8", TR_NOOP("Overwrite oldest"), SET_AA_OVERWRITE, nullptr,
     [] { return (quickOpts().autoadd_config & MC_AUTOADD_OVERWRITE) != 0; }, nullptr},
    {qtog::USB_COMPANION, "\xEF\x8A\x87", TR_NOOP("USB companion"), SET_USB_COMP, nullptr,
     mcCompanionUsbOn, quickNoRadio},
    {qtog::OTA_BOOT_CHECK, "\xEF\x80\xA1", TR_NOOP("Check on boot"), SET_OTA_BOOT, nullptr,
     otaBootCheckEnabled, nullptr},
    {qtog::KEYBOARD_LIGHT, "\xEF\x84\x9C", TR_NOOP("Keyboard light"), SET_KB_TIMEOUT, quickToggleKbLight,
     [] { return (bool)s_cfg.kbBacklightEnabled; }, nullptr},
    {qtog::SEND_ADVERT, "\xEF\x82\xA1", TR_NOOP("Send advert"), SET_ADVERT, nullptr,
     nullptr, nullptr},
    {qtog::HIGH_POWER, "\xEF\x83\xA7", TR_NOOP("High power"), SET_HIGH_POWER, nullptr,
     [] { return the_mesh.pagerHighPower(); }, nullptr},
};

static constexpr bool quickTogglesInOrder() {
    for (int i = 0; i < qtog::COUNT; i++) {
        if (kQuickToggles[i].id != i) return false;
    }
    return true;
}
static_assert(quickTogglesInOrder(), "kQuickToggles must list every qtog::Id, in order");

// The row's index, or -1 where this board does not have it.
static int quickRowIndex(SetRowId row) {
    for (int i = 0; i < kSetRowCount; i++) {
        if (kSetRows[i].id == row) return setRowShown(row) ? i : -1;
    }
    return -1;
}

// ── Which tiles this board has ───────────────────────────────────────────────
// Worked out when the panel opens: sanitizeSlots() and pickerCandidates() want
// a plain function, and it does not change while the panel is up.
static bool s_qsSupported[qtog::COUNT] = {};

static bool quickToggleSupported(uint8_t id) {
    return id < qtog::COUNT && s_qsSupported[id];
}

static void quickToggleComputeSupport() {
    for (int id = 0; id < qtog::COUNT; id++) s_qsSupported[id] = quickRowIndex(kQuickToggles[id].row) >= 0;
#if !defined(DEVICE_TDECK_PRO) && !defined(DEVICE_TDISPLAY_P4)
    s_qsSupported[qtog::KEYBOARD_LIGHT] = false;   // no switch: its brightness has Off
#endif
}

// The Help screen's lines on it.
static const char *quickSettingsHelpText() {
#if defined(DEVICE_TLORA_PAGER_TFT)
    return TR("Symbol+Space  Open or close\nEnter  Switch the tile   R  Replace it");
#elif defined(DEVICE_M9)
    return TR("Map button  Open or close\nEnter  Switch the tile   R  Replace it");
#elif defined(DEVICE_CARDPUTER_ZERO)
    return TR("6  Open or close\nEnter  Switch the tile   R  Replace it");
#elif defined(DEVICE_TANMATSU)
    return TR("Purple diamond key or Alt+Q  Open or close\nEnter  Switch the tile   R  Replace it");
#elif defined(DEVICE_TDECK) || defined(DEVICE_MESH_DECK)
    return TR("Alt+Q, or swipe down from the top edge\nEnter or tap  Switch the tile\n"
              "R or hold  Replace it");
#else
    return TR("Swipe down from the top edge\nTap  Switch the tile   Hold  Replace it");
#endif
}

// ── Panel state ──────────────────────────────────────────────────────────────
static lv_obj_t *s_qsBackdrop = nullptr;   // full screen, on lv_layer_top()
static lv_obj_t *s_qsPanel = nullptr;
static lv_obj_t *s_qsTiles[qtog::kSlots] = {};
static lv_obj_t *s_qsTileIcons[qtog::kSlots] = {};
static lv_obj_t *s_qsStatus = nullptr;
// Above the tiles: this node's name, the clock and the date.
static lv_obj_t *s_qsName = nullptr;
static lv_obj_t *s_qsTime = nullptr;
static lv_obj_t *s_qsDate = nullptr;
static int32_t s_qsClockKey = -1;   // the minute shown, so a refresh redraws only on change
// What each tile was last drawn as (on / disabled / focused), so the periodic
// refresh restyles only the tiles that moved -- a repaint per poll would be a
// visible flash on the e-paper board.
static uint8_t s_qsTileDrawn[qtog::kSlots] = {};
static int s_qsFocus = 0;
// What the panel shows: s_cfg.quickToggles with anything this board cannot run
// right now swapped out. A copy, so a choice whose support depends on hardware
// present at runtime is not overwritten by an unrelated save while it is away.
static uint8_t s_qsSlots[qtog::kSlots] = {};

// The picker ("Replace with..."), above the panel.
static lv_obj_t *s_qsPickerBackdrop = nullptr;
static lv_obj_t *s_qsPickerList = nullptr;
static lv_obj_t *s_qsPickerRows[qtog::COUNT] = {};
static uint8_t s_qsPickerIds[qtog::COUNT] = {};
static int s_qsPickerCount = 0;
static int s_qsPickerSel = 0;
static int s_qsPickerSlot = -1;

static constexpr uint8_t kQsDrawnOn = 1u << 0;
static constexpr uint8_t kQsDrawnDisabled = 1u << 1;
static constexpr uint8_t kQsDrawnFocus = 1u << 2;
static constexpr uint8_t kQsDrawnStale = 0xFF;

static bool isQuickSettingsOpen() {
    return lvObjValid(s_qsBackdrop);
}

static bool quickPickerOpen() {
    return lvObjValid(s_qsPickerBackdrop);
}

static void quickStyleTile(int slot, bool force) {
    lv_obj_t *tile = s_qsTiles[slot];
    if (!lvObjValid(tile)) return;
    const uint8_t id = s_qsSlots[slot];
    const QuickToggleUi *t = (id < qtog::COUNT) ? &kQuickToggles[id] : nullptr;
    const bool usable = t && quickToggleSupported(id);
    const bool on = usable && t->isOn && t->isOn();
    const bool disabled = !usable || (t->blocked && t->blocked());
    const bool focus = (slot == s_qsFocus);
    const uint8_t drawn = (on ? kQsDrawnOn : 0) | (disabled ? kQsDrawnDisabled : 0)
                          | (focus ? kQsDrawnFocus : 0);
    if (!force && s_qsTileDrawn[slot] == drawn) return;
    s_qsTileDrawn[slot] = drawn;

    const lv_color_t accent = lvColorFrom565(s_ui.accent);
    lv_obj_set_style_bg_color(tile, on ? accent : lvColorFrom565(s_ui.panelBg), 0);
    lv_obj_set_style_bg_opa(tile, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(tile, accent, 0);
#if defined(DEVICE_TDECK_PRO)
    // 1 bpp: any fade thresholds to white and the tile vanishes. Disabled is a
    // thin border and a struck-through icon instead, drawn at full ink.
    lv_obj_set_style_border_width(tile, disabled ? 1 : 2, 0);
    lv_obj_set_style_opa(tile, LV_OPA_COVER, 0);
    if (lvObjValid(s_qsTileIcons[slot])) {
        lv_obj_set_style_text_decor(s_qsTileIcons[slot],
                                    disabled ? LV_TEXT_DECOR_STRIKETHROUGH : LV_TEXT_DECOR_NONE, 0);
    }
#else
    lv_obj_set_style_border_width(tile, 2, 0);
    lv_obj_set_style_opa(tile, disabled ? LV_OPA_40 : LV_OPA_COVER, 0);
#endif
    // Outside the tile, so it still reads on a tile filled with the accent.
    lv_obj_set_style_outline_color(tile, lvColorFrom565(s_ui.selectAccent), 0);
    lv_obj_set_style_outline_width(tile, focus ? 2 : 0, 0);
    lv_obj_set_style_outline_pad(tile, 2, 0);
    if (lvObjValid(s_qsTileIcons[slot])) {
        lv_label_set_text(s_qsTileIcons[slot], t ? t->glyph : "");
        lv_obj_set_style_text_color(s_qsTileIcons[slot],
                                    lvColorFrom565(on ? s_ui.textOnAccent : s_ui.textMain), 0);
    }
}

// A notice or a menu raised while the panel is open is built on the root screen,
// under it: a tile's own, or a browser asking to be let into the web config.
// serviceQuickSettings() moves it above the panel, and the panel hands it back
// when it closes.
static lv_obj_t *quickDialog() {
    if (lvObjValid(s_cfgActionMsgBackdrop)) return s_cfgActionMsgBackdrop;
    if (lvObjValid(s_pickMenuModal)) return s_pickMenuModal;
    return nullptr;
}

static void quickDialogsTo(lv_obj_t *parent) {
    // The notice last: it goes over a menu.
    lv_obj_t *const dialogs[] = {s_pickMenuModal, s_cfgActionMsgBackdrop};
    for (lv_obj_t *d : dialogs) {
        if (parent && lvObjValid(d) && lv_obj_get_parent(d) != parent) lv_obj_set_parent(d, parent);
    }
}

// Sets the clock and date, only when the minute has moved: the panel is
// refreshed several times a second, and on e-paper every redraw is a refresh.
static void quickUpdateClock(bool force) {
    if (!lvObjValid(s_qsTime) || !lvObjValid(s_qsDate)) return;
    const time_t now = time(nullptr);
    const int32_t key = (now >= kClockSetEpoch) ? (int32_t)(now / 60) : 0;
    if (!force && key == s_qsClockKey) return;
    s_qsClockKey = key;

    char timeText[LIVE_CLOCK_BUF] = "--:--";
    char dateText[48];
    snprintf(dateText, sizeof(dateText), "%s", TR("Date unavailable"));
    if (key != 0) {
        struct tm lt;
        localtime_r(&now, &lt);
        liveFormatClock(lt, timeText, sizeof(timeText));
        glanceFormatDate(lt, dateText, sizeof(dateText));
    }
    lv_label_set_text(s_qsTime, timeText);
    lv_label_set_text(s_qsDate, dateText);
}

// Once per loop pass; costs nothing while the panel is closed.
static void serviceQuickSettings() {
    if (!isQuickSettingsOpen()) return;
    quickDialogsTo(lv_layer_top());
    static uint32_t s_polledMs = 0;
    const uint32_t nowMs = millis();
    if ((uint32_t)(nowMs - s_polledMs) < 250) return;
    s_polledMs = nowMs;
    quickUpdateClock(false);
    for (int i = 0; i < qtog::kSlots; i++) quickStyleTile(i, false);
}

// With nothing to say it names the keys on the boards with no touch screen,
// where nothing else on the panel shows how it is worked.
static void quickSetStatus(const char *text) {
    if (!lvObjValid(s_qsStatus)) return;
    if (!text) text = "";
#if !HAS_TOUCH
    if (!text[0]) text = TR("Enter=Switch  R=Replace  Bksp=Close");
#endif
    lv_label_set_text(s_qsStatus, text);
}

static void closeQuickPicker() {
    if (lvObjValid(s_qsPickerBackdrop)) lv_obj_del(s_qsPickerBackdrop);
    s_qsPickerBackdrop = nullptr;
    s_qsPickerList = nullptr;
    s_qsPickerCount = 0;
    s_qsPickerSlot = -1;
}

static void closeQuickSettings() {
    closeQuickPicker();
    // Under whatever comes next, such as the lock screen, and still to be answered.
    if (isQuickSettingsOpen()) quickDialogsTo(s_rootScreen);
    if (lvObjValid(s_qsBackdrop)) lv_obj_del(s_qsBackdrop);   // takes its animation with it
    s_qsBackdrop = nullptr;
    s_qsPanel = nullptr;
    s_qsStatus = nullptr;
    s_qsName = nullptr;
    s_qsTime = nullptr;
    s_qsDate = nullptr;
    s_qsClockKey = -1;
    for (int i = 0; i < qtog::kSlots; i++) {
        s_qsTiles[i] = nullptr;
        s_qsTileIcons[i] = nullptr;
    }
}

// Runs one tile, through its Settings row where it has one.
static void quickToggleTap(int slot) {
    if (slot < 0 || slot >= qtog::kSlots || quickDialog()) return;
    const uint8_t id = s_qsSlots[slot];
    if (!quickToggleSupported(id)) return;
    const QuickToggleUi &t = kQuickToggles[id];

    if (t.run) t.run();
    else       setActivateRow(quickRowIndex(t.row));
    // The nav bar and channel panel rows rebuild the UI and reopen Settings.
    if (!s_cfgModal) s_uiRebuildReopenCfg = false;

    if (quickDialog() || !t.isOn) {
        quickSetStatus("");   // the dialog says it
    } else {
        char line[96];
        snprintf(line, sizeof(line), "%s: %s", TR(t.name), t.isOn() ? TR("On") : TR("Off"));
        quickSetStatus(line);
    }
    serviceQuickSettings();
    quickStyleTile(slot, false);
}

// ── Picker ───────────────────────────────────────────────────────────────────
static void quickPickerPaint() {
    for (int i = 0; i < s_qsPickerCount; i++) {
        lv_obj_t *row = s_qsPickerRows[i];
        if (!lvObjValid(row)) continue;
        const bool sel = (i == s_qsPickerSel);
        lv_obj_set_style_bg_color(row, lvColorFrom565(sel ? s_ui.selectBg : s_ui.panelAlt), 0);
        lv_obj_set_style_border_width(row, sel ? 2 : 0, 0);
        lv_obj_set_style_border_color(row, lvColorFrom565(s_ui.selectAccent), 0);
    }
    if (s_qsPickerSel >= 0 && s_qsPickerSel < s_qsPickerCount && lvObjValid(s_qsPickerRows[s_qsPickerSel])) {
        lv_obj_scroll_to_view(s_qsPickerRows[s_qsPickerSel], LV_ANIM_OFF);
    }
}

static void quickPickerChoose(int idx) {
    if (idx < 0 || idx >= s_qsPickerCount || s_qsPickerSlot < 0 || s_qsPickerSlot >= qtog::kSlots) {
        closeQuickPicker();
        return;
    }
    const int slot = s_qsPickerSlot;
    // The whole shown set is saved, substitutes included: the user has now
    // arranged the panel as it stands.
    s_qsSlots[slot] = s_qsPickerIds[idx];
    memcpy(s_cfg.quickToggles, s_qsSlots, sizeof(s_cfg.quickToggles));
    markConfigDirty();
    closeQuickPicker();
    quickSetStatus("");
    s_qsFocus = slot;
    for (int i = 0; i < qtog::kSlots; i++) quickStyleTile(i, true);
}

static void onQuickPickerRowClicked(lv_event_t *e) {
    quickPickerChoose((int)(intptr_t)lv_event_get_user_data(e));
}

static void onQuickPickerBackdropClicked(lv_event_t *e) {
    if (lv_event_get_target(e) != s_qsPickerBackdrop) return;   // a row, bubbling
    closeQuickPicker();
}

static void openQuickPicker(int slot) {
    if (!isQuickSettingsOpen() || slot < 0 || slot >= qtog::kSlots || quickDialog()) return;
    closeQuickPicker();
    s_qsPickerCount = qtog::pickerCandidates(s_qsSlots, quickToggleSupported,
                                            s_qsPickerIds, qtog::COUNT);
    if (s_qsPickerCount <= 0) {
        quickSetStatus(TR("Nothing else to add"));
        return;
    }
    // Alphabetical by the shown (translated) name, not by stored id.
    for (int i = 1; i < s_qsPickerCount; i++) {
        const uint8_t id = s_qsPickerIds[i];
        int j = i - 1;
        while (j >= 0 && strcasecmp(TR(kQuickToggles[s_qsPickerIds[j]].name),
                                    TR(kQuickToggles[id].name)) > 0) {
            s_qsPickerIds[j + 1] = s_qsPickerIds[j];
            j--;
        }
        s_qsPickerIds[j + 1] = id;
    }
    s_qsPickerSlot = slot;
    s_qsPickerSel = 0;

    const int screenW = lv_disp_get_hor_res(NULL);
    const int screenH = lv_disp_get_ver_res(NULL);
    int modalW = screenW - 28;
    if (modalW > 320) modalW = 320;
    if (modalW < 160) modalW = screenW - 8;
#if defined(DEVICE_TLORA_PAGER_TFT) || defined(DEVICE_TDECK)
    const lv_font_t *nameFont = &lv_font_montserrat_14;
#else
    const lv_font_t *nameFont = &lv_font_montserrat_12;
#endif

    s_qsPickerBackdrop = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_qsPickerBackdrop);
    lv_obj_set_size(s_qsPickerBackdrop, screenW, screenH);
    lv_obj_add_flag(s_qsPickerBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_qsPickerBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_qsPickerBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_qsPickerBackdrop, LV_OPA_40, 0);
    lv_obj_add_event_cb(s_qsPickerBackdrop, onQuickPickerBackdropClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *modal = lv_obj_create(s_qsPickerBackdrop);
    lv_obj_set_width(modal, modalW);
    lv_obj_set_height(modal, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(modal, screenH - 16, 0);
    lv_obj_align(modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(modal, lvColorFrom565(s_ui.panelBg), 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(modal, 1, 0);
    lv_obj_set_style_border_color(modal, lvColorFrom565(s_ui.dividerHi), 0);
    lv_obj_set_style_pad_all(modal, 6, 0);
    lv_obj_set_style_pad_row(modal, 4, 0);
    lv_obj_set_flex_flow(modal, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *title = lv_label_create(modal);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(title, lvColorFrom565(s_ui.textMain), 0);
#if HAS_TOUCH
    lv_label_set_text(title, TR("Replace with..."));
#else
    lv_label_set_text(title, TR("Replace with...  Enter=Pick  Bksp=Back"));
#endif

    s_qsPickerList = lv_obj_create(modal);
    lv_obj_remove_style_all(s_qsPickerList);
    lv_obj_set_width(s_qsPickerList, lv_pct(100));
    // No flex_grow: the modal is content-sized, so a growing list has no free
    // height to grow into and collapses to nothing.
    lv_obj_set_height(s_qsPickerList, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(s_qsPickerList, screenH - 50, 0);
    lv_obj_set_flex_flow(s_qsPickerList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_qsPickerList, 2, 0);
    lv_obj_set_scroll_dir(s_qsPickerList, LV_DIR_VER);

    for (int i = 0; i < s_qsPickerCount; i++) {
        const QuickToggleUi &t = kQuickToggles[s_qsPickerIds[i]];
        lv_obj_t *row = lv_obj_create(s_qsPickerList);
        lv_obj_remove_style_all(row);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_all(row, 4, 0);
        lv_obj_set_style_pad_column(row, 8, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(row, onQuickPickerRowClicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *icon = lv_label_create(row);
        lv_obj_set_style_text_font(icon, quickIconFont(0), 0);
        lv_obj_set_style_text_color(icon, lvColorFrom565(s_ui.textMain), 0);
        lv_obj_set_width(icon, 30);
        lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(icon, t.glyph);

        lv_obj_t *name = lv_label_create(row);
        lv_obj_set_flex_grow(name, 1);
        lv_obj_set_style_text_font(name, nameFont, 0);
        lv_obj_set_style_text_color(name, lvColorFrom565(s_ui.textMain), 0);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_label_set_text(name, TR(t.name));
        s_qsPickerRows[i] = row;
    }
    quickPickerPaint();
}

// ── Panel ────────────────────────────────────────────────────────────────────
static void onQuickTileEvent(lv_event_t *e) {
    const int slot = (int)(intptr_t)lv_event_get_user_data(e);
    const lv_event_code_t code = lv_event_get_code(e);
    if (slot < 0 || slot >= qtog::kSlots) return;
    if (s_qsFocus != slot) {
        const int prev = s_qsFocus;
        s_qsFocus = slot;
        quickStyleTile(prev, false);
        quickStyleTile(slot, false);
    }
    if (code == LV_EVENT_LONG_PRESSED) {
        openQuickPicker(slot);
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        quickToggleTap(slot);
    }
}

static void onQuickBackdropClicked(lv_event_t *e) {
    if (lv_event_get_target(e) != s_qsBackdrop) return;   // the panel, bubbling
    if (!quickDialog()) closeQuickSettings();
}

static void quickPanelSlideExec(void *obj, int32_t v) {
    lv_obj_set_y((lv_obj_t *)obj, v);
}

static void openQuickSettings() {
    if (isQuickSettingsOpen() || s_lockScreenActive || s_screenAsleep) return;
    if (s_onbStep != ONB_OFF) return;   // first-time setup has the whole screen
    if (quickDialog()) return;          // it is waiting for an answer
#if defined(DEVICE_TDISPLAY_P4)
    if (kbLandscapePromptUp()) return;
#endif

    quickToggleComputeSupport();
    // Fixed up in the panel's own copy; s_cfg is written (and saved) only when
    // the user picks a replacement, so opening the panel changes nothing kept.
    memcpy(s_qsSlots, s_cfg.quickToggles, sizeof(s_qsSlots));
    qtog::sanitizeSlots(s_qsSlots, quickToggleSupported);

    const int32_t screenW = lv_disp_get_hor_res(NULL);
    const int32_t screenH = lv_disp_get_ver_res(NULL);
    constexpr int32_t kPad = 6;
    constexpr int32_t kGap = 6;
    constexpr int32_t kStatusH = 16;

    // Top to bottom: node name, clock, date, then the tiles near the bottom
    // with the status line under them. Faces scale with the screen's height.
    const lv_font_t *nameFont = &lv_font_montserrat_14;
    const lv_font_t *timeFont = &lv_font_montserrat_20;
    const lv_font_t *dateFont = &lv_font_montserrat_12;
    if (screenH >= 400) {
        nameFont = &lv_font_montserrat_20;
        timeFont = &lv_font_montserrat_40;
        dateFont = &lv_font_montserrat_16;
    } else if (screenH >= 200) {
        nameFont = &lv_font_montserrat_16;
        timeFont = &lv_font_montserrat_28;
        dateFont = &lv_font_montserrat_14;
    }
    const int32_t nameH = lv_font_get_line_height(nameFont);
    const int32_t timeH = lv_font_get_line_height(timeFont);
    const int32_t dateH = lv_font_get_line_height(dateFont);
    const int32_t nameY = kPad;
    const int32_t timeY = nameY + nameH + 2;
    const int32_t dateY = timeY + timeH;
    const int32_t tilesY = dateY + dateH + 2 * kPad;

    int32_t tile = (screenW - 2 * kPad - (qtog::kSlots - 1) * kGap) / qtog::kSlots;
    int32_t byHeight = screenH / 3 - 3 * kPad - kStatusH;
    // Never taller than what is left under the header, so the shade fits.
    const int32_t byRoom = screenH - tilesY - kPad - kStatusH - kPad - 4;
    if (byHeight > byRoom) byHeight = byRoom;
    if (byHeight < 32) byHeight = 32;   // the glyph is 24 px; never smaller than that plus a border
    if (tile > byHeight) tile = byHeight;
    const int32_t statusY = tilesY + tile + kPad;
    const int32_t panelH = statusY + kStatusH + kPad;

    s_qsBackdrop = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_qsBackdrop);
    lv_obj_set_size(s_qsBackdrop, screenW, screenH);
    lv_obj_add_flag(s_qsBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_qsBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_qsBackdrop, onQuickBackdropClicked, LV_EVENT_CLICKED, nullptr);

    s_qsPanel = lv_obj_create(s_qsBackdrop);
    lv_obj_remove_style_all(s_qsPanel);
    lv_obj_set_size(s_qsPanel, screenW, panelH);
    lv_obj_set_pos(s_qsPanel, 0, 0);
    lv_obj_add_flag(s_qsPanel, LV_OBJ_FLAG_CLICKABLE);   // a tap between tiles is not a backdrop tap
    lv_obj_clear_flag(s_qsPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_qsPanel, lvColorFrom565(s_ui.panelBg), 0);
    lv_obj_set_style_bg_opa(s_qsPanel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(s_qsPanel, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(s_qsPanel, 1, 0);
    lv_obj_set_style_border_color(s_qsPanel, lvColorFrom565(s_ui.dividerHi), 0);

    auto headerLabel = [&](const lv_font_t *font, int32_t y, uint16_t color) {
        lv_obj_t *l = lv_label_create(s_qsPanel);
        lv_obj_set_width(l, screenW - 2 * kPad);
        lv_obj_set_pos(l, kPad, y);
        lv_obj_set_style_text_font(l, font, 0);
        lv_obj_set_style_text_color(l, lvColorFrom565(color), 0);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_label_set_text(l, "");
        return l;
    };
    s_qsName = headerLabel(nameFont, nameY, s_ui.textMain);
    char nodeName[32];
    the_mesh.nodeName(nodeName, sizeof(nodeName));
    lv_label_set_text(s_qsName, nodeName[0] ? nodeName : TR("Unknown"));
    s_qsTime = headerLabel(timeFont, timeY, s_ui.textMain);
    s_qsDate = headerLabel(dateFont, dateY, s_ui.textDim);
    quickUpdateClock(true);
    const int32_t rowW = qtog::kSlots * tile + (qtog::kSlots - 1) * kGap;
    const int32_t x0 = (screenW - rowW) / 2;
    for (int i = 0; i < qtog::kSlots; i++) {
        lv_obj_t *t = lv_obj_create(s_qsPanel);
        lv_obj_remove_style_all(t);
        lv_obj_set_size(t, tile, tile);
        lv_obj_set_pos(t, x0 + i * (tile + kGap), tilesY);
        lv_obj_set_style_radius(t, 6, 0);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(t, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(t, onQuickTileEvent, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(t, onQuickTileEvent, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);

        lv_obj_t *icon = lv_label_create(t);
        lv_obj_set_style_text_font(icon, quickIconFont(tile), 0);
        lv_obj_center(icon);
        s_qsTiles[i] = t;
        s_qsTileIcons[i] = icon;
        s_qsTileDrawn[i] = kQsDrawnStale;
    }

    s_qsStatus = lv_label_create(s_qsPanel);
    lv_obj_set_width(s_qsStatus, screenW - 2 * kPad);
    lv_obj_set_pos(s_qsStatus, kPad, statusY);
    lv_obj_set_style_text_font(s_qsStatus, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_qsStatus, lvColorFrom565(s_ui.textDim), 0);
    lv_obj_set_style_text_align(s_qsStatus, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_qsStatus, LV_LABEL_LONG_DOT);
    quickSetStatus("");

    if (s_qsFocus < 0 || s_qsFocus >= qtog::kSlots) s_qsFocus = 0;
    for (int i = 0; i < qtog::kSlots; i++) quickStyleTile(i, true);

#if !defined(DEVICE_TDECK_PRO)
    // Slides down. Not on the e-paper board, where every frame of it would be
    // a refresh: there it is simply there.
    lv_obj_set_y(s_qsPanel, -panelH);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_qsPanel);
    lv_anim_set_values(&a, -panelH, 0);
    lv_anim_set_duration(&a, 150);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, quickPanelSlideExec);
    lv_anim_start(&a);
#endif
}

// ── Keys ─────────────────────────────────────────────────────────────────────
// From the key pump, ahead of every screen's own handling. Takes every key while
// the panel is open, so nothing underneath reacts.
static bool quickSettingsHandleKey(char k, char rawKey) {
    if (!isQuickSettingsOpen()) return false;
    const bool close = isModalCloseKey(k) || k == KEY_BACK_BTN || k == KEY_BACKSPACE_HOLD;

    if (quickDialog()) {
        if (!lvObjValid(s_cfgActionMsgBackdrop)) {
            handlePickMenuKey(k);
        } else if (close || k == KEY_ENTER || k == KEY_ROLLER) {
            closeCfgActionMessageModal();
        }
        return true;
    }
    if (quickPickerOpen()) {
        if (close) {
            closeQuickPicker();
        } else if (k == KEY_SCROLL_UP || k == KEY_PREV_CHAN || k == KEY_PAGE_UP) {
            if (s_qsPickerSel > 0) { s_qsPickerSel--; quickPickerPaint(); }
        } else if (k == KEY_SCROLL_DN || k == KEY_NEXT_CHAN || k == KEY_PAGE_DN) {
            if (s_qsPickerSel < s_qsPickerCount - 1) { s_qsPickerSel++; quickPickerPaint(); }
        } else if (k == KEY_ENTER || k == KEY_ROLLER) {
            quickPickerChoose(s_qsPickerSel);
        }
        return true;
    }

    if (close) {
        closeQuickSettings();
        return true;
    }
    const int prev = s_qsFocus;
    if (k == KEY_PREV_CHAN || k == KEY_SCROLL_UP) {
        if (s_qsFocus > 0) s_qsFocus--;
    } else if (k == KEY_NEXT_CHAN || k == KEY_SCROLL_DN) {
        if (s_qsFocus < qtog::kSlots - 1) s_qsFocus++;
    } else if (k == KEY_ENTER || k == KEY_ROLLER) {
        quickToggleTap(s_qsFocus);
        return true;
    } else if (rawKey == 'r' || rawKey == 'R') {
        openQuickPicker(s_qsFocus);
        return true;
    }
    if (prev != s_qsFocus) {
        quickStyleTile(prev, false);
        quickStyleTile(s_qsFocus, false);
    }
    return true;
}

// ── Swipe ────────────────────────────────────────────────────────────────────
// The same indev-level pattern as the channel drawer (channelDrawerIndevCb):
// down from the top edge opens, up from anywhere closes.
static bool s_qsEdgePress = false;

static void quickSettingsIndevCb(lv_event_t *e) {
    lv_indev_t *indev = (lv_indev_t *)lv_event_get_current_target(e);
    if (!indev) return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        s_qsEdgePress = (p.y <= kQuickPanelEdgePx);
        return;
    }
    if (code != LV_EVENT_GESTURE) return;
    const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    const bool fromEdge = s_qsEdgePress;
    s_qsEdgePress = false;
    if (dir == LV_DIR_BOTTOM && fromEdge && !isQuickSettingsOpen()) {
        openQuickSettings();
        // Lifting the finger is not a tap on the header it started on.
        if (isQuickSettingsOpen()) lv_indev_wait_release(indev);
    } else if (dir == LV_DIR_TOP && isQuickSettingsOpen() && !quickPickerOpen() && !quickDialog()) {
        closeQuickSettings();
        lv_indev_wait_release(indev);
    }
}

static void quickSettingsAttachTouch(lv_indev_t *indev) {
    if (!indev) return;
    lv_indev_add_event_cb(indev, quickSettingsIndevCb, LV_EVENT_PRESSED, nullptr);
    lv_indev_add_event_cb(indev, quickSettingsIndevCb, LV_EVENT_GESTURE, nullptr);
}
