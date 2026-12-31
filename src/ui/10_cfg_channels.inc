// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: channel actions, the channel picker and the channel
// editor, on MeshCore's channel slots.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.
//
// A MeshCore channel is a name and a 16- or 32-byte secret. Three kinds, as
// the phone apps offer them:
//   Public   -- the well-known default key every node ships with;
//   Hashtag  -- "#name", the key derived from the name, so anyone who knows
//               the name can join;
//   Private  -- a random key, shared out of band as base64.

// ── Picker rows ──────────────────────────────────────────────────────────────
// The highlight every single-choice list draws: the selected row filled and
// ringed, the rest a quiet slab.
static void paintPickerRow(lv_obj_t *row, bool sel) {
    if (!row) return;
    const bool isLight = (s_cfg.uiMode == UI_MODE_LIGHT);
    lv_obj_set_style_bg_color(row, sel ? (isLight ? lv_color_hex(0xDCE9FF) : lv_color_hex(0x2A4E8F))
                                       : (isLight ? lv_color_hex(0xEEF4FF) : lv_color_hex(0x123266)), 0);
    lv_obj_set_style_bg_opa(row, sel ? LV_OPA_COVER : (isLight ? LV_OPA_90 : LV_OPA_40), 0);
    lv_obj_set_style_border_width(row, sel ? 2 : kIdleRowBorder, 0);
    lv_obj_set_style_border_color(row, sel ? (isLight ? lv_color_hex(0x6B86B7) : lv_color_hex(0x90B4FF))
                                           : (isLight ? lv_color_hex(0xA9BEDF) : lv_color_hex(0x2B4D8C)), 0);
}

static constexpr int  kChanModalCols    = 2;
static constexpr int  kChanModalMaxW    = 300;
static constexpr int  kChanModalPad     = 8;
static constexpr int  kChanModalGap     = 6;
static constexpr int  kChanModalRowH    = 28;
static constexpr int  kChanModalCellPct = 49;
static const lv_font_t *const kChanModalRowFont   = &lv_font_montserrat_12;
static const lv_font_t *const kChanModalTitleFont = &lv_font_montserrat_16;
static constexpr int kChanModalRowsPerCol =
    (MESH_CHANNELS + kChanModalCols - 1) / kChanModalCols;

static lv_color_t chanModalRowTextColor() {
    return (s_cfg.uiMode == UI_MODE_LIGHT) ? lv_color_hex(0x13233D) : lv_color_hex(0xD9E8FF);
}

