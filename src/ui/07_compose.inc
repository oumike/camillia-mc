// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: the chat cursor, the emoji picker and the channel
// composer, sending through McMesh.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// ── Chat cursor ──────────────────────────────────────────────────────────────
// The cursor walks the open thread by message index (0 = oldest). What it is
// parked on is kept in the reply-context slots: the packet id slot holds
// index + 1 (0 = nothing selected), the sender slot is non-zero only for a
// message someone else wrote, which is what makes it something to answer.
static char s_selectedMsgSender[32] = "";

static void clearSelectedMsgContext() {
    s_selectedMsgReplyPacketId = 0;
    s_selectedMsgSenderNodeId = 0;
    s_selectedMsgText[0] = '\0';
    s_selectedMsgSender[0] = '\0';
}

static bool pagerSelectChatCursorIndex(int displayIndex) {
    const int count = isChatTab(s_activeChannel)
        ? chatMsgCount(chatTabKey(s_activeChannel)) : 0;
    if (count <= 0) {
        s_pagerChatCursorDisplayIndex = -1;
        clearSelectedMsgContext();
        s_lastRenderedChannel = -1;
        return false;
    }
    if (displayIndex < 0 || displayIndex >= count) displayIndex = count - 1;

    ChatMsg m;
    if (!chatMsgAt(chatTabKey(s_activeChannel), displayIndex, m)) {
        clearSelectedMsgContext();
        return false;
    }
    s_pagerChatCursorDisplayIndex = displayIndex;
    s_selectedMsgReplyPacketId = (uint32_t)displayIndex + 1;
    s_selectedMsgSenderNodeId = (!m.outgoing && m.sender[0]) ? 1 : 0;
    utf8util::copyTruncate(s_selectedMsgText, sizeof(s_selectedMsgText), m.body());
    utf8util::copyTruncate(s_selectedMsgSender, sizeof(s_selectedMsgSender), m.sender);
    s_lastRenderedChannel = -1;
    return true;
}

static void pagerExitChatCursorMode(bool clearSelection) {
    s_pagerChatCursorMode = false;
    s_pagerChatCursorDisplayIndex = -1;
    s_chatScrollToLatestOnce = true;
    // The cursor runs its own window; a pending grow anchor from an earlier
    // scroll-back pass does not apply once it is gone.
    s_chatWindowGrowPending = false;
    s_chatWindowAnchorActive = false;
    if (clearSelection) clearSelectedMsgContext();
    s_lastRenderedChannel = -1;
}

// Pager: moves the wheel's focus between the message and the emoji button.
static void setComposeEmojiFocus(bool on) {
    if (!lvObjValid(s_composeEmojiBtn)) on = false;
    s_composeEmojiFocused = on;
    if (lvObjValid(s_composeEmojiBtn)) {
        lv_obj_set_style_bg_color(s_composeEmojiBtn,
                                  lvColorFrom565(on ? s_ui.selectAccent : s_ui.panelStrong), 0);
        lv_obj_set_style_border_width(s_composeEmojiBtn, on ? 2 : 1, 0);
    }
    // One lit caret at a time.
    if (lvObjValid(s_composeInput)) {
        lv_obj_set_style_border_opa(s_composeInput, on ? LV_OPA_TRANSP : LV_OPA_COVER,
                                    LV_PART_CURSOR);
    }
}

static void closeComposePrompt() {
    // The emoji picker is a child of compose; never leave it orphaned.
    closeEmojiPicker();
    lvObjDeleteSafe(s_composeModal);
    s_composeModal = nullptr;
    s_composeInput = nullptr;
    s_composeKeyboard = nullptr;
    s_composeCharCount = nullptr;
    s_composeEmojiBtn = nullptr;
    s_composeEmojiFocused = false;
    s_composeTitle = nullptr;
    s_composeHint = nullptr;
    s_composeTarget = COMPOSE_TARGET_CHANNEL;
    memset(s_composeDmPrefix, 0, sizeof(s_composeDmPrefix));
    s_composeDmName[0] = '\0';
    s_composeDmType = MC_TYPE_NONE;
    s_composeReplyPacketId = 0;
    s_composeChannelIdx = s_activeChannel;
}

// Bytes the message being composed may hold: a channel post loses room to the
// "<name>: " prefix, a DM carries MAX_TEXT_LEN.
static size_t composeTextCap() {
    return s_composeTarget == COMPOSE_TARGET_DM ? the_mesh.directTextCap()
                                                : chatTextCap(McMesh::channelKey((uint8_t)s_composeChannelIdx));
}

// A send that failed leaves the composer up with the text in it, and says so
// on the hint line; Enter tries again.
static void composeShowSendError() {
    if (!lvObjValid(s_composeHint)) return;
    lv_obj_set_style_text_color(s_composeHint, lvColorFrom565(s_ui.battBad), 0);
    if (s_composeTarget == COMPOSE_TARGET_CHANNEL && isGlobalTab(s_composeChannelIdx) && !gcConnected()) {
        lv_label_set_text(s_composeHint, TR("Offline: Global needs internet"));
        return;
    }
#if UI_TOUCH_ONLY_PROFILE
    lv_label_set_text(s_composeHint, TR("Send failed"));
#else
    lv_label_set_text(s_composeHint, TR("Send failed. Enter=Retry"));
#endif
}

// ── On-device emoji picker ───────────────────────────────────────────────────
// A grid of common emoji, opened from the composer, that inserts the picked
// glyph; opened with 'e' from the chat it sends the glyph on its own.
static const char *const kEmojiTray[] = {
    // Faces
    "\U0001F600", "\U0001F602", "\U0001F603", "\U0001F604", "\U0001F609",
    "\U0001F60A", "\U0001F60D", "\U0001F618", "\U0001F60E", "\U0001F914",
    "\U0001F610", "\U0001F644", "\U0001F60F", "\U0001F622", "\U0001F62D",
    "\U0001F621", "\U0001F631", "\U0001F633", "\U0001F634", "\U0001F925",
    "\U0001F92F", "\U0001F642", "\U0001F643", "\U0001F615", "\U0001F62C",
    // Hands & people
    "\U0001F44D", "\U0001F44E", "\U0001F44C", "\U0001F44B", "\U0001F44F",
    "\U0001F64F", "\U0001F4AA", "\U0001F91D", "\U0000270C", "\U0001F44A",
    "\U0001F595",
    // Symbols
    "\U00002764", "\U0001F494", "\U0001F525", "\U00002B50", "\U00002705",
    "\U0000274C", "\U00002757", "\U00002753", "\U0001F4A1", "\U0001F4AF",
    "\U0001F440", "\U0001F4CD",
    // Celebrate & objects
    "\U0001F389", "\U0001F38A", "\U0001F381", "\U0001F680",
    // Weather & nature
    "\U00002600", "\U00002601", "\U0001F327", "\U000026A1", "\U00002744",
    "\U0001F30A",
    // Food & drink
    "\U0001F355", "\U00002615", "\U0001F37A", "\U0001F36A", "\U0001F34E",
};
constexpr int kEmojiTrayCount = (int)(sizeof(kEmojiTray) / sizeof(kEmojiTray[0]));

// Punctuation for keyboards that cannot reach it.
static const char *const kSymbolTray[] = {
    "!", "?", ".", ",", ":", ";", "'", "\"",
    "-", "_", "/", "@", "#", "&", "+", "=",
    "(", ")", "[", "]", "{", "}", "<", ">",
    "*", "%", "$", "|", "\\", "~", "^", "`",
};
constexpr int kSymbolTrayCount = (int)(sizeof(kSymbolTray) / sizeof(kSymbolTray[0]));

static const char *const *s_pickerTray  = kEmojiTray;
static int                s_pickerCount = kEmojiTrayCount;