// The backdrop-and-card pair every modal here is built from.
static lv_obj_t *chanModalCreate(lv_obj_t *&backdrop, lv_event_cb_t onBackdrop, int maxW,
                                 lv_opa_t dim) {
    const int w = lv_disp_get_hor_res(NULL);
    const int h = lv_disp_get_ver_res(NULL);
    int modalW = w - 16;
    if (modalW > maxW) modalW = maxW;
    if (modalW < 120) modalW = w - 4;

    backdrop = lv_obj_create(s_rootScreen);
    lv_obj_set_size(backdrop, w, h);
    lv_obj_align(backdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(backdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(backdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(backdrop, dim, 0);
    lv_obj_set_style_border_width(backdrop, 0, 0);
    lv_obj_set_style_pad_all(backdrop, 0, 0);
    lv_obj_add_event_cb(backdrop, onBackdrop, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *modal = lv_obj_create(backdrop);
    lv_obj_set_size(modal, modalW, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(modal, (h > 40) ? (h - 2 * kChanModalPad) : LV_SIZE_CONTENT, 0);
    lv_obj_align(modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(modal, LV_DIR_VER);
    lv_obj_add_flag(modal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(modal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(modal, 1, 0);
    lv_obj_set_style_border_color(modal, lv_color_hex(0x5C86C6), 0);
    lv_obj_set_style_pad_all(modal, kChanModalPad, 0);
    lv_obj_set_style_pad_row(modal, kChanModalGap, 0);
    lv_obj_set_flex_flow(modal, LV_FLEX_FLOW_COLUMN);
    // From the top, not centred: a list taller than the screen would start
    // above the scrollable area.
    lv_obj_set_flex_align(modal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_move_foreground(backdrop);
    return modal;
}

static void chanModalHeader(lv_obj_t *modal, const char *titleText, const char *hintText,
                            lv_event_cb_t onClose) {
    lv_obj_t *title = lv_label_create(modal);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_font(title, kChanModalTitleFont, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xD9E8FF), 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_label_set_text(title, titleText);

#if UI_TOUCH_ONLY_PROFILE
    LV_UNUSED(hintText);
    lv_obj_set_style_pad_left(title, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_pad_right(title, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_min_height(title, kHeltecCloseXSize, 0);
    appendHeltecCloseX(modal, onClose);
#else
    LV_UNUSED(onClose);
    lv_obj_t *hint = lv_label_create(modal);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xA7C7FF), 0);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(hint, hintText);
#endif
}

static lv_obj_t *chanModalGrid(lv_obj_t *modal) {
    lv_obj_t *grid = lv_obj_create(modal);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    lv_obj_clear_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_pad_all(grid, 0, 0);
    lv_obj_set_style_pad_row(grid, kChanModalGap, 0);
    lv_obj_set_style_pad_column(grid, kChanModalGap, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);
    return grid;
}

static lv_obj_t *chanModalRow(lv_obj_t *parent, lv_event_cb_t onPressed, int idx, int widthPct) {
    lv_obj_t *row = lv_btn_create(parent);
    lv_obj_set_width(row, lv_pct(widthPct));
    lv_obj_set_height(row, kChanModalRowH);
    lv_obj_set_style_radius(row, 4, 0);
    lv_obj_set_style_pad_left(row, 5, 0);
    lv_obj_set_style_pad_right(row, 5, 0);
    lv_obj_set_style_pad_top(row, 1, 0);
    lv_obj_set_style_pad_bottom(row, 1, 0);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(row, onPressed, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
    return row;
}

// ── Channel slots ────────────────────────────────────────────────────────────
static bool chanSlotConfigured(int slot) {
    ChannelDetails ch;
    return slot >= 0 && slot < MESH_CHANNELS && the_mesh.channelAt(slot, ch) && ch.name[0];
}

static int chanConfiguredCount() {
    int n = 0;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        if (chanSlotConfigured(i)) n++;
    }
    return n;
}

static void chanCfgRowLabel(int slot, char *out, size_t outLen) {
    const char *nm = channelName(slot);
    if (nm && nm[0]) snprintf(out, outLen, "%d  %s", slot + 1, nm);
    else             snprintf(out, outLen, TR("%d  (empty)"), slot + 1);
}

static const char *chanKindName(McChanKind kind) {
    switch (kind) {
        case McChanKind::Public:  return TR("Public");
        case McChanKind::Hashtag: return TR("Hashtag");
        default:                  return TR("Private");
    }
}

// ── State ────────────────────────────────────────────────────────────────────
static lv_obj_t *s_chanCfgBackdrop = nullptr;
static lv_obj_t *s_chanCfgModal    = nullptr;
static lv_obj_t *s_chanCfgRows[MESH_CHANNELS]  = {};
static lv_obj_t *s_chanCfgNames[MESH_CHANNELS] = {};
static int       s_chanCfgSelection = 0;

// Editor rows. The enum is the navigation index and, through the column-major
// fill, the on-screen order: Name/Type/Key down the left, Generate/Save/Delete
// down the right.
enum ChanEditRow : uint8_t {
    CHAN_EDIT_NAME = 0,
    CHAN_EDIT_TYPE,
    CHAN_EDIT_KEY,
    CHAN_EDIT_GENERATE,
    CHAN_EDIT_SAVE,
    CHAN_EDIT_DELETE,
    CHAN_EDIT_ROW_COUNT
};
static constexpr int kChanEditRowsPerCol =
    (CHAN_EDIT_ROW_COUNT + kChanModalCols - 1) / kChanModalCols;

static lv_obj_t *s_chanEditBackdrop = nullptr;
static lv_obj_t *s_chanEditModal    = nullptr;
static lv_obj_t *s_chanEditRows[CHAN_EDIT_ROW_COUNT]   = {};
static lv_obj_t *s_chanEditValues[CHAN_EDIT_ROW_COUNT] = {};
static int       s_chanEditSelection = 0;
static int       s_chanEditSlot      = -1;

// Staged edits. Nothing reaches the mesh until Save.
static char       s_chanEditName[32] = {};
static McChanKind s_chanEditKind     = McChanKind::Public;
static uint8_t    s_chanEditKey[32]  = {};   // Private only
static uint8_t    s_chanEditKeyLen   = 0;

// Text entry, shared by the name and key fields.
static lv_obj_t *s_chanTextBackdrop = nullptr;
static lv_obj_t *s_chanTextModal    = nullptr;
static lv_obj_t *s_chanTextInput    = nullptr;
static lv_obj_t *s_chanTextKeyboard = nullptr;
static lv_obj_t *s_chanTextStatus   = nullptr;
static int       s_chanTextField    = -1;   // ChanEditRow being typed

// Channel actions: what 'A' opens from the chat.
static int s_channelActionsSelection = 0;
static lv_obj_t *s_channelActionsRows[3] = {};

static void openChanCfgModal();
static void closeChanCfgModal();
static void refreshChanCfgSelection();
static void refreshChanCfgLabels();
static void openChanEditModal(int slot);
static void closeChanEditModal();
static void refreshChanEditRows();
static void openChanTextModal(int field);
static void closeChanTextModal();
static void commitChanTextModal();

// ── Pick menu ────────────────────────────────────────────────────────────────
// A small centred list of choices in the Channel Actions style: Up/Down and
// Enter, a letter per row, Esc to back out. One open at a time; the choice is
// handed to onPick after the menu has closed, so onPick may open another.
// Long lists (radio presets, themes, Wi-Fi scans) scroll inside the menu.
static constexpr int kPickMenuMaxRows = 32;
static lv_obj_t *s_pickMenuRows[kPickMenuMaxRows] = {};
static int s_pickMenuCount = 0;
static int s_pickMenuSel = 0;
static char s_pickMenuHotkeys[kPickMenuMaxRows + 1] = "";
static void (*s_pickMenuOnPick)(int) = nullptr;
// One row may be a checkbox (pickMenuSetCheckbox()): choosing it flips the
// value and leaves the menu open.
static int s_pickMenuCheckRow = -1;
static bool *s_pickMenuCheckValue = nullptr;
static lv_obj_t *s_pickMenuCheckMark = nullptr;

static void closePickMenu() {
    lvObjDeleteSafe(s_pickMenuModal);
    s_pickMenuModal = nullptr;
    memset(s_pickMenuRows, 0, sizeof(s_pickMenuRows));
    s_pickMenuCount = 0;
    s_pickMenuOnPick = nullptr;
    s_pickMenuCheckRow = -1;
    s_pickMenuCheckValue = nullptr;
    s_pickMenuCheckMark = nullptr;
}

static void refreshPickMenuSelection() {
    for (int i = 0; i < s_pickMenuCount; i++) paintPickerRow(s_pickMenuRows[i], i == s_pickMenuSel);
    if (s_pickMenuSel >= 0 && s_pickMenuSel < s_pickMenuCount && s_pickMenuRows[s_pickMenuSel]) {
        lv_obj_scroll_to_view(s_pickMenuRows[s_pickMenuSel], LV_ANIM_OFF);
    }
}

static void pickMenuShowCheck() {
    if (!s_pickMenuCheckMark || !s_pickMenuCheckValue) return;
    lv_label_set_text(s_pickMenuCheckMark, *s_pickMenuCheckValue ? LV_SYMBOL_OK : "");
}

static void pickMenuActivate(int idx) {
    if (idx >= 0 && idx == s_pickMenuCheckRow && s_pickMenuCheckValue) {
        *s_pickMenuCheckValue = !*s_pickMenuCheckValue;
        s_pickMenuSel = idx;
        pickMenuShowCheck();
        refreshPickMenuSelection();
        return;
    }
    void (*cb)(int) = s_pickMenuOnPick;
    closePickMenu();
    if (cb && idx >= 0) cb(idx);
}

static void onPickMenuRowPressed(lv_event_t *e) {
    pickMenuActivate((int)(intptr_t)lv_event_get_user_data(e));
}

// labels are shown as given (already translated); hotkeys holds one
// lowercase letter per row, or ' ' for none.
static void openPickMenu(const char *title, const char *const *labels, int count,
                         const char *hotkeys, void (*onPick)(int), int initialSel = 0) {
    closePickMenu();
    if (!s_rootScreen || count <= 0) return;
    if (count > kPickMenuMaxRows) count = kPickMenuMaxRows;
    s_pickMenuCount = count;
    s_pickMenuSel = (initialSel >= 0 && initialSel < count) ? initialSel : 0;
    s_pickMenuOnPick = onPick;
    snprintf(s_pickMenuHotkeys, sizeof(s_pickMenuHotkeys), "%s", hotkeys ? hotkeys : "");

    const int modalW = min(220, (int)lv_disp_get_hor_res(NULL) - 14);
    s_pickMenuModal = lv_obj_create(s_rootScreen);
    lv_obj_set_width(s_pickMenuModal, modalW);
    lv_obj_set_height(s_pickMenuModal, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(s_pickMenuModal, lv_disp_get_ver_res(NULL) - 12, 0);
    lv_obj_align(s_pickMenuModal, LV_ALIGN_CENTER, 0, 0);
    setupVScroll(s_pickMenuModal);
    lv_obj_set_scrollbar_mode(s_pickMenuModal, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(s_pickMenuModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_pickMenuModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pickMenuModal, 1, 0);
    lv_obj_set_style_border_color(s_pickMenuModal, lv_color_hex(0x5C86C6), 0);
    lv_obj_set_style_pad_all(s_pickMenuModal, 6, 0);
    lv_obj_set_style_pad_row(s_pickMenuModal, 6, 0);
    lv_obj_set_flex_flow(s_pickMenuModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_pickMenuModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_move_foreground(s_pickMenuModal);

    lv_obj_t *titleLbl = lv_label_create(s_pickMenuModal);
    lv_obj_set_width(titleLbl, lv_pct(100));
    lv_obj_set_style_text_font(titleLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(titleLbl, lv_color_hex(0xD9E8FF), 0);
    lv_obj_set_style_text_align(titleLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(titleLbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(titleLbl, title ? title : "");
#if UI_TOUCH_ONLY_PROFILE
    // Clear of the X on both sides so the title stays centred; at least the X's
    // height so the X never hangs over the first row (titles may be two lines).
    lv_obj_set_style_pad_left(titleLbl, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_pad_right(titleLbl, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_min_height(titleLbl, kHeltecCloseXSize, 0);
    appendHeltecCloseX(s_pickMenuModal, [](lv_event_t *) { closePickMenu(); });
#endif

    for (int i = 0; i < count; i++) {
        lv_obj_t *btn = lv_btn_create(s_pickMenuModal);
        s_pickMenuRows[i] = btn;
        lv_obj_set_width(btn, lv_pct(100));
        lv_obj_set_height(btn, count > 6 ? 24 : 30);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_set_style_pad_all(btn, 2, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, onPickMenuRowPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *lbl = lv_label_create(btn);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(lbl, chanModalRowTextColor(), 0);
        lv_obj_set_width(lbl, lv_pct(100));
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
        lv_label_set_text(lbl, labels[i]);
        lv_obj_center(lbl);
    }
    refreshPickMenuSelection();
}

// Makes `row` of the menu just opened a checkbox for *value, which must outlive
// the menu. onPick is never called for it.
static void pickMenuSetCheckbox(int row, bool *value) {
    if (!s_pickMenuModal || row < 0 || row >= s_pickMenuCount || !value) return;
    lv_obj_t *btn = s_pickMenuRows[row];
    s_pickMenuCheckRow = row;
    s_pickMenuCheckValue = value;

    lv_obj_t *box = lv_obj_create(btn);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, 16, 16);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, chanModalRowTextColor(), 0);
    lv_obj_set_style_radius(box, 3, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);   // the row takes the tap
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(box, LV_ALIGN_LEFT_MID, 6, 0);
    s_pickMenuCheckMark = lv_label_create(box);
    lv_obj_set_style_text_font(s_pickMenuCheckMark, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_pickMenuCheckMark, chanModalRowTextColor(), 0);
    lv_obj_center(s_pickMenuCheckMark);

    // The row's name keeps clear of the box on both sides, so it stays centred.
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    lv_obj_set_style_pad_left(lbl, 26, 0);
    lv_obj_set_style_pad_right(lbl, 26, 0);
    pickMenuShowCheck();
}

// A second, smaller-print line under the name of `row` in the menu just opened.
static void pickMenuSetDetail(int row, const char *detail) {
    if (!s_pickMenuModal || row < 0 || row >= s_pickMenuCount) return;
    lv_obj_t *btn = s_pickMenuRows[row];
    lv_obj_set_height(btn, 36);
    lv_obj_t *name = lv_obj_get_child(btn, 0);
    lv_obj_set_height(name, 15);   // one line, so a long name ends in dots
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl, chanModalRowTextColor(), 0);
    lv_obj_set_style_text_opa(lbl, LV_OPA_80, 0);
    lv_label_set_text(lbl, detail);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, 0);
    refreshPickMenuSelection();   // the rows have moved
}

// Three color squares at the right of `row` in the menu just opened, its name at
// the left: a theme's background, panel and accent (camillia-mt).
static void pickMenuAddSwatches(int row, const uint16_t (&colors)[3]) {
    if (!s_pickMenuModal || row < 0 || row >= s_pickMenuCount) return;
    static constexpr int kSize = 14, kGap = 4;
    lv_obj_t *btn = s_pickMenuRows[row];
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_pad_left(lbl, 6, 0);
    lv_obj_set_style_pad_right(lbl, 3 * kSize + 2 * kGap + 10, 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *box = lv_obj_create(btn);
        lv_obj_remove_style_all(box);
        lv_obj_set_size(box, kSize, kSize);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);   // the row takes the tap
        lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(box, 3, 0);
        lv_obj_set_style_bg_color(box, tftColorToLv(colors[i]), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(box, 1, 0);
        lv_obj_set_style_border_color(
            box, (s_cfg.uiMode == UI_MODE_LIGHT) ? lv_color_hex(0x8FA6CC) : lv_color_hex(0x0A1730), 0);
        lv_obj_align(box, LV_ALIGN_RIGHT_MID, -6 - (2 - i) * (kSize + kGap), 0);
    }
}

// Keys while a pick menu is up. True when the key was taken (all of them).
static bool handlePickMenuKey(int k) {
    if (!s_pickMenuModal) return false;
    if (isModalCloseKey(k)) {
        closePickMenu();
    } else if (k == KEY_SCROLL_UP || k == KEY_PREV_CHAN) {
        s_pickMenuSel = (s_pickMenuSel + s_pickMenuCount - 1) % s_pickMenuCount;
        refreshPickMenuSelection();
    } else if (k == KEY_SCROLL_DN || k == KEY_NEXT_CHAN || k == KEY_TAB) {
        s_pickMenuSel = (s_pickMenuSel + 1) % s_pickMenuCount;
        refreshPickMenuSelection();
    } else if (k == KEY_ENTER || k == KEY_ROLLER) {
        pickMenuActivate(s_pickMenuSel);
    } else if (k > 0x20 && k < 0x7F) {
        const char lower = (char)((k >= 'A' && k <= 'Z') ? k + 32 : k);
        for (int i = 0; i < s_pickMenuCount && s_pickMenuHotkeys[i]; i++) {
            if (s_pickMenuHotkeys[i] == lower) {
                pickMenuActivate(i);
                break;
            }
        }
    }
    return true;
}

// ── Send advert ──────────────────────────────────────────────────────────────
// Zero-hop reaches only the nodes in direct range; flood is repeated through
// the mesh, so every node hears of us (and it costs everyone airtime).
static void onAdvertPicked(int idx) {
    const bool flood = (idx == 1);
    if (the_mesh.sendAdvert(flood)) {
        openCfgActionMessageModal(flood ? TR("Flood advert sent.") : TR("Zero-hop advert sent."),
                                  TR("Advert"));
    } else {
        openCfgActionMessageModal(TR("Advert could not be sent."), TR("Advert"));
    }
}

static void openSendAdvertMenu() {
    static const char *labels[2];
    labels[0] = TR("(Z)ero-hop");
    labels[1] = TR("(F)lood");
    openPickMenu(TR("Send advert"), labels, 2, "zf", onAdvertPicked);
}

// ── Channel actions ──────────────────────────────────────────────────────────
enum : int {
    CHAN_ACTION_EDIT = 0,
    CHAN_ACTION_MANAGE = 1,
    CHAN_ACTION_ADVERT = 2,
    CHAN_ACTION_COUNT = 3
};

static void closeChannelActionsModal() {
    lvObjDeleteSafe(s_channelActionsModal);
    s_channelActionsModal = nullptr;
    memset(s_channelActionsRows, 0, sizeof(s_channelActionsRows));
}

// A channel or Global, which have something to edit, as against a DM.
static inline bool isChannelTab(int idx) { return isMeshChannel(idx) || isGlobalTab(idx); }

static void refreshChannelActionsSelection() {
    for (int i = 0; i < CHAN_ACTION_COUNT; i++) {
        paintPickerRow(s_channelActionsRows[i], i == s_channelActionsSelection);
    }
}

static void setGlobalChannelOn(bool on);
static void channelActionsActivate(int action) {
    const int slot = s_activeChannel;
    closeChannelActionsModal();
    if (action == CHAN_ACTION_ADVERT) {
        openSendAdvertMenu();
    } else if (action == CHAN_ACTION_EDIT && isGlobalTab(slot)) {
        setGlobalChannelOn(false);
        openCfgActionMessageModal(TR("Global is off. Turn it on in Settings, Connections."), "Global");
    } else if (action == CHAN_ACTION_EDIT && isMeshChannel(slot)) {
        openChanEditModal(slot);
    } else {
        openChanCfgModal();
    }
}

static void onChannelActionPressed(lv_event_t *e) {
    channelActionsActivate((int)(intptr_t)lv_event_get_user_data(e));
}

static void openChannelActionsModal() {
    if (s_channelActionsModal) closeChannelActionsModal();
    if (!s_rootScreen) return;
    if (s_composeModal) closeComposePrompt();
    s_channelActionsSelection = isMeshChannel(s_activeChannel) ? CHAN_ACTION_EDIT : CHAN_ACTION_MANAGE;

    const int modalW = min(220, (int)lv_disp_get_hor_res(NULL) - 14);
    s_channelActionsModal = lv_obj_create(s_rootScreen);
    lv_obj_set_width(s_channelActionsModal, modalW);
    lv_obj_set_height(s_channelActionsModal, LV_SIZE_CONTENT);
    lv_obj_align(s_channelActionsModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_channelActionsModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_channelActionsModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_channelActionsModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_channelActionsModal, 1, 0);
    lv_obj_set_style_border_color(s_channelActionsModal, lv_color_hex(0x5C86C6), 0);
    lv_obj_set_style_pad_all(s_channelActionsModal, 6, 0);
    lv_obj_set_style_pad_row(s_channelActionsModal, 6, 0);
    lv_obj_set_flex_flow(s_channelActionsModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_channelActionsModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_move_foreground(s_channelActionsModal);

    const char *chName = isChatTab(s_activeChannel) ? channelName(s_activeChannel) : "";
    lv_obj_t *title = lv_label_create(s_channelActionsModal);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xD9E8FF), 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_label_set_text_fmt(title, TR("Channel Actions\n%s"),
                          (chName && chName[0]) ? chName : TR("(none)"));
#if UI_TOUCH_ONLY_PROFILE
    // A two-line title is already taller than the X; only keep the text clear.
    lv_obj_set_style_pad_right(title, kHeltecCloseXSize + 4, 0);
    lv_obj_set_style_pad_left(title, kHeltecCloseXSize + 4, 0);
    appendHeltecCloseX(s_channelActionsModal, [](lv_event_t *) { closeChannelActionsModal(); });
#endif

    static const char *const kLabels[CHAN_ACTION_COUNT] = {
        TR_NOOP("(E)dit channel"), TR_NOOP("(M)anage channels"), TR_NOOP("(S)end advert"),
    };
    for (int i = 0; i < CHAN_ACTION_COUNT; i++) {
        lv_obj_t *btn = lv_btn_create(s_channelActionsModal);
        s_channelActionsRows[i] = btn;
        lv_obj_set_width(btn, lv_pct(100));
        lv_obj_set_height(btn, 30);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_set_style_pad_all(btn, 2, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, onChannelActionPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (i == CHAN_ACTION_EDIT && !isChannelTab(s_activeChannel)) {
            lv_obj_set_style_opa(btn, LV_OPA_40, 0);
        }
        lv_obj_t *lbl = lv_label_create(btn);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(lbl, chanModalRowTextColor(), 0);
        lv_label_set_text(lbl, i == CHAN_ACTION_EDIT && isGlobalTab(s_activeChannel)
                                   ? TR("(T)urn off Global") : TR(kLabels[i]));
        lv_obj_center(lbl);
    }
    refreshChannelActionsSelection();
}

// Keys while Channel Actions is up. True when the key was taken.
static bool handleChannelActionsKey(int k) {
    if (!s_channelActionsModal) return false;
    if (isModalCloseKey(k)) {
        closeChannelActionsModal();
    } else if (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN || k == KEY_TAB
               || k == KEY_PREV_CHAN || k == KEY_NEXT_CHAN) {
        s_channelActionsSelection = (s_channelActionsSelection + 1) % CHAN_ACTION_COUNT;
        if (s_channelActionsSelection == CHAN_ACTION_EDIT && !isChannelTab(s_activeChannel)) {
            s_channelActionsSelection = CHAN_ACTION_MANAGE;
        }
        refreshChannelActionsSelection();
    } else if (k == KEY_ENTER) {
        channelActionsActivate(s_channelActionsSelection);
    } else if (k == 'e' || k == 'E') {
        if (isMeshChannel(s_activeChannel)) channelActionsActivate(CHAN_ACTION_EDIT);
    } else if (k == 't' || k == 'T') {
        if (isGlobalTab(s_activeChannel)) channelActionsActivate(CHAN_ACTION_EDIT);
    } else if (k == 'm' || k == 'M') {
        channelActionsActivate(CHAN_ACTION_MANAGE);
    } else if (k == 's' || k == 'S') {
        channelActionsActivate(CHAN_ACTION_ADVERT);
    }
    return true;
}

// ── Channel picker ───────────────────────────────────────────────────────────
static void onChanCfgRowPressed(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    s_chanCfgSelection = idx;
    refreshChanCfgSelection();
    openChanEditModal(idx);
}

static void onChanCfgBackdropPressed(lv_event_t *e) {
    if (lv_event_get_target_obj(e) != s_chanCfgBackdrop) return;
    closeChanCfgModal();
}

static void closeChanCfgModal() {
    closeChanEditModal();
    if (lvObjValid(s_chanCfgBackdrop)) {
        lv_obj_del(s_chanCfgBackdrop);
    } else if (lvObjValid(s_chanCfgModal)) {
        lv_obj_del(s_chanCfgModal);
    }
    s_chanCfgBackdrop = nullptr;
    s_chanCfgModal = nullptr;
    memset(s_chanCfgRows, 0, sizeof(s_chanCfgRows));
    memset(s_chanCfgNames, 0, sizeof(s_chanCfgNames));
}

static void refreshChanCfgLabels() {
    if (!s_chanCfgModal) return;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        if (!s_chanCfgNames[i]) continue;
        char slotText[40];
        chanCfgRowLabel(i, slotText, sizeof(slotText));
        lv_label_set_text(s_chanCfgNames[i], slotText);
        lv_obj_set_style_text_opa(s_chanCfgNames[i], chanSlotConfigured(i) ? LV_OPA_COVER : LV_OPA_60, 0);
    }
}

static void refreshChanCfgSelection() {
    if (!s_chanCfgModal) return;
    for (int i = 0; i < MESH_CHANNELS; i++) {
        lv_obj_t *row = s_chanCfgRows[i];
        if (!row) continue;
        const bool sel = (i == s_chanCfgSelection);
        paintPickerRow(row, sel);
        if (sel) lv_obj_scroll_to_view_recursive(row, LV_ANIM_OFF);
    }
}

static void openChanCfgModal() {
    if (!s_rootScreen || s_chanCfgModal || s_chanCfgBackdrop) return;
    s_chanCfgSelection = 0;   // always open at the top, not where it was left

    s_chanCfgModal = chanModalCreate(s_chanCfgBackdrop, onChanCfgBackdropPressed,
                                     kChanModalMaxW, LV_OPA_40);
    char hint[64];
    snprintf(hint, sizeof(hint), TR("Move  Enter=Edit  %s=Back"), modalCloseKeyLabel());
    chanModalHeader(s_chanCfgModal, TR("Channels"), hint,
                    [](lv_event_t *) { closeChanCfgModal(); });

    lv_obj_t *grid = chanModalGrid(s_chanCfgModal);
    for (int pos = 0; pos < MESH_CHANNELS; pos++) {
        // Children lay out row-major; walking column-major puts the first half
        // of the slots down the left column.
        const int i = (pos % kChanModalCols) * kChanModalRowsPerCol + (pos / kChanModalCols);
        if (i >= MESH_CHANNELS) continue;
        lv_obj_t *row = chanModalRow(grid, onChanCfgRowPressed, i, kChanModalCellPct);
        s_chanCfgRows[i] = row;
        lv_obj_t *name = lv_label_create(row);
        s_chanCfgNames[i] = name;
        lv_obj_set_flex_grow(name, 1);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(name, kChanModalRowFont, 0);
        lv_obj_set_style_text_color(name, chanModalRowTextColor(), 0);
    }

    refreshChanCfgLabels();
    lv_obj_update_layout(s_chanCfgModal);
    refreshChanCfgSelection();
    lv_obj_scroll_to_y(s_chanCfgModal, 0, LV_ANIM_OFF);   // the title too, not just row 1
}

// ── Channel editor ───────────────────────────────────────────────────────────
static void onChanEditBackdropPressed(lv_event_t *e) {
    if (lv_event_get_target_obj(e) != s_chanEditBackdrop) return;
    closeChanEditModal();   // discards staged edits
}

static void closeChanEditModal() {
    closeChanTextModal();
    if (lvObjValid(s_chanEditBackdrop)) {
        lv_obj_del(s_chanEditBackdrop);
    } else if (lvObjValid(s_chanEditModal)) {
        lv_obj_del(s_chanEditModal);
    }
    s_chanEditBackdrop = nullptr;
    s_chanEditModal = nullptr;
    memset(s_chanEditRows, 0, sizeof(s_chanEditRows));
    memset(s_chanEditValues, 0, sizeof(s_chanEditValues));
    s_chanEditSlot = -1;
}

// Rows that do nothing for the staged kind are drawn faded.
static bool chanEditRowEnabled(int row) {
    switch (row) {
        case CHAN_EDIT_KEY:
        case CHAN_EDIT_GENERATE:
            return s_chanEditKind == McChanKind::Private;
        case CHAN_EDIT_DELETE:
            return chanSlotConfigured(s_chanEditSlot);
        default:
            return true;
    }
}

static void refreshChanEditRows() {
    if (!s_chanEditModal) return;
    for (int i = 0; i < CHAN_EDIT_ROW_COUNT; i++) {
        lv_obj_t *row = s_chanEditRows[i];
        if (!row) continue;
        const bool sel = (i == s_chanEditSelection);
        paintPickerRow(row, sel);
        lv_obj_set_style_opa(row, chanEditRowEnabled(i) ? LV_OPA_COVER : LV_OPA_40, 0);
        if (sel) lv_obj_scroll_to_view_recursive(row, LV_ANIM_OFF);

        lv_obj_t *val = s_chanEditValues[i];
        if (!val) continue;
        switch (i) {
            case CHAN_EDIT_NAME:
                lv_label_set_text(val, s_chanEditName[0] ? s_chanEditName : TR("(none)"));
                break;
            case CHAN_EDIT_TYPE:
                lv_label_set_text(val, chanKindName(s_chanEditKind));
                break;
            case CHAN_EDIT_KEY:
                if (s_chanEditKind != McChanKind::Private) {
                    lv_label_set_text(val, s_chanEditKind == McChanKind::Public ? TR("default")
                                                                               : TR("from name"));
                } else {
                    lv_label_set_text_fmt(val, "AES-%u", (unsigned)s_chanEditKeyLen * 8);
                }
                break;
            default:
                break;
        }
    }
}

static void chanEditGenerateKey() {
    esp_fill_random(s_chanEditKey, 16);
    memset(s_chanEditKey + 16, 0, sizeof(s_chanEditKey) - 16);
    s_chanEditKeyLen = 16;
}

// Public -> Hashtag -> Private -> Public. The name follows where the kind
// gives it a shape: a hashtag channel's name is its key, so it carries the '#'.
static void chanEditCycleKind() {
    switch (s_chanEditKind) {
        case McChanKind::Public:
            s_chanEditKind = McChanKind::Hashtag;
            if (s_chanEditName[0] != '#') {
                char tmp[sizeof(s_chanEditName)];
                snprintf(tmp, sizeof(tmp), "#%s",
                         strcmp(s_chanEditName, "Public") == 0 ? "" : s_chanEditName);
                utf8util::copyTruncate(s_chanEditName, sizeof(s_chanEditName), tmp);
            }
            break;
        case McChanKind::Hashtag:
            s_chanEditKind = McChanKind::Private;
            if (s_chanEditKeyLen != 16 && s_chanEditKeyLen != 32) chanEditGenerateKey();
            break;
        default:
            s_chanEditKind = McChanKind::Public;
            // A '#' name on the public key would read as a hashtag channel.
            if (s_chanEditName[0] == '#' || !s_chanEditName[0]) {
                snprintf(s_chanEditName, sizeof(s_chanEditName), "Public");
            }
            break;
    }
    refreshChanEditRows();
}

// The channel the staged edits describe, as setChannel() takes it. False with
// `err` set when they do not describe one.
static bool chanEditResolve(char *name, size_t nameCap, char *b64, size_t b64Cap,
                            const char **err) {
    *err = nullptr;
    b64[0] = '\0';
    switch (s_chanEditKind) {
        case McChanKind::Public:
            snprintf(name, nameCap, "%s", s_chanEditName[0] ? s_chanEditName : "Public");
            snprintf(b64, b64Cap, "%s", MC_PUBLIC_PSK);
            return true;
        case McChanKind::Hashtag:
            if (s_chanEditName[0] == '#') snprintf(name, nameCap, "%s", s_chanEditName);
            else snprintf(name, nameCap, "#%s", s_chanEditName);
            if (strlen(name) < 2) {
                *err = TR("A hashtag channel needs a name.");
                return false;
            }
            return true;
        default:
            if (!s_chanEditName[0]) {
                *err = TR("A private channel needs a name.");
                return false;
            }
            if (s_chanEditKeyLen != 16 && s_chanEditKeyLen != 32) {
                *err = TR("The key must be 16 or 32 bytes.");
                return false;
            }
            snprintf(name, nameCap, "%s", s_chanEditName);
            if (mcBase64Encode(s_chanEditKey, s_chanEditKeyLen, b64, b64Cap) < 0) {
                *err = TR("The key must be 16 or 32 bytes.");
                return false;
            }
            return true;
    }
}

// Whether `slot` already holds exactly this channel.
static bool chanSlotMatches(int slot, const char *name, const char *b64) {
    ChannelDetails cur;
    return the_mesh.channelAt(slot, cur)
           && mcChannelMatches(cur.name, cur.channel.secret, name, b64);
}

static void chanEditSave() {
    const int slot = s_chanEditSlot;
    if (slot < 0 || slot >= MESH_CHANNELS) return;
    char name[40];
    char b64[48];
    const char *err = nullptr;
    if (!chanEditResolve(name, sizeof(name), b64, sizeof(b64), &err)) {
        openCfgActionMessageModal(err, TR("Channel not saved"));
        return;
    }
    if (strlen(name) >= sizeof(ChannelDetails::name)) {
        openCfgActionMessageModal(TR("The name is too long."), TR("Channel not saved"));
        return;
    }
    closeChanEditModal();
    if (chanSlotMatches(slot, name, b64)) return;
    if (!the_mesh.setChannel(slot, name, b64)) {
        openCfgActionMessageModal(TR("The channel could not be saved."), TR("Channel not saved"));
        return;
    }
    refreshChanCfgLabels();
}

static void chanEditDelete() {
    const int slot = s_chanEditSlot;
    if (!chanSlotConfigured(slot)) return;
    // The chat needs somewhere to land.
    if (chanConfiguredCount() <= 1) {
        openCfgActionMessageModal(TR("The last channel cannot be deleted."), TR("Channels"));
        return;
    }
    closeChanEditModal();
    the_mesh.setChannel(slot, "", "");
    refreshChanCfgLabels();
}

static void chanEditActivateRow(int row) {
    if (!chanEditRowEnabled(row)) return;
    switch (row) {
        case CHAN_EDIT_NAME:
        case CHAN_EDIT_KEY:
            openChanTextModal(row);
            break;
        case CHAN_EDIT_TYPE:
            chanEditCycleKind();
            break;
        case CHAN_EDIT_GENERATE:
            chanEditGenerateKey();
            refreshChanEditRows();
            break;
        case CHAN_EDIT_SAVE:
            chanEditSave();
            break;
        case CHAN_EDIT_DELETE:
            chanEditDelete();
            break;
        default:
            break;
    }
}

static void onChanEditRowPressed(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    s_chanEditSelection = idx;
    refreshChanEditRows();
    chanEditActivateRow(idx);
}

static void openChanEditModal(int slot) {
    if (!s_rootScreen || s_chanEditModal || s_chanEditBackdrop) return;
    if (slot < 0 || slot >= MESH_CHANNELS) return;

    s_chanEditSlot = slot;
    s_chanEditSelection = CHAN_EDIT_NAME;

    // Stage the current values; an empty slot starts as a new hashtag channel,
    // the kind most often added.
    ChannelDetails cur;
    memset(s_chanEditKey, 0, sizeof(s_chanEditKey));
    s_chanEditKeyLen = 0;
    if (the_mesh.channelAt(slot, cur) && cur.name[0]) {
        snprintf(s_chanEditName, sizeof(s_chanEditName), "%s", cur.name);
        s_chanEditKind = mcChannelKind(cur.channel.secret, cur.name);
        if (s_chanEditKind == McChanKind::Private) {
            s_chanEditKeyLen = (uint8_t)mcChannelKeyLen(cur.channel.secret);
            memcpy(s_chanEditKey, cur.channel.secret, s_chanEditKeyLen);
        }
    } else {
        s_chanEditName[0] = '#';
        s_chanEditName[1] = '\0';
        s_chanEditKind = McChanKind::Hashtag;
    }

    s_chanEditModal = chanModalCreate(s_chanEditBackdrop, onChanEditBackdropPressed,
                                      kChanModalMaxW, LV_OPA_50);
    char titleText[40];
    chanCfgRowLabel(slot, titleText, sizeof(titleText));
    char hint[64];
    snprintf(hint, sizeof(hint), TR("Move  Enter=Change  %s=Cancel"), modalCloseKeyLabel());
    chanModalHeader(s_chanEditModal, titleText, hint,
                    [](lv_event_t *) { closeChanEditModal(); });

    static const char *const kRowLabel[CHAN_EDIT_ROW_COUNT] = {
        TR_NOOP("Name"), TR_NOOP("Type"), TR_NOOP("Key"),
        TR_NOOP("Generate key"), TR_NOOP("Save"), TR_NOOP("Delete"),
    };
    lv_obj_t *grid = chanModalGrid(s_chanEditModal);
    for (int pos = 0; pos < CHAN_EDIT_ROW_COUNT; pos++) {
        const int i = (pos % kChanModalCols) * kChanEditRowsPerCol + (pos / kChanModalCols);
        if (i >= CHAN_EDIT_ROW_COUNT) continue;
        lv_obj_t *row = chanModalRow(grid, onChanEditRowPressed, i, kChanModalCellPct);
        s_chanEditRows[i] = row;

        lv_obj_t *label = lv_label_create(row);
        lv_obj_set_style_text_font(label, kChanModalRowFont, 0);
        lv_obj_set_style_text_color(label, chanModalRowTextColor(), 0);
        lv_label_set_text(label, TR(kRowLabel[i]));

        if (i > CHAN_EDIT_KEY) {
            s_chanEditValues[i] = nullptr;
            continue;
        }
        lv_obj_t *val = lv_label_create(row);
        s_chanEditValues[i] = val;
        lv_obj_set_flex_grow(val, 1);
        lv_label_set_long_mode(val, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(val, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(val, chanModalRowTextColor(), 0);
        lv_obj_set_style_text_opa(val, LV_OPA_80, 0);
        lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_text(val, "");
    }

    lv_obj_update_layout(s_chanEditModal);
    refreshChanEditRows();
}

// ── Channel field text entry ─────────────────────────────────────────────────
static void onChanTextBackdropPressed(lv_event_t *e) {
    if (lv_event_get_target_obj(e) != s_chanTextBackdrop) return;
    closeChanTextModal();
}

// Base64 keys are '='-padded and the T-Deck keyboard has no '=' key.
static void onChanTextEqualsPressed(lv_event_t *e) {
    LV_UNUSED(e);
    if (!s_chanTextInput) return;
    lv_textarea_add_char(s_chanTextInput, '=');
}

static void closeChanTextModal() {
    if (lvObjValid(s_chanTextBackdrop)) {
        lv_obj_del(s_chanTextBackdrop);
    } else if (lvObjValid(s_chanTextModal)) {
        lv_obj_del(s_chanTextModal);
    }
    s_chanTextBackdrop = nullptr;
    s_chanTextModal = nullptr;
    s_chanTextInput = nullptr;
    s_chanTextKeyboard = nullptr;
    s_chanTextStatus = nullptr;
    s_chanTextField = -1;
}

static void commitChanTextModal() {
    if (!s_chanTextInput) return;
    const char *text = lv_textarea_get_text(s_chanTextInput);
    if (!text) text = "";

    if (s_chanTextField == CHAN_EDIT_NAME) {
        char name[sizeof(s_chanEditName)];
        if (s_chanEditKind == McChanKind::Hashtag && text[0] != '#') {
            char tmp[sizeof(name) + 1];
            snprintf(tmp, sizeof(tmp), "#%s", text);
            utf8util::copyTruncate(name, sizeof(name), tmp);
        } else {
            utf8util::copyTruncate(name, sizeof(name), text);
        }
        memcpy(s_chanEditName, name, sizeof(s_chanEditName));
    } else if (s_chanTextField == CHAN_EDIT_KEY) {
        uint8_t decoded[32] = {};
        const int len = mcChannelKeyDecode(text, decoded);
        // Rejected outright: a wrong-length key would leave the channel unable
        // to talk to anybody while the editor reported success.
        if (len != 16 && len != 32) {
            if (s_chanTextStatus) {
                lv_label_set_text(s_chanTextStatus, TR("The key must be 16 or 32 bytes."));
            }
            return;
        }
        memcpy(s_chanEditKey, decoded, sizeof(s_chanEditKey));
        s_chanEditKeyLen = (uint8_t)len;
    }

    closeChanTextModal();
    refreshChanEditRows();
}

static void openChanTextModal(int field) {
    if (!s_rootScreen || s_chanTextModal || s_chanTextBackdrop) return;
    if (field != CHAN_EDIT_NAME && field != CHAN_EDIT_KEY) return;
    s_chanTextField = field;
    const bool editingKey = (field == CHAN_EDIT_KEY);

    const int w = lv_disp_get_hor_res(NULL);
    const int h = lv_disp_get_ver_res(NULL);
    int modalW = w - 24;
    if (modalW < 170) modalW = w - 8;
    if (modalW > 320) modalW = 320;
#if UI_EDGE_TO_EDGE_TEXT_ENTRY
    modalW = w;
#endif

    s_chanTextBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_chanTextBackdrop, w, h);
    lv_obj_align(s_chanTextBackdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_chanTextBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_chanTextBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_chanTextBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_chanTextBackdrop, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_chanTextBackdrop, 0, 0);
    lv_obj_set_style_pad_all(s_chanTextBackdrop, 0, 0);
    lv_obj_add_event_cb(s_chanTextBackdrop, onChanTextBackdropPressed, LV_EVENT_CLICKED, nullptr);

    s_chanTextModal = lv_obj_create(s_chanTextBackdrop);
#if UI_TOUCH_ONLY_PROFILE
    // Full height only for the on-screen keyboard (appendTouchTextEntry()).
    lv_obj_set_size(s_chanTextModal, modalW, keyboardAttached() ? LV_SIZE_CONTENT : textBoxHeight(h));
#else
    lv_obj_set_size(s_chanTextModal, modalW, LV_SIZE_CONTENT);
#endif
    lv_obj_align(s_chanTextModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_chanTextModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_chanTextModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_chanTextModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_chanTextModal, 1, 0);
    lv_obj_set_style_border_color(s_chanTextModal, lv_color_hex(0x5C86C6), 0);
    lv_obj_set_style_pad_all(s_chanTextModal, 8, 0);
#if UI_EDGE_TO_EDGE_TEXT_ENTRY
    lv_obj_set_style_pad_left(s_chanTextModal, 2, 0);
    lv_obj_set_style_pad_right(s_chanTextModal, 2, 0);
#endif
    lv_obj_set_style_pad_row(s_chanTextModal, 6, 0);
    lv_obj_set_flex_flow(s_chanTextModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_chanTextModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_move_foreground(s_chanTextBackdrop);

    lv_obj_t *title = lv_label_create(s_chanTextModal);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xD9E8FF), 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(title, editingKey ? TR("Channel Key") : TR("Channel Name"));

    s_chanTextInput = lv_textarea_create(s_chanTextModal);
    if (!s_chanTextInput) {
        closeChanTextModal();
        return;
    }
    lv_obj_set_width(s_chanTextInput, lv_pct(100));
    lv_obj_set_height(s_chanTextInput, 42);
    lv_obj_set_style_text_font(s_chanTextInput, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_chanTextInput, lv_color_hex(0xE8F1FF), 0);
    lv_obj_set_style_bg_color(s_chanTextInput, lv_color_hex(0x102B61), 0);
    lv_obj_set_style_bg_opa(s_chanTextInput, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_chanTextInput, 1, 0);
    lv_obj_set_style_border_color(s_chanTextInput, lv_color_hex(0x4C76BA), 0);
    lv_textarea_set_one_line(s_chanTextInput, true);
    // A 32-byte key is 64 hex digits; a name is at most 31 bytes.
    lv_textarea_set_max_length(s_chanTextInput, editingKey ? 64u : 31u);
    lv_textarea_set_placeholder_text(s_chanTextInput,
                                     editingKey ? TR("Key (hex or base64)") : TR("Channel name"));
    showTextareaCursor(s_chanTextInput);

    if (editingKey) {
        char b64[48] = "";
        if (s_chanEditKeyLen) mcBase64Encode(s_chanEditKey, s_chanEditKeyLen, b64, sizeof(b64));
        lv_textarea_set_text(s_chanTextInput, b64);
    } else {
        lv_textarea_set_text(s_chanTextInput, s_chanEditName);
    }

    s_chanTextStatus = lv_label_create(s_chanTextModal);
    lv_obj_set_width(s_chanTextStatus, lv_pct(100));
    lv_obj_set_style_text_font(s_chanTextStatus, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_chanTextStatus, lv_color_hex(0xA7C7FF), 0);
    lv_obj_set_style_text_align(s_chanTextStatus, LV_TEXT_ALIGN_LEFT, 0);
#if UI_TOUCH_ONLY_PROFILE
    // Left empty for a refusal reason; the keyboard's OK and Cancel speak for themselves.
    lv_label_set_text(s_chanTextStatus, "");
    // The on-screen keyboard has '=' on its symbol page.
    s_chanTextKeyboard = appendTouchTextEntry(
        s_chanTextModal, s_chanTextInput,
        [](lv_event_t *) { commitChanTextModal(); },
        [](lv_event_t *) { closeChanTextModal(); });
#else
    if (kModalCloseUsesEscape) {
        lv_label_set_text_fmt(s_chanTextStatus, TR("Enter=OK  Bksp=Erase  %s=Back"),
                              modalCloseKeyLabel());
    } else {
        lv_label_set_text_fmt(s_chanTextStatus, TR("Enter=OK  %s=Erase/Back"),
                              modalCloseKeyLabel());
    }

    if (editingKey) {
        lv_obj_t *eqRow = lv_obj_create(s_chanTextModal);
        lv_obj_set_width(eqRow, lv_pct(100));
        lv_obj_set_height(eqRow, 30);
        lv_obj_clear_flag(eqRow, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_opa(eqRow, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(eqRow, 0, 0);
        lv_obj_set_style_pad_all(eqRow, 0, 0);
        lv_obj_set_flex_flow(eqRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(eqRow, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t *eqBtn = lv_btn_create(eqRow);
        lv_obj_set_size(eqBtn, 46, 30);
        lv_obj_set_style_radius(eqBtn, 4, 0);
        lv_obj_set_style_pad_all(eqBtn, 2, 0);
        lv_obj_set_style_shadow_width(eqBtn, 0, 0);
        lv_obj_set_style_bg_color(eqBtn, lv_color_hex(0x2A4E8F), 0);
        lv_obj_set_style_bg_opa(eqBtn, LV_OPA_COVER, 0);
        lv_obj_add_event_cb(eqBtn, onChanTextEqualsPressed, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *eqLbl = lv_label_create(eqBtn);
        lv_obj_set_style_text_font(eqLbl, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(eqLbl, lv_color_hex(0xE8F1FF), 0);
        lv_label_set_text(eqLbl, "=");
        lv_obj_center(eqLbl);
    }
#endif
}

// ── Mesh events ──────────────────────────────────────────────────────────────
// Tabs for configured slots, and Global while it is on: called after either changes.
static void applyChannelSlotVisibility() {
    for (int i = 0; i < MAX_CHANNELS; i++) {
        lv_obj_t *btn = s_channelBtns[i];
        if (!lvObjValid(btn)) continue;
        if (isChatTab(i)) lv_obj_clear_flag(btn, LV_OBJ_FLAG_HIDDEN);
        else              lv_obj_add_flag(btn, LV_OBJ_FLAG_HIDDEN);
    }
}

// The open thread is read while it is on screen; any other channel with
// something unread pulses its tab.
static void mcNoteChannelActivity(int slot) {
    if (!isChatTab(slot)) return;
    const McThreadKey key = chatTabKey(slot);
    if (slot == s_activeChannel && chatScreenIsForeground() && !s_screenAsleep) {
        chatMarkRead(key);
        s_channelNeedsAttention[slot] = false;
    } else {
        s_channelNeedsAttention[slot] = chatUnread(key) > 0;
    }
}

// Redraw the open thread on the next pass without pulling the view to the
// bottom: someone scrolled up into history stays where they are.
static void chatInvalidateThread() {
    s_lastChatThreadRevision = 0;
    refreshChatView(false);
}

// Unread on the open channel is read as soon as the chat is on screen: coming
// back from Home, or waking the panel, onto a thread that moved meanwhile.
static void serviceActiveChannelRead() {
    if (!isChatTab(s_activeChannel) || !chatScreenIsForeground() || s_screenAsleep) return;
    const McThreadKey key = chatTabKey(s_activeChannel);
    if (chatUnread(key) > 0) chatMarkRead(key);
    s_channelNeedsAttention[s_activeChannel] = false;
}

// Global's tab after its switch changed. Leaving Global while it is open moves
// to the first channel.
static void applyGlobalEnabledChange() {
    applyChannelSlotVisibility();
    s_channelNeedsAttention[CHAN_GLOBAL] = false;
    mcNoteChannelActivity(CHAN_GLOBAL);
    if (!isChatTab(s_activeChannel) && isChatTab(firstChatTab())) setActiveChannel(firstChatTab());
    refreshChannelSelectorLabel();
    refreshChannelGlow(true);
    refreshChatView(true);
}

static void setGlobalChannelOn(bool on) {
    the_mesh.setGlobalEnabled(on);
    applyGlobalEnabledChange();
}

// Once per loop pass. The connection coming or going changes what an empty
// Global thread says.
static void serviceGlobalChannel() {
    static bool wasConnected = false;
    static bool begun = false;
    bool newMessage = false;
    bool changed = gcService(newMessage);
    if (!begun && gcEnabled()) {
        begun = true;
        changed = true;   // unread from before the restart
    }
    const bool connected = gcConnected();
    if (connected != wasConnected) {
        wasConnected = connected;
        changed = true;
    }
    if (!changed || !globalTabShown()) return;
    mcNoteChannelActivity(CHAN_GLOBAL);
    if (s_activeChannel == CHAN_GLOBAL) chatInvalidateThread();
    if (newMessage) triggerMessageAlert(/*isDm=*/false);
}

static void mcHandleChannelEvent(const McEvent &ev) {
    switch (ev.type) {
        case McEvt::MsgAdded:
        case McEvt::AckChanged:
            if (ev.key.is_channel) {
                const int slot = ev.key.channel_idx;
                mcNoteChannelActivity(slot);
                if (slot == s_activeChannel) chatInvalidateThread();
            } else if (isDmTab(s_activeChannel)
                       && memcmp(ev.key.pub_prefix,
                                 s_dmTabs[s_activeChannel - CHAN_DM_FIRST].prefix, 6) == 0) {
                mcNoteChannelActivity(s_activeChannel);
                chatInvalidateThread();
            } else if (ev.type == McEvt::AckChanged && isChatTab(s_activeChannel)
                       && memcmp(ev.key.pub_prefix, "\0\0\0\0\0\0", 6) == 0) {
                // A failure can arrive without its thread; redraw in case it is this one.
                chatInvalidateThread();
            }
            break;
        case McEvt::ChannelsChanged:
            s_chanMaskValid = false;
            for (int i = 0; i < MESH_CHANNELS; i++) {
                if (!isChatTab(i)) s_channelNeedsAttention[i] = false;
            }
            applyChannelSlotVisibility();
            refreshChanCfgLabels();
            if (!isChatTab(s_activeChannel) && isChatTab(firstChatTab())) {
                setActiveChannel(firstChatTab());
            } else {
                // setChannel() forgets the slot's thread; redraw from scratch.
                clearSelectedMsgContext();
                refreshChannelSelectorLabel();
                refreshChannelGlow(true);
                refreshChatView(true);
            }
            break;
        default:
            break;
    }
}