static void refreshEmojiPickerSelection() {
    if (!s_emojiPickerModal) return;
    lv_obj_t *grid = s_emojiPickerGrid;
    if (!grid) return;
    const bool light = (s_cfg.uiMode == UI_MODE_LIGHT);
    for (int i = 0; i < s_pickerCount; i++) {
        lv_obj_t *cell = lv_obj_get_child(grid, i);
        if (!cell) continue;
        const bool sel = (i == s_emojiPickerSelection);
        lv_obj_set_style_bg_opa(cell, sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(cell, light ? lv_color_hex(0xC7D8F5)
                                              : lv_color_hex(0x2A4E8F), 0);
        lv_obj_set_style_border_width(cell, sel ? 2 : 0, 0);
        lv_obj_set_style_border_color(cell, light ? lv_color_hex(0x3A5F9E)
                                                  : lv_color_hex(0x9BC0FF), 0);
        if (sel) lv_obj_scroll_to_view(cell, LV_ANIM_OFF);
    }
}

// The Global message under the chat cursor, which an emoji sent now reacts to;
// 0 when there is none. MeshCore's own channels have no reactions.
static uint32_t chatCursorReactionTarget() {
    if (!isGlobalTab(s_activeChannel) || !s_pagerChatCursorMode
        || s_pagerChatCursorDisplayIndex < 0) {
        return 0;
    }
    ChatMsg m;
    return chatMsgAt(chatTabKey(s_activeChannel),
                     s_pagerChatCursorDisplayIndex, m) ? m.global_id : 0;
}

// A message to a contact. A repeater reads anything sent to it as a command; a
// room server takes plain text as a post.
static bool dmSend(const uint8_t prefix[6], uint8_t type, const char *text) {
    if (type == MC_TYPE_REPEATER) return the_mesh.sendCli(prefix, text);
    if (type == MC_TYPE_ROOM) return the_mesh.sendRoomPost(prefix, text);
    return the_mesh.sendDirectText(prefix, text);
}

static bool chatSendToTab(int tab, const char *text) {
    if (!isDmTab(tab)) return chatSend(chatTabKey(tab), text);
    const uint8_t *prefix = s_dmTabs[tab - CHAN_DM_FIRST].prefix;
    ContactInfo ci;
    return the_mesh.contactByPrefix(prefix, ci) && dmSend(prefix, ci.type, text);
}

// One glyph, sent on its own to the open channel or conversation.
static void sendQuickEmoji(const char *emoji, uint32_t reactTo) {
    if (!emoji || !emoji[0] || !isChatTab(s_activeChannel)) return;
    const bool sent = reactTo ? chatReact(reactTo, emoji)
                              : chatSendToTab(s_activeChannel, emoji);
    if (!sent) {
        openCfgActionMessageModal(isGlobalTab(s_activeChannel) && !gcConnected()
                                      ? TR("Offline: Global needs internet")
                                      : TR("Message could not be sent."),
                                  TR("Send failed"));
        return;
    }
    refreshChatView(true);
}

static void emojiPickerStep(int delta) {
    if (delta == 0 || s_pickerCount <= 0) return;
    int nxt = s_emojiPickerSelection + delta;
    if (s_emojiPickerWrap) {
        nxt = ((nxt % s_pickerCount) + s_pickerCount) % s_pickerCount;
    } else {
        if (nxt < 0) nxt = 0;
        if (nxt >= s_pickerCount) nxt = s_pickerCount - 1;
    }
    if (nxt == s_emojiPickerSelection) return;
    s_emojiPickerSelection = nxt;
    refreshEmojiPickerSelection();
}

// Hold-to-repeat for the tray cursor.
static constexpr uint32_t kEmojiRepeatDelayMs    = 1000;
static constexpr uint32_t kEmojiRepeatIntervalMs = 120;

static void serviceEmojiPickerRepeat(uint32_t nowMs) {
    if (!s_emojiPickerModal || s_emojiPickerRepeatDelta == 0) return;
    if (keyboardHeldKey() == KEY_NONE) {
        s_emojiPickerRepeatDelta = 0;
        return;
    }
    if (keyboardHeldMs() < kEmojiRepeatDelayMs) return;
    if ((uint32_t)(nowMs - s_emojiPickerRepeatLastMs) < kEmojiRepeatIntervalMs) return;
    s_emojiPickerRepeatLastMs = nowMs;
    emojiPickerStep(s_emojiPickerRepeatDelta);
}

// "That went in", while the tray hides the message box it went into.
static void showEmojiInsertToast(const char *glyph) {
    if (!lvObjValid(s_emojiPickerModal) || !glyph || !glyph[0]) return;

    lv_obj_t *toast = lv_obj_create(s_emojiPickerModal);
    if (!toast) return;
    lv_obj_remove_style_all(toast);
    lv_obj_add_flag(toast, LV_OBJ_FLAG_FLOATING);
    lv_obj_clear_flag(toast, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(toast, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_set_style_radius(toast, 6, 0);
    lv_obj_set_style_pad_hor(toast, 8, 0);
    lv_obj_set_style_pad_ver(toast, 3, 0);
    lv_obj_set_style_bg_color(toast, lv_color_hex(0x16386F), 0);
    lv_obj_set_style_bg_opa(toast, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(toast, 1, 0);
    lv_obj_set_style_border_color(toast, lv_color_hex(0x8FB5E6), 0);

    lv_obj_t *lbl = lv_label_create(toast);
    if (lbl) {
        lv_obj_set_style_text_font(lbl, emojiFont(&lv_font_montserrat_12), 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xE8F1FF), 0);
        char buf[32];
        snprintf(buf, sizeof(buf), "%s added", glyph);
        setLabelTextEmojiSafe(lbl, buf);
        lv_obj_center(lbl);
    }
    lv_obj_move_foreground(toast);
    lv_obj_delete_delayed(toast, 900);
}

static void emojiPickerActivate(int idx) {
    if (idx < 0 || idx >= s_pickerCount) return;
    if (s_emojiPickerSendMode) {
        const uint32_t reactTo = s_emojiPickerTapbackId;   // closing clears it
        closeEmojiPicker();   // one-shot: tear the tray down before the send refresh
        sendQuickEmoji(s_pickerTray[idx], reactTo);
        return;
    }
    if (s_composeInput) {
        lv_textarea_add_text(s_composeInput, s_pickerTray[idx]);
        updateComposeCharCount();
        if (s_pickerTray != kSymbolTray) showEmojiInsertToast(s_pickerTray[idx]);
    }
    // The symbol tray is one-shot; emoji stay up for picking several in a row.
    if (s_pickerTray == kSymbolTray) closeEmojiPicker();
}

static void onEmojiCellPressed(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!s_emojiPickerSendMode) {
        s_emojiPickerSelection = idx;
        refreshEmojiPickerSelection();
    }
    emojiPickerActivate(idx);
}

static void onEmojiBackdropPressed(lv_event_t *e) {
    if (lv_event_get_target_obj(e) != s_emojiPickerBackdrop) return;
    closeEmojiPicker();
}

static void closeEmojiPicker() {
    if (lvObjValid(s_emojiPickerBackdrop)) {
        lv_obj_del(s_emojiPickerBackdrop);
    } else if (lvObjValid(s_emojiPickerModal)) {
        lv_obj_del(s_emojiPickerModal);
    }
    s_emojiPickerBackdrop = nullptr;
    s_emojiPickerModal = nullptr;
    s_emojiPickerGrid = nullptr;
    s_emojiPickerTapbackId = 0;
    s_emojiPickerRepeatDelta = 0;
    s_emojiPickerWrap = false;
}

#if defined(DEVICE_TDECK_PRO)
// Page buttons under the tray (T-Deck Pro). Dragging a list on the e-paper
// panel is miserable -- every intermediate position is a partial refresh -- so
// a tap moves exactly one screenful of whole rows, unanimated, which is one
// redraw. The highlight moves to the first cell of the page landed on, so
// Enter and the keys carry on from what is on screen instead of jumping back.
static void emojiPickerPage(int dir) {
    if (!s_emojiPickerModal) return;
    lv_obj_t *grid = s_emojiPickerGrid;
    if (!grid || s_emojiPickerCols < 1) return;
    const int rowH = s_emojiPickerCell + 2;                       // cell + pad_row
    int rows = (int)lv_obj_get_content_height(grid) / rowH;
    if (rows < 1) rows = 1;
    lv_obj_update_layout(grid);
    const int32_t y = lv_obj_get_scroll_y(grid);
    const int32_t maxY = y + lv_obj_get_scroll_bottom(grid);
    int32_t target = y + dir * rows * rowH;
    target = (target / rowH) * rowH;                              // whole rows
    if (target < 0) target = 0;
    if (target > maxY) target = maxY;
    if (target != y) lv_obj_scroll_to_y(grid, target, LV_ANIM_OFF);
    int first = (int)((target + rowH - 1) / rowH) * s_emojiPickerCols;
    if (first >= s_pickerCount) first = s_pickerCount - 1;
    if (first < 0) first = 0;
    s_emojiPickerSelection = first;
    refreshEmojiPickerSelection();
}

static lv_obj_t *emojiPickerPageBtn(lv_obj_t *row, const char *text, int dir) {
    lv_obj_t *btn = lv_btn_create(row);
    if (!btn) return nullptr;
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_height(btn, lv_pct(100));
    lv_obj_set_style_radius(btn, 4, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_bg_color(btn, lv_color_make(0xFF, 0xFF, 0xFF), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_make(0, 0, 0), 0);
    lv_obj_add_event_cb(btn,
                        [](lv_event_t *e) {
                            emojiPickerPage((int)(intptr_t)lv_event_get_user_data(e));
                        },
                        LV_EVENT_CLICKED, (void *)(intptr_t)dir);
    lv_obj_t *lbl = lv_label_create(btn);
    if (!lbl) return nullptr;
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
    lv_label_set_text(lbl, text);
    lv_obj_center(lbl);
    return btn;
}
#endif

static void openEmojiPicker(bool sendMode, bool symbolTray) {
    if (!s_rootScreen || s_emojiPickerModal) return;
    s_pickerTray  = symbolTray ? kSymbolTray : kEmojiTray;
    s_pickerCount = symbolTray ? kSymbolTrayCount : kEmojiTrayCount;
    if (symbolTray) sendMode = false;
    s_emojiPickerSendMode = sendMode;
    s_emojiPickerSelection = 0;
    s_emojiPickerWrap = false;
    s_emojiPickerTapbackId = sendMode ? chatCursorReactionTarget() : 0;

    const int w = lv_disp_get_hor_res(NULL);
    const int h = lv_disp_get_ver_res(NULL);
    int modalW = w - 12;
    if (modalW > 340) modalW = 340;

#if EMOJI_PICKER_LARGE
    const lv_font_t *cellBase = &lv_font_montserrat_24;
    const int cell = (w <= 160) ? 24 : 38;
#else
    const lv_font_t *cellBase = &lv_font_montserrat_18;   // no 24 px emoji face
    const int cell = (w <= 160) ? 24 : 30;
#endif
    const lv_font_t *cellFont = symbolTray ? cellBase : emojiFont(cellBase);

    s_emojiPickerBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_emojiPickerBackdrop, w, h);
    lv_obj_align(s_emojiPickerBackdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_emojiPickerBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_emojiPickerBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_emojiPickerBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_emojiPickerBackdrop, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_emojiPickerBackdrop, 0, 0);
    lv_obj_set_style_pad_all(s_emojiPickerBackdrop, 0, 0);
    lv_obj_add_event_cb(s_emojiPickerBackdrop, onEmojiBackdropPressed, LV_EVENT_CLICKED, nullptr);

    s_emojiPickerModal = lv_obj_create(s_emojiPickerBackdrop);
    lv_obj_set_width(s_emojiPickerModal, modalW);
    lv_obj_set_height(s_emojiPickerModal, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(s_emojiPickerModal, (h > 40) ? (h - 14) : LV_SIZE_CONTENT, 0);
    lv_obj_align(s_emojiPickerModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_emojiPickerModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_emojiPickerModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_emojiPickerModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_emojiPickerModal, 1, 0);
    lv_obj_set_style_border_color(s_emojiPickerModal, lv_color_hex(0x5C86C6), 0);
    lv_obj_set_style_pad_all(s_emojiPickerModal, 6, 0);
    lv_obj_set_style_pad_row(s_emojiPickerModal, 4, 0);
    lv_obj_set_flex_flow(s_emojiPickerModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_emojiPickerModal, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_move_foreground(s_emojiPickerBackdrop);

#if UI_TOUCH_ONLY_PROFILE
    // A tap picks; the X (or the backdrop) closes. The X floats, so the grid
    // starts below a gap its own height.
    lv_obj_t *xGap = lv_obj_create(s_emojiPickerModal);
    lv_obj_remove_style_all(xGap);
    lv_obj_set_size(xGap, lv_pct(100), kHeltecCloseXSize);
    appendHeltecCloseX(s_emojiPickerModal, [](lv_event_t *) { closeEmojiPicker(); });
#else
    lv_obj_t *hint = lv_label_create(s_emojiPickerModal);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xA7C7FF), 0);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text_fmt(hint, symbolTray ? TR("Move • Enter=Insert • %s=Close")
                                : s_emojiPickerTapbackId ? TR("Move • Enter=React • %s=Close")
                                : sendMode ? TR("Move • Enter=Send • %s=Close")
                                           : TR("Move • Enter=Add • %s=Close"),
                          modalCloseKeyLabel());
#endif

    lv_obj_t *grid = lv_obj_create(s_emojiPickerModal);
    s_emojiPickerGrid = grid;
    lv_obj_remove_style_all(grid);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
#if defined(DEVICE_TDECK_PRO)
    // 30 px less for the page buttons under the grid.
    lv_obj_set_style_max_height(grid, (h > 90) ? (h - 74) : LV_SIZE_CONTENT, 0);
#else
    lv_obj_set_style_max_height(grid, (h > 60) ? (h - 44) : LV_SIZE_CONTENT, 0);
#endif
    lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(grid, 2, 0);
    lv_obj_set_style_pad_column(grid, 2, 0);
    static constexpr int kEmojiScrollbarGutter = 4;
    lv_obj_set_style_pad_right(grid, kEmojiScrollbarGutter, 0);
    lv_obj_set_style_width(grid, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(grid, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(grid, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(grid, LV_OPA_70, LV_PART_SCROLLBAR);

    // Cells per row, from the numbers the grid is built with, so up/down move
    // a row rather than one cell.
    s_emojiPickerCols = (modalW - 12 - kEmojiScrollbarGutter + 2) / (cell + 2);
    if (s_emojiPickerCols < 1) s_emojiPickerCols = 1;
    s_emojiPickerCell = cell;

    for (int i = 0; i < s_pickerCount; i++) {
        lv_obj_t *c = lv_obj_create(grid);
        if (!c) {
            closeEmojiPicker();   // out of LVGL pool: no half-built grid
            return;
        }
        lv_obj_remove_style_all(c);
        lv_obj_set_size(c, cell, cell);
        lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(c, 4, 0);
        lv_obj_add_event_cb(c, onEmojiCellPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *g = lv_label_create(c);
        if (!g) {
            closeEmojiPicker();
            return;
        }
        lv_obj_set_style_text_font(g, cellFont, 0);
        // The emoji font is monochrome: glyphs take the label's text colour.
        lv_obj_set_style_text_color(g,
                                    (s_cfg.uiMode == UI_MODE_LIGHT)
                                        ? lv_color_hex(0x16233A)
                                        : lv_color_hex(0xFFFFFF),
                                    0);
        setLabelTextEmojiSafe(g, s_pickerTray[i]);
        lv_obj_center(g);
    }

#if defined(DEVICE_TDECK_PRO)
    lv_obj_t *pager = lv_obj_create(s_emojiPickerModal);
    if (!pager) {
        closeEmojiPicker();
        return;
    }
    lv_obj_remove_style_all(pager);
    lv_obj_set_size(pager, lv_pct(100), 26);
    lv_obj_clear_flag(pager, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_column(pager, 6, 0);
    lv_obj_set_flex_flow(pager, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pager, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (!emojiPickerPageBtn(pager, TR("Page Up"), -1)
        || !emojiPickerPageBtn(pager, TR("Page Down"), 1)) {
        closeEmojiPicker();
        return;
    }
#endif

    refreshEmojiPickerSelection();
}

// One caret that looks the same in every state. Keys reach these boxes by hand,
// not through an LVGL group, so the theme's FOCUSED-only cursor style would
// leave the caret invisible; the part is restyled for the default state.
static void showTextareaCursor(lv_obj_t *ta) {
    if (!ta) return;
    lv_obj_remove_style(ta, NULL, LV_PART_CURSOR | LV_STATE_ANY);
    lv_obj_set_style_border_side(ta, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_border_width(ta, 2, LV_PART_CURSOR);
    lv_obj_set_style_border_color(ta, lv_color_hex(0xE8F1FF), LV_PART_CURSOR);
    lv_obj_set_style_border_opa(ta, LV_OPA_COVER, LV_PART_CURSOR);
    lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(ta, 500, LV_PART_CURSOR);
    lv_obj_add_flag(ta, LV_OBJ_FLAG_CLICKABLE);
    lv_textarea_set_cursor_click_pos(ta, true);
    lv_textarea_set_cursor_pos(ta, LV_TEXTAREA_CURSOR_LAST);
}

// A CLI command to a repeater, rather than a message.
static bool composeIsCommand() {
    return s_composeTarget == COMPOSE_TARGET_DM && s_composeDmType == MC_TYPE_REPEATER;
}

// Names the destination channel in the composer's title row.
static void composeSetTitle(bool isReply) {
    if (!lvObjValid(s_composeTitle)) return;
    const char *kind = isReply ? TR("Reply") : TR("New Message");
    if (s_composeTarget == COMPOSE_TARGET_DM && s_composeDmType == MC_TYPE_REPEATER) {
        kind = TR("Command");
    } else if (s_composeTarget == COMPOSE_TARGET_DM && s_composeDmType == MC_TYPE_ROOM) {
        kind = TR("Room post");
    }
    const char *icon = isReply ? LV_SYMBOL_NEW_LINE : LV_SYMBOL_EDIT;
    char text[80];
    const char *chan = s_composeTarget == COMPOSE_TARGET_DM ? s_composeDmName
                                                           : channelName(s_composeChannelIdx);
    if (!chan || !chan[0]) chan = s_composeTarget == COMPOSE_TARGET_DM ? "?" : TR("Channel");
    snprintf(text, sizeof(text), "%s  %s: %s", icon, kind, chan);
    lv_label_set_text(s_composeTitle, text);
}

// ── Composer look ────────────────────────────────────────────────────────────
// Every colour comes from s_ui, the palette the active theme derives.
static void composeStyleModal(lv_obj_t *modal, int modalW, int modalH) {
    if (!modal) return;
    const bool fullW = modalW >= (int)lv_disp_get_hor_res(NULL);
    const bool fullH = modalH >= (int)lv_disp_get_ver_res(NULL);
    lv_obj_set_style_bg_color(modal, lvColorFrom565(s_ui.panelBg), 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(modal, 1, 0);
    lv_obj_set_style_border_color(modal, lvColorFrom565(s_ui.dividerHi), 0);
    lv_obj_set_style_radius(modal, fullW ? 0 : 6, 0);
    if (!fullW && !fullH) {
        lv_obj_set_style_shadow_color(modal, lvColorFrom565(s_ui.accent), 0);
        lv_obj_set_style_shadow_width(modal, 16, 0);
        lv_obj_set_style_shadow_spread(modal, 0, 0);
        lv_obj_set_style_shadow_opa(modal, LV_OPA_40, 0);
    } else {
        lv_obj_set_style_shadow_width(modal, 0, 0);
    }
}

static void composeStyleTitle(lv_obj_t *title) {
    if (!title) return;
    lv_obj_set_style_text_color(title, lvColorFrom565(s_ui.accent), 0);
}

static void composeStyleInput(lv_obj_t *ta) {
    if (!ta) return;
    lv_obj_set_style_text_color(ta, lvColorFrom565(s_ui.textMain), 0);
    lv_obj_set_style_bg_color(ta, lvColorFrom565(s_ui.inputBg), 0);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ta, 5, 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_border_color(ta, lvColorFrom565(s_ui.dividerHi), 0);
    lv_obj_set_style_border_color(ta, lvColorFrom565(s_ui.accent), LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(ta, lvColorFrom565(s_ui.accent), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(ta, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(ta, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_text_color(ta, lvColorFrom565(s_ui.textDim), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(ta, lvColorFrom565(s_ui.cursor), LV_PART_CURSOR);
}

static void composeStyleMeta(lv_obj_t *lbl) {
    if (!lbl) return;
    lv_obj_set_style_text_color(lbl, lvColorFrom565(s_ui.textDim), 0);
}

// MeshCore has no reply threading on channels. A reply is a new message that
// starts by mentioning the sender, "@[name] ", the way the phone apps write it.
static void openComposePrompt(uint32_t replyPacketId,
                              const char *replyText,
                              bool allowSelectedReplyFallback) {
    LV_UNUSED(replyText);
    if (!s_rootScreen) return;
    if (!isChatTab(s_activeChannel)) return;
    if (isDmTab(s_activeChannel)) {
        const DmTab &dm = s_dmTabs[s_activeChannel - CHAN_DM_FIRST];
        ContactInfo ci;
        if (!the_mesh.contactByPrefix(dm.prefix, ci)) {
            openCfgActionMessageModal(TR("No longer a contact; wait for its next advert."),
                                      TR("Direct message"));
            return;
        }
        openDmComposePrompt(dm.prefix, dm.name);
        return;
    }

    if (allowSelectedReplyFallback && replyPacketId == 0 && s_selectedMsgReplyPacketId != 0) {
        replyPacketId = s_selectedMsgReplyPacketId;
    }
    // Only someone else's message is something to answer.
    const bool isReply = replyPacketId != 0 && s_selectedMsgSenderNodeId != 0
                         && s_selectedMsgSender[0];

    // closeComposePrompt() clears the selection-derived values; take them first.
    char mention[48] = "";
    if (isReply) snprintf(mention, sizeof(mention), "@[%s] ", s_selectedMsgSender);

    closeComposePrompt();

    s_composeTarget = COMPOSE_TARGET_CHANNEL;
    s_composeReplyPacketId = isReply ? replyPacketId : 0;
    s_composeChannelIdx = s_activeChannel;
    composeBuildModal(isReply, mention);
}

// A new direct message to one contact.
static void openDmComposePrompt(const uint8_t prefix[6], const char *name) {
    if (!s_rootScreen || !prefix) return;
    closeComposePrompt();
    s_composeTarget = COMPOSE_TARGET_DM;
    memcpy(s_composeDmPrefix, prefix, sizeof(s_composeDmPrefix));
    snprintf(s_composeDmName, sizeof(s_composeDmName), "%s", name ? name : "");
    ContactInfo ci;
    s_composeDmType = the_mesh.contactByPrefix(prefix, ci) ? ci.type : MC_TYPE_NONE;
    composeBuildModal(/*isReply=*/false, nullptr);
}

#if UI_TOUCH_ONLY_PROFILE
// ── Touch-only composer (from camillia-mt's UI_TOUCH_ONLY_PROFILE blocks) ────
// Shift on the on-screen keyboard works as on a phone: an up arrow in place of
// LVGL's "ABC", one tap capitalises the next character only, a second tap in a
// row locks caps, a third goes back to lower case. Caps lock is its own mode
// (USER_1, the upper-case layout) so its key can read differently: the arrow
// with a bar under it. LVGL's own handler still does everything else; it only
// gets the shift key taken away from it, since it would type the arrow glyph.
#define OSK_SHIFT_KEY LV_SYMBOL_UP
#define OSK_CAPS_KEY  LV_SYMBOL_UPLOAD
#define OSK_CTRL(x)   ((lv_buttonmatrix_ctrl_t)(x))
#define OSK_KB_BTN(w) OSK_CTRL(LV_BUTTONMATRIX_CTRL_POPOVER | (w))
#define OSK_FN(w)     OSK_CTRL(LV_KEYBOARD_CTRL_BUTTON_FLAGS | (w))
#define OSK_CHK(w)    OSK_CTRL(LV_BUTTONMATRIX_CTRL_CHECKED | (w))

static const char *const kOskMapLower[] = {
    "1#", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", LV_SYMBOL_BACKSPACE, "\n",
    OSK_SHIFT_KEY, "a", "s", "d", "f", "g", "h", "j", "k", "l", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
    LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""};
static const char *const kOskMapUpper[] = {
    "1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", LV_SYMBOL_BACKSPACE, "\n",
    OSK_SHIFT_KEY, "A", "S", "D", "F", "G", "H", "J", "K", "L", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
    LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""};
static const char *const kOskMapCaps[] = {
    "1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", LV_SYMBOL_BACKSPACE, "\n",
    OSK_CAPS_KEY, "A", "S", "D", "F", "G", "H", "J", "K", "L", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
    LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""};
// One control map serves all three: the layouts differ only in key labels.
static const lv_buttonmatrix_ctrl_t kOskCtrlText[] = {
    OSK_FN(5), OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_KB_BTN(4),
    OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_KB_BTN(4), OSK_CHK(7),
    OSK_FN(6), OSK_KB_BTN(3), OSK_KB_BTN(3), OSK_KB_BTN(3), OSK_KB_BTN(3), OSK_KB_BTN(3),
    OSK_KB_BTN(3), OSK_KB_BTN(3), OSK_KB_BTN(3), OSK_KB_BTN(3), OSK_CHK(7),
    OSK_CHK(OSK_KB_BTN(1)), OSK_CHK(OSK_KB_BTN(1)), OSK_KB_BTN(1), OSK_KB_BTN(1),
    OSK_KB_BTN(1), OSK_KB_BTN(1), OSK_KB_BTN(1), OSK_KB_BTN(1), OSK_KB_BTN(1),
    OSK_CHK(OSK_KB_BTN(1)), OSK_CHK(OSK_KB_BTN(1)), OSK_CHK(OSK_KB_BTN(1)),
    OSK_FN(2), OSK_CHK(2), OSK_CTRL(6), OSK_CHK(2), OSK_FN(2)};

static constexpr lv_keyboard_mode_t OSK_MODE_CAPS_LOCK = LV_KEYBOARD_MODE_USER_1;

static void onScreenKeyboardEvent(lv_event_t *e) {
    lv_obj_t *kb = (lv_obj_t *)lv_event_get_current_target(e);
    const uint32_t id = lv_buttonmatrix_get_selected_button(kb);
    const char *txt = (id == LV_BUTTONMATRIX_BUTTON_NONE)
                          ? nullptr
                          : lv_buttonmatrix_get_button_text(kb, id);
    const lv_keyboard_mode_t mode = lv_keyboard_get_mode(kb);
    if (txt && (!strcmp(txt, OSK_SHIFT_KEY) || !strcmp(txt, OSK_CAPS_KEY))) {
        if (mode == LV_KEYBOARD_MODE_TEXT_UPPER) {
            lv_keyboard_set_mode(kb, OSK_MODE_CAPS_LOCK);
        } else if (mode == OSK_MODE_CAPS_LOCK) {
            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
        } else {
            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_UPPER);
        }
        return;
    }
    // A one-shot shift is spent by anything that types: not by the arrows,
    // backspace, OK or close (symbol glyphs, all starting 0xEF) or "1#".
    const bool consumesShift = mode == LV_KEYBOARD_MODE_TEXT_UPPER && txt
                               && (uint8_t)txt[0] != 0xEF && strcmp(txt, "1#") != 0;
    lv_keyboard_def_event_cb(e);
    if (consumesShift && lvObjValid(kb)
        && lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_TEXT_UPPER) {
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    }
}

static void installOnScreenKeyboardShift(lv_obj_t *keyboard) {
    // The maps are LVGL globals shared by every keyboard; setting them again
    // for each new one is harmless.
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER, kOskMapLower, kOskCtrlText);
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_UPPER, kOskMapUpper, kOskCtrlText);
    lv_keyboard_set_map(keyboard, OSK_MODE_CAPS_LOCK, kOskMapCaps, kOskCtrlText);
    lv_obj_remove_event_cb(keyboard, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(keyboard, onScreenKeyboardEvent, LV_EVENT_VALUE_CHANGED, nullptr);
}

// Whether the on-screen keyboard is a fixed height on the bottom edge rather
// than filling what the screen has left: the CrowPanel 3.5" upright, where that
// would be most of its 480 px (camillia-mt).
static inline bool oskFixedHeight() {
#if defined(DEVICE_CROWPANEL_35)
    return uiPortrait();
#elif defined(DEVICE_TDISPLAY_P4)
    return true;
#else
    return false;
#endif
}

// Whether a one-line text box is short of height for that keyboard: the P4 in
// landscape. The box then takes the whole screen and the keyboard what is left.
static inline bool textBoxIsTight() {
#if defined(DEVICE_TDISPLAY_P4)
    return !uiPortrait();
#else
    return false;
#endif
}

// Height of a one-line text box that holds the on-screen keyboard.
static inline int textBoxHeight(int screenH) { return textBoxIsTight() ? screenH : screenH - 18; }

static void configureOnScreenKeyboard(lv_obj_t *keyboard) {
    if (!keyboard) return;
    installOnScreenKeyboardShift(keyboard);
    lv_obj_set_width(keyboard, lv_pct(100));
    if (oskFixedHeight()) {
        lv_obj_set_flex_grow(keyboard, 0);
#if defined(DEVICE_TDISPLAY_P4)
        // Landscape is only 256 px tall: half of it, so the text stays in view.
        lv_obj_set_height(keyboard, uiPortrait() ? 150 : (int)lv_disp_get_ver_res(NULL) / 2);
#else
        lv_obj_set_height(keyboard, 150);   // about 24 mm
#endif
    } else {
        lv_obj_set_flex_grow(keyboard, 1);
    }
#if UI_EDGE_TO_EDGE_TEXT_ENTRY
    // Text entry owns the screen (Wio Tracker L2). Remove keyboard chrome
    // and keep only a one-pixel key gap so the narrow QWERTY rows spend their
    // width on tap targets rather than nested modal/theme padding.
    lv_obj_set_style_border_width(keyboard, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(keyboard, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(keyboard, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_row(keyboard, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(keyboard, 1, LV_PART_ITEMS);
#endif
#if defined(DEVICE_TDISPLAY_P4)
    // The whole width of the screen: out over the box's own border and padding.
    if (lv_obj_t *box = lv_obj_get_parent(keyboard)) {
        lv_obj_set_width(keyboard, lv_disp_get_hor_res(NULL));
        lv_obj_set_style_translate_x(keyboard,
                                     -(lv_obj_get_style_border_width(box, LV_PART_MAIN)
                                       + lv_obj_get_style_pad_left(box, LV_PART_MAIN)), 0);
    }
#endif
}

// Touch buttons. Send is the one filled in the accent; Cancel and the emoji
// opener are quiet raised surfaces, so the eye lands on the thing you came to
// press. Pressed darkens toward the card rather than LVGL's stock recolour.
static void composeStyleButton(lv_obj_t *btn, bool primary) {
    if (!btn) return;
    const uint16_t face = primary ? s_ui.accent : s_ui.panelStrong;
    lv_obj_set_style_bg_color(btn, lvColorFrom565(face), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, lvColorFrom565(blend565(face, s_ui.panelBg, 90)),
                              LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_width(btn, primary ? 0 : 1, 0);
    lv_obj_set_style_border_color(btn, lvColorFrom565(s_ui.dividerHi), 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_text_color(btn, lvColorFrom565(primary ? s_ui.textOnAccent : s_ui.textMain), 0);
}

// The bottom of a touch text box (channel fields, settings text): a
// Cancel/OK row and, unless a physical keyboard is attached, an on-screen one
// bound to `ta`, whose OK and hide keys do the same as the buttons. Returns the
// on-screen keyboard, or null.
static lv_obj_t *appendTouchTextEntry(lv_obj_t *modal, lv_obj_t *ta,
                                      lv_event_cb_t onOk, lv_event_cb_t onCancel) {
    lv_obj_t *btnRow = lv_obj_create(modal);
    lv_obj_set_width(btnRow, lv_pct(100));
    lv_obj_set_height(btnRow, 30);
    lv_obj_clear_flag(btnRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(btnRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btnRow, 0, 0);
    lv_obj_set_style_pad_all(btnRow, 0, 0);
    lv_obj_set_style_pad_column(btnRow, 4, 0);
    lv_obj_set_flex_flow(btnRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btnRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *cancelBtn = lv_btn_create(btnRow);
    lv_obj_set_flex_grow(cancelBtn, 1);
    lv_obj_set_height(cancelBtn, lv_pct(100));
    composeStyleButton(cancelBtn, /*primary=*/false);
    lv_obj_add_event_cb(cancelBtn, onCancel, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *cancelLbl = lv_label_create(cancelBtn);
    lv_obj_set_style_text_font(cancelLbl, &lv_font_montserrat_10, 0);
    lv_label_set_text(cancelLbl, TR("Cancel"));
    lv_obj_center(cancelLbl);

    lv_obj_t *okBtn = lv_btn_create(btnRow);
    lv_obj_set_flex_grow(okBtn, 1);
    lv_obj_set_height(okBtn, lv_pct(100));
    composeStyleButton(okBtn, /*primary=*/true);
    lv_obj_add_event_cb(okBtn, onOk, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *okLbl = lv_label_create(okBtn);
    lv_obj_set_style_text_font(okLbl, &lv_font_montserrat_10, 0);
    lv_label_set_text(okLbl, TR("OK"));
    lv_obj_center(okLbl);

    if (keyboardAttached()) return nullptr;
    if (oskFixedHeight() && !textBoxIsTight()) {   // takes up the slack, so the keyboard sits at the bottom
        lv_obj_t *spacer = lv_obj_create(modal);
        lv_obj_remove_style_all(spacer);
        lv_obj_set_size(spacer, 1, 0);
        lv_obj_set_flex_grow(spacer, 1);
    }
    lv_obj_t *kb = lv_keyboard_create(modal);
    configureOnScreenKeyboard(kb);
    if (textBoxIsTight()) {
        lv_obj_set_height(kb, 0);
        lv_obj_set_flex_grow(kb, 1);
    }
    lv_keyboard_set_textarea(kb, ta);
    lv_obj_add_event_cb(kb, onOk, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(kb, onCancel, LV_EVENT_CANCEL, nullptr);
    return kb;
}

// Holds every insert -- a key, an emoji from the tray -- to the message's byte
// cap before it lands, cut at a whole code point (mcUtf8InsertFits).
// onComposeInputChanged() still trims anything that slips past, so the rule is
// the one the physical keyboard follows. The keyboard's Enter is dropped: a
// mesh message is one line, and OK sends.
static void composeKeyboardCapInsert(lv_event_t *e) {
    lv_obj_t *ta = lv_event_get_target_obj(e);
    const char *ins = (const char *)lv_event_get_param(e);
    if (!ta || !ins) return;
    if (strcmp(ins, "\n") == 0) {
        lv_textarea_set_insert_replace(ta, "");
        return;
    }
    const char *cur = lv_textarea_get_text(ta);
    const size_t curLen = cur ? strlen(cur) : 0;
    const size_t insLen = strlen(ins);
    const size_t fits = mcUtf8InsertFits(curLen, ins, composeTextCap());
    if (fits >= insLen) return;
    // LVGL copies the replacement after this callback returns.
    static char s_capInsert[sizeof(ChatMsg::long_text)];
    const size_t n = fits < sizeof(s_capInsert) - 1 ? fits : sizeof(s_capInsert) - 1;
    memcpy(s_capInsert, ins, n);
    s_capInsert[n] = '\0';
    lv_textarea_set_insert_replace(ta, s_capInsert);
}

// Full screen: title, message box, count, a row of Emoji/Cancel/Send, and the
// on-screen keyboard filling the rest. With a physical keyboard attached there
// is no on-screen one and the message box takes its room. Checked as compose
// opens; attaching or removing one mid-message takes effect on the next.
static void composeBuildTouchModal(bool isReply, const char *mention) {
#if UI_EDGE_TO_EDGE_TEXT_ENTRY
    int modalW = lv_disp_get_hor_res(NULL);
#else
    int modalW = lv_disp_get_hor_res(NULL) - 8;
#endif
    int modalH = lv_disp_get_ver_res(NULL) - 8;
    if (modalW < 180) modalW = lv_disp_get_hor_res(NULL);
    if (modalH < 120) modalH = lv_disp_get_ver_res(NULL);

    s_composeModal = lv_obj_create(s_rootScreen);
    if (oskFixedHeight() && !keyboardAttached()) {
        // As tall as what it holds, on the bottom edge: the chat stays in view.
        lv_obj_set_size(s_composeModal, modalW, LV_SIZE_CONTENT);
        lv_obj_align(s_composeModal, LV_ALIGN_BOTTOM_MID, 0, -4);
    } else {
        lv_obj_set_size(s_composeModal, modalW, modalH);
        lv_obj_align(s_composeModal, LV_ALIGN_CENTER, 0, 0);
    }
    lv_obj_clear_flag(s_composeModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_composeModal, LV_OBJ_FLAG_CLICKABLE);
    composeStyleModal(s_composeModal, modalW, modalH);
    lv_obj_set_style_pad_all(s_composeModal, 4, 0);
#if UI_EDGE_TO_EDGE_TEXT_ENTRY
    lv_obj_set_style_pad_left(s_composeModal, 2, 0);
    lv_obj_set_style_pad_right(s_composeModal, 2, 0);
#endif
    lv_obj_set_style_pad_bottom(s_composeModal, 2, 0);
    lv_obj_set_style_pad_row(s_composeModal, 2, 0);
    lv_obj_set_flex_flow(s_composeModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_composeModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *title = lv_label_create(s_composeModal);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_10, 0);
    composeStyleTitle(title);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    s_composeTitle = title;
    composeSetTitle(isReply);

    s_composeInput = lv_textarea_create(s_composeModal);
    if (!s_composeInput) {
        closeComposePrompt();
        return;
    }
    lv_obj_set_width(s_composeInput, lv_pct(100));
    const bool physicalKeys = keyboardAttached();
    if (physicalKeys) lv_obj_set_flex_grow(s_composeInput, 1);
    else              lv_obj_set_height(s_composeInput, 44);
    lv_obj_set_style_text_font(s_composeInput, emojiFont(&lv_font_montserrat_14), 0);
    lv_textarea_set_one_line(s_composeInput, !physicalKeys);
    lv_textarea_set_max_length(s_composeInput, (uint32_t)composeTextCap());
    lv_textarea_set_placeholder_text(s_composeInput, TR("Type message..."));
    showTextareaCursor(s_composeInput);
    composeStyleInput(s_composeInput);
    if (mention && mention[0]) {
        lv_textarea_set_text(s_composeInput, mention);
        lv_textarea_set_cursor_pos(s_composeInput, LV_TEXTAREA_CURSOR_LAST);
    }
    lv_obj_add_event_cb(s_composeInput, composeKeyboardCapInsert, LV_EVENT_INSERT, nullptr);
    lv_obj_add_event_cb(s_composeInput, onComposeInputChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    // The send-error line (composeShowSendError) and the byte count share a row.
    lv_obj_t *meta = lv_obj_create(s_composeModal);
    lv_obj_remove_style_all(meta);
    lv_obj_set_width(meta, lv_pct(100));
    lv_obj_set_height(meta, LV_SIZE_CONTENT);
    lv_obj_clear_flag(meta, LV_OBJ_FLAG_SCROLLABLE);
    s_composeHint = lv_label_create(meta);
    lv_obj_set_style_text_font(s_composeHint, &lv_font_montserrat_10, 0);
    composeStyleMeta(s_composeHint);
    lv_label_set_text(s_composeHint, "");
    lv_obj_align(s_composeHint, LV_ALIGN_LEFT_MID, 0, 0);
    s_composeCharCount = lv_label_create(meta);
    lv_obj_set_style_text_font(s_composeCharCount, &lv_font_montserrat_10, 0);
    composeStyleMeta(s_composeCharCount);
    lv_obj_align(s_composeCharCount, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_t *row = lv_obj_create(s_composeModal);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 28);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 4, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    // Emoji tray opener: there is no key to bind it to. A repeater command has
    // no use for emoji.
    if (!composeIsCommand()) {
        s_composeEmojiBtn = lv_btn_create(row);
        lv_obj_set_size(s_composeEmojiBtn, 34, lv_pct(100));
        composeStyleButton(s_composeEmojiBtn, /*primary=*/false);
        lv_obj_add_event_cb(s_composeEmojiBtn, [](lv_event_t *) { openEmojiPicker(false); },
                            LV_EVENT_CLICKED, nullptr);
        lv_obj_t *emojiLbl = lv_label_create(s_composeEmojiBtn);
        lv_obj_set_style_text_font(emojiLbl, emojiFont(&lv_font_montserrat_16), 0);
        setLabelTextEmojiSafe(emojiLbl, "\U0001F600");
        lv_obj_center(emojiLbl);
    }

    lv_obj_t *cancelBtn = lv_btn_create(row);
    lv_obj_set_flex_grow(cancelBtn, 1);
    lv_obj_set_height(cancelBtn, lv_pct(100));
    lv_obj_add_event_cb(cancelBtn, onComposeCancelPressed, LV_EVENT_CLICKED, nullptr);
    composeStyleButton(cancelBtn, /*primary=*/false);
    lv_obj_t *cancelLbl = lv_label_create(cancelBtn);
    lv_obj_set_style_text_font(cancelLbl, &lv_font_montserrat_10, 0);
    lv_label_set_text_fmt(cancelLbl, "%s  %s", LV_SYMBOL_CLOSE, TR("Cancel"));
    lv_obj_center(cancelLbl);

    lv_obj_t *sendBtn = lv_btn_create(row);
    lv_obj_set_flex_grow(sendBtn, 1);
    lv_obj_set_height(sendBtn, lv_pct(100));
    lv_obj_add_event_cb(sendBtn, onComposeSendPressed, LV_EVENT_CLICKED, nullptr);
    composeStyleButton(sendBtn, /*primary=*/true);
    lv_obj_t *sendLbl = lv_label_create(sendBtn);
    lv_obj_set_style_text_font(sendLbl, &lv_font_montserrat_10, 0);
    lv_label_set_text_fmt(sendLbl, "%s  %s", TR("Send"), LV_SYMBOL_RIGHT);
    lv_obj_center(sendLbl);

    if (!physicalKeys) {
        s_composeKeyboard = lv_keyboard_create(s_composeModal);
        configureOnScreenKeyboard(s_composeKeyboard);
        lv_keyboard_set_textarea(s_composeKeyboard, s_composeInput);
        lv_obj_add_event_cb(s_composeKeyboard, onComposeKeyboardEvent, LV_EVENT_READY, nullptr);
        lv_obj_add_event_cb(s_composeKeyboard, onComposeKeyboardEvent, LV_EVENT_CANCEL, nullptr);
    }

    updateComposeCharCount();
}
#endif  // UI_TOUCH_ONLY_PROFILE

// The composer box itself, for whichever target the caller set up.
static void composeBuildModal(bool isReply, const char *mention) {
#if UI_TOUCH_ONLY_PROFILE
    composeBuildTouchModal(isReply, mention);
#else
    const lv_font_t *composeBodyFont = emojiFont(&lv_font_montserrat_12);
#if defined(DEVICE_TDECK_PRO)
    const int composeLines = 8;   // the longest message, in this narrow a box
#else
    const int composeLines = 3;
#endif
    const lv_coord_t composeInputH =
        (lv_coord_t)((lv_font_get_line_height(composeBodyFont) * composeLines) + 6);
    const lv_coord_t composeModalBottomPad = 2;

    int modalW = lv_disp_get_hor_res(NULL) - 24;
    if (modalW < 140) modalW = lv_disp_get_hor_res(NULL) - 8;
#if defined(DEVICE_TDECK_PRO)
    // Title, box, and a row each for the count and the key hint.
    const int modalH = composeInputH + 16 + 2 * lv_font_get_line_height(composeBodyFont) + 14;
#else
    const int modalH = 104;
#endif

    s_composeModal = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_composeModal, modalW, modalH);
    lv_obj_align(s_composeModal, LV_ALIGN_CENTER, 0, 10);
    lv_obj_clear_flag(s_composeModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_composeModal, LV_OBJ_FLAG_CLICKABLE);
    composeStyleModal(s_composeModal, modalW, modalH);
    lv_obj_set_style_pad_all(s_composeModal, 4, 0);
    lv_obj_set_style_pad_bottom(s_composeModal, composeModalBottomPad, 0);
    lv_obj_set_style_pad_row(s_composeModal, 1, 0);
    lv_obj_set_flex_flow(s_composeModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_composeModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *title = lv_label_create(s_composeModal);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_10, 0);
    composeStyleTitle(title);
    // Ellipsised, not wrapped: a second line would come out of the input box.
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    s_composeTitle = title;
    composeSetTitle(isReply);

    lv_obj_t *composeCenterBand = lv_obj_create(s_composeModal);
    lv_obj_set_width(composeCenterBand, lv_pct(100));
    lv_obj_set_flex_grow(composeCenterBand, 1);
    lv_obj_clear_flag(composeCenterBand, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(composeCenterBand, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(composeCenterBand, 0, 0);
    lv_obj_set_style_pad_all(composeCenterBand, 0, 0);
    lv_obj_set_flex_flow(composeCenterBand, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(composeCenterBand, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    // The box and the emoji button share a row.
    lv_obj_t *composeInputRow = lv_obj_create(composeCenterBand);
    lv_obj_set_width(composeInputRow, lv_pct(100));
    lv_obj_set_flex_grow(composeInputRow, 1);
    lv_obj_set_style_min_height(composeInputRow, composeInputH, 0);
    lv_obj_clear_flag(composeInputRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(composeInputRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(composeInputRow, 0, 0);
    lv_obj_set_style_pad_all(composeInputRow, 0, 0);
    lv_obj_set_style_pad_column(composeInputRow, 4, 0);
    lv_obj_set_flex_flow(composeInputRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(composeInputRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    s_composeInput = lv_textarea_create(composeInputRow);
    if (!s_composeInput) {
        closeComposePrompt();
        return;
    }
    lv_obj_set_flex_grow(s_composeInput, 1);
    lv_obj_set_height(s_composeInput, composeInputH);
    lv_obj_set_style_text_font(s_composeInput, composeBodyFont, 0);
    lv_obj_set_style_pad_top(s_composeInput, 1, 0);
    lv_obj_set_style_pad_bottom(s_composeInput, 1, 0);
    lv_obj_set_style_pad_left(s_composeInput, 3, 0);
    lv_obj_set_style_pad_right(s_composeInput, 3, 0);
    lv_textarea_set_one_line(s_composeInput, false);
    // Characters never outnumber bytes, so this is only a backstop; the byte
    // cap is enforced in onComposeInputChanged().
    lv_textarea_set_max_length(s_composeInput, (uint32_t)composeTextCap());
    lv_textarea_set_placeholder_text(s_composeInput, TR("Type message..."));
    showTextareaCursor(s_composeInput);
    composeStyleInput(s_composeInput);
    if (mention && mention[0]) {
        lv_textarea_set_text(s_composeInput, mention);
        lv_textarea_set_cursor_pos(s_composeInput, LV_TEXTAREA_CURSOR_LAST);
    }
    lv_obj_add_event_cb(s_composeInput, onComposeInputChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    // Sized to the emoji, its bottom level with the box's (the wrapper is as
    // tall as the box). A repeater command has no use for emoji.
    if (!composeIsCommand()) {
        lv_obj_t *emojiCol = lv_obj_create(composeInputRow);
        lv_obj_remove_style_all(emojiCol);
        lv_obj_clear_flag(emojiCol, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(emojiCol, 30, composeInputH);
        lv_obj_set_flex_flow(emojiCol, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(emojiCol, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        s_composeEmojiBtn = lv_btn_create(emojiCol);
    }
    if (s_composeEmojiBtn) {
        lv_obj_set_width(s_composeEmojiBtn, 30);
        lv_obj_set_height(s_composeEmojiBtn, LV_SIZE_CONTENT);
        lv_obj_set_style_radius(s_composeEmojiBtn, 5, 0);
        lv_obj_set_style_pad_all(s_composeEmojiBtn, 0, 0);
        lv_obj_set_style_pad_ver(s_composeEmojiBtn, 1, 0);
        lv_obj_set_style_shadow_width(s_composeEmojiBtn, 0, 0);
        lv_obj_add_event_cb(s_composeEmojiBtn,
                            [](lv_event_t *) { openEmojiPicker(/*sendMode=*/false); },
                            LV_EVENT_CLICKED, nullptr);
        lv_obj_t *emojiLbl = lv_label_create(s_composeEmojiBtn);
        lv_obj_set_style_text_font(emojiLbl, emojiFont(&lv_font_montserrat_16), 0);
        setLabelTextEmojiSafe(emojiLbl, "\U0001F600");
        lv_obj_center(emojiLbl);
        lv_obj_set_style_bg_color(s_composeEmojiBtn, lvColorFrom565(s_ui.panelStrong), 0);
        lv_obj_set_style_bg_opa(s_composeEmojiBtn, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(s_composeEmojiBtn, 1, 0);
        lv_obj_set_style_border_color(s_composeEmojiBtn, lvColorFrom565(s_ui.dividerHi), 0);
    }

    lv_obj_t *hint = lv_label_create(s_composeModal);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, composeBodyFont, 0);
    composeStyleMeta(hint);
    lv_obj_set_style_pad_top(hint, 0, 0);
    lv_obj_set_style_pad_bottom(hint, 0, 0);
    lv_label_set_text(hint, TR("Enter=Send  Bksp(empty)=Cancel"));
    s_composeHint = hint;

    s_composeCharCount = lv_label_create(s_composeModal);
    lv_obj_add_flag(s_composeCharCount, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_style_text_font(s_composeCharCount, composeBodyFont, 0);
    composeStyleMeta(s_composeCharCount);
#if defined(DEVICE_TDECK_PRO)
    // Its own row: too narrow a screen to share the hint's.
    lv_obj_clear_flag(s_composeCharCount, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_width(s_composeCharCount, lv_pct(100));
    lv_obj_set_style_text_align(s_composeCharCount, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_move_to_index(hint, (int32_t)lv_obj_get_child_count(s_composeModal) - 1);
#else
    lv_obj_align(s_composeCharCount, LV_ALIGN_BOTTOM_RIGHT, -4, -composeModalBottomPad);
#endif

    updateComposeCharCount();
#endif  // UI_TOUCH_ONLY_PROFILE
}

static void onComposeKeyboardEvent(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        sendComposeMessage();
    } else if (code == LV_EVENT_CANCEL) {
        closeComposePrompt();
    }
}

static void onComposeSendPressed(lv_event_t *e) {
    LV_UNUSED(e);
    sendComposeMessage();
}

static void onComposeCancelPressed(lv_event_t *e) {
    LV_UNUSED(e);
    closeComposePrompt();
}

// Bytes left of what one message carries. A channel post goes as
// "<name>: <text>" in a fixed frame, so the room is in bytes, not characters:
// an emoji is four.
static void updateComposeCharCount() {
    if (!s_composeCharCount || !s_composeInput) return;
    const char *txt = lv_textarea_get_text(s_composeInput);
    const size_t cap = composeTextCap();
    const size_t used = txt ? strlen(txt) : 0;
    const size_t left = used >= cap ? 0 : cap - used;
    uint16_t countColor = s_ui.textDim;
    if (left == 0) {
        countColor = s_ui.battBad;
    } else if (left * 10 <= cap) {
        countColor = s_ui.battWarn;
    }
    lv_obj_set_style_text_color(s_composeCharCount, lvColorFrom565(countColor), 0);
    lv_label_set_text_fmt(s_composeCharCount, TR("%u left"), (unsigned)left);
}

// Anything past the byte cap is cut at a whole code point, so a long paste
// keeps what fits rather than going out truncated mid-character.
static void onComposeInputChanged(lv_event_t *e) {
    LV_UNUSED(e);
    if (!s_composeInput) return;
    const char *txt = lv_textarea_get_text(s_composeInput);
    if (txt) {
        const size_t len = strlen(txt);
        const size_t keep = mcUtf8Cap(txt, composeTextCap());
        if (keep < len) {
            char buf[sizeof(ChatMsg::long_text)];
            const size_t n = keep < sizeof(buf) - 1 ? keep : sizeof(buf) - 1;
            memcpy(buf, txt, n);
            buf[n] = '\0';
            lv_textarea_set_text(s_composeInput, buf);
            lv_textarea_set_cursor_pos(s_composeInput, LV_TEXTAREA_CURSOR_LAST);
        }
    }
    updateComposeCharCount();
}

static void sendComposeMessage() {
    if (!s_composeInput) return;
    const char *msg = lv_textarea_get_text(s_composeInput);
    if (!msg || !msg[0]) return;

    if (s_composeTarget == COMPOSE_TARGET_DM) {
        if (!dmSend(s_composeDmPrefix, s_composeDmType, msg)) {
            composeShowSendError();
            return;
        }
        closeComposePrompt();
        if (isDmTab(s_activeChannel)) {
            if (s_pagerChatCursorMode) pagerExitChatCursorMode(true);
            refreshChatView(true);
        }
        refreshServerScreens();
        return;
    }

    int txChan = isChatTab(s_composeChannelIdx) ? s_composeChannelIdx : s_activeChannel;
    if (!isChatTab(txChan) || !chatSend(chatTabKey(txChan), msg)) {
        composeShowSendError();
        return;
    }
    closeComposePrompt();
    if (s_pagerChatCursorMode) pagerExitChatCursorMode(true);
    refreshChatView(true);
}
