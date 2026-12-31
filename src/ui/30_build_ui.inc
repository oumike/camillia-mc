// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: chat button row, main UI construction, UI rebuild and
// the serial console.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// On-screen Buttons (Display setting, cfgKeyboardOnlyButtons()): Keyboard only
// hides the touch layout's action-button rows while a keyboard is present --
// built in, a plugged module, or a connected Bluetooth one. With no keyboard
// they always show, so a touch board is never left without its controls.
static bool onScreenButtonsHidden() {
    return false;
}

// owner: the screen the row was built on. The row only counts while that
// screen is open and still holds it -- a closed screen's row pointer may be
// freed memory that a later object has reused.
static void setRowHidden(lv_obj_t *row, lv_obj_t *owner, bool hidden) {
    if (!lvObjValid(row) || !lvObjValid(owner)) return;
    lv_obj_t *p = lv_obj_get_parent(row);
    while (p && p != owner) p = lv_obj_get_parent(p);
    if (!p) return;
    if (hidden) lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    else        lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN);
}

// Hides or shows every registered row. Built either way and only hidden, so
// the keyboard coming and going needs no rebuild; each row's list is the
// flex_grow child of its screen and takes the height a hidden row gives up.
static void applyOnScreenButtons() {
    const bool hide = onScreenButtonsHidden();
    bool chatHide = hide;
    setRowHidden(s_chatBtnRow, s_chatPanel, chatHide);
}


// One string's width in the chat bar's face, on one line.
static lv_coord_t chatBarTextW(const char *text) {
    lv_point_t sz;
    lv_text_get_size(&sz, text, &lv_font_montserrat_10, 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
    return (lv_coord_t)sz.x;
}

// How much of the chat shortcut bar's right end belongs to the status cluster
// (GPS, Wi-Fi and the unread bell) and must be kept out of
// the key-hint label's width. Measured from the glyphs so a new icon cannot
// collide with the label.
static lv_coord_t bottomStatusReserveW() {
    const lv_coord_t cluster = chatBarTextW(LV_SYMBOL_GPS " 99")
                             + 7 + chatBarTextW(LV_SYMBOL_WIFI)
                             + 5 + chatBarTextW(LV_SYMBOL_BELL);
    return (lv_coord_t)(6 + 8 + cluster + 4);
}

// The footer's key-hint line, shown when the nav bar is switched off.
static const char *chatShortcutHintText() {
    return TR("(H)ome (C)hat C(f)g (N)odes Too(l)s");
}

static void buildUi() {
#if defined(DEVICE_TDISPLAY_P4)
    // Before anything is laid out: the keyboard may have come or gone since.
    kBottomNavHeight = p4NavBarHeight();
    s_navBuiltWithKeyboard = keyboardAttached();
#endif
    s_appliedNavBar = bottomNavEnabled();
    s_appliedNavAlign = cfgNavAlign(s_cfg);
    lv_obj_t *screen = lv_obj_create(NULL);
    s_rootScreen = screen;
    s_channelSelectorFixedBtnW = 0;
    lv_obj_remove_style_all(screen);
    lv_obj_set_size(screen, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0B1E44), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    // Room the nav column takes off either side of the chat when the bar is one
    // (Nav Alignment Left/Right; navIsSideColumn()), a couple of pixels clear
    // of it. Both 0 with the bar along the bottom, or off.
    const int navGap = navIsSideColumn() ? 2 : 0;
    const int navPadL = navSideInsetLeft()  ? navSideInsetLeft()  + navGap : 0;
    const int navPadR = navSideInsetRight() ? navSideInsetRight() + navGap : 0;
    // How much height the bar takes off the bottom: none as a column.
    const int navBottomH = navIsSideColumn() ? 0 : kBottomNavHeight;
    LV_UNUSED(navPadL);
    LV_UNUSED(navPadR);
    LV_UNUSED(navBottomH);

    lv_obj_t *panel = nullptr;
    const int panelMargin = 6;
#if defined(DEVICE_TLORA_PAGER_TFT)
    // 222 px tall: the header starts near the top edge and the chat closes up
    // under it, keeping the side margins (camillia-mt 30_build_ui.inc).
    const int headerTop = 2;
    const int chatGap = 3;
#else
    const int headerTop = panelMargin;
    const int chatGap = 6;
#endif
    // Taller than the 14 px key-hint strip when the bar is on, because it
    // carries tappable icon buttons rather than a line of text; the extra
    // pixels come out of the message list, which is what chatH measures. With
    // the bar off it is the old 14 again, so the screen is the one that shipped
    // before the bar down to the pixel.
#if defined(DEVICE_TDECK_PRO)
    const int chatLegendH = bottomNavEnabled() ? kBottomNavHeight : 30;   // two lines of keys
#else
    const int chatLegendH = bottomNavEnabled() ? kBottomNavHeight : 14;
#endif
#if defined(DEVICE_TDISPLAY_P4)
    const int chatHeaderH = uiPortrait() ? 35 : 25;   // upright has height to spare
#else
    const int chatHeaderH = 25;
#endif
    const int screenW = lv_disp_get_hor_res(NULL);
    const int screenH = lv_disp_get_ver_res(NULL);
    // A column for the channel list beside the chat: on the Pager, and with the
    // channel panel locked. Where the list is the drawer this is 0.
    const int channelColW = channelListIsDropdown() ? 0 : 96;
    const int chatX = panelMargin + navPadL + (channelColW > 0 ? channelColW + 4 : 0);
    const int chatW = screenW - chatX - panelMargin - navPadR;
    const int chatY = headerTop + chatHeaderH + chatGap;
    // The bar runs the full width of the display and sits flush with the bottom
    // edge — the same place and size the copy inside every modal takes, so the
    // buttons stay put as you navigate instead of shifting by the panel margin
    // on the way in and back out. The margin is therefore not subtracted here:
    // there is nothing below the bar to leave room for.
    //
    // On a touch-only board this is what the arithmetic already worked out to
    // (panelMargin 0, chatLegendH 28 == kBottomNavHeight); spelling it out is
    // what makes it true on the boards where the margin is 6.
    // A side column takes no height: the chat runs to the bottom.
    const int chatH = bottomNavEnabled()
                      ? (screenH - chatY - navBottomH - 3)
                      : (screenH - panelMargin - chatY - chatLegendH - 3);

    // Children align to the header's content area, so anything that has to line
    // up with a header child from outside the bar owes it these pixels.
    const int kChatHeaderBorderW = 1;
    const int kChatHeaderPad = 2;

    s_chatHeaderBar = lv_obj_create(screen);
    lv_obj_set_size(s_chatHeaderBar, chatW, chatHeaderH);
    lv_obj_align(s_chatHeaderBar, LV_ALIGN_TOP_LEFT, chatX, headerTop);
    lv_obj_clear_flag(s_chatHeaderBar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(
        s_chatHeaderBar,
        (s_cfg.uiMode == UI_MODE_LIGHT) ? chatPanelBackgroundColor() : lv_color_hex(0x0E285B),
        0);
    lv_obj_set_style_bg_opa(s_chatHeaderBar, (s_cfg.uiMode == UI_MODE_LIGHT) ? LV_OPA_60 : LV_OPA_70, 0);
    lv_obj_set_style_border_width(s_chatHeaderBar, kChatHeaderBorderW, 0);
    lv_obj_set_style_border_color(s_chatHeaderBar, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_pad_all(s_chatHeaderBar, kChatHeaderPad, 0);
    cornerSafeHeader(s_chatHeaderBar);

    const lv_font_t *headerTextFont = (chatHeaderH >= 25) ? &lv_font_montserrat_12 : &lv_font_montserrat_10;
    // Clock gets a larger font than the other header items so the time reads at a glance.
    // Cardputer keeps the original clock size to fit its narrow header.
#if defined(DEVICE_TDECK_PRO)
    const lv_font_t *clockTextFont = &lv_font_montserrat_12;   // a narrow header
#else
    const lv_font_t *clockTextFont = (chatHeaderH >= 25) ? &lv_font_montserrat_16 : &lv_font_montserrat_14;
#endif
#if defined(DEVICE_TDISPLAY_P4)
    if (uiPortrait()) clockTextFont = &lv_font_montserrat_24;   // the taller header
#endif
    const int headerPadX = (chatHeaderH >= 25) ? 6 : 4;
    s_channelStrip = nullptr;
    s_channelList = nullptr;
    s_channelDrawerOpen = false;
    s_channelDrawerScrim = nullptr;

    const int selectorBtnH = chatHeaderH - 6;
    const int selectorBtnW = min(max(chatW / 3, 96), 220);
    const int selectorBtnOffsetX = headerPadX;

// No caret on these: the selector reads as a plain channel name, which is the
// T-Deck presentation. It also buys the label the 14 px the caret reserved,
// which matters more here than on the T-Deck — same 320x240 pixels, smaller
// glass, so channel names have less room to be legible in.
    const bool showSelectorCaret = false;

    const lv_coord_t selectorTextYOffset = 1;

    // The clock's face: the name is header text now, not a button's label, so
    // it takes the one text style the header already has -- which also carries
    // the per-board sizes (the P4 portrait header's larger face, the Pro's and
    // Cardputer's smaller ones) without a second table of them. The selector's
    // width is still measured from the widest name in it
    // (refreshChannelSelectorLabel()).
    const lv_font_t *selectorTextFont = clockTextFont;

    s_channelSelectorBtn = lv_btn_create(s_chatHeaderBar);
    // Every board, not just the Pro now: the theme's button styles are what
    // give it a fill, and a pressed state that darkens it -- neither of which
    // header text should have. It stays clickable; see below.
    lv_obj_remove_style_all(s_channelSelectorBtn);
    lv_obj_add_flag(s_channelSelectorBtn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s_channelSelectorBtn, selectorBtnW, selectorBtnH);
    lv_obj_align(s_channelSelectorBtn, LV_ALIGN_LEFT_MID, selectorBtnOffsetX, 0);
    lv_obj_set_style_radius(s_channelSelectorBtn, 6, 0);
    lv_obj_set_style_pad_left(s_channelSelectorBtn, 6, 0);
    lv_obj_set_style_pad_right(s_channelSelectorBtn, 6, 0);
    lv_obj_set_style_pad_top(s_channelSelectorBtn, 2, 0);
    lv_obj_set_style_pad_bottom(s_channelSelectorBtn, 2, 0);
    lv_obj_set_style_shadow_width(s_channelSelectorBtn, 0, 0);
    // Looks like header text, the name of the chat being read, but a tap on it
    // still opens the channel drawer -- as does a swipe in from the left edge,
    // or the keys that always opened it. Kept as the same object (the header
    // lays itself out around it) with the button look taken off.
    // refreshChannelGlow() and applyChannelButtonTheme() keep it bare.
    lv_obj_add_event_cb(s_channelSelectorBtn, onChannelSelectorPressed,
                        LV_EVENT_CLICKED, nullptr);
    lv_obj_set_style_bg_opa(s_channelSelectorBtn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_channelSelectorBtn, 0, 0);
    lv_obj_set_style_outline_width(s_channelSelectorBtn, 0, 0);
    // The name starts at the header's own inset, the same distance in from
    // the left that the battery sits from the right -- not a further 6 px
    // in, which was the button's padding around its label.
    lv_obj_set_style_pad_left(s_channelSelectorBtn, 0, 0);

    s_channelSelectorLabel = lv_label_create(s_channelSelectorBtn);
    lv_obj_set_style_text_font(s_channelSelectorLabel, emojiFont(selectorTextFont), 0);
    lv_obj_set_style_text_align(s_channelSelectorLabel, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(s_channelSelectorLabel, LV_LABEL_LONG_DOT);
    labelSingleLine(s_channelSelectorLabel);
    lv_obj_set_width(s_channelSelectorLabel, showSelectorCaret ? (selectorBtnW - 22) : (selectorBtnW - 8));
    lv_obj_align(s_channelSelectorLabel, LV_ALIGN_LEFT_MID, 4, selectorTextYOffset);

    s_channelSelectorCaretLabel = lv_label_create(s_channelSelectorBtn);
    lv_obj_set_style_text_font(s_channelSelectorCaretLabel, selectorTextFont, 0);
    lv_obj_set_style_text_color(s_channelSelectorCaretLabel, lv_color_hex(0xD9E8FF), 0);
    lv_obj_align(s_channelSelectorCaretLabel, LV_ALIGN_RIGHT_MID, -5, selectorTextYOffset);
    if (!showSelectorCaret) {
        lv_obj_add_flag(s_channelSelectorCaretLabel, LV_OBJ_FLAG_HIDDEN);
    }

    s_chatHeaderTime = lv_label_create(s_chatHeaderBar);
    lv_obj_align(s_chatHeaderTime, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_font(s_chatHeaderTime, clockTextFont, 0);
    lv_obj_set_style_text_color(s_chatHeaderTime, lv_color_hex(0xD9E8FF), 0);

    s_chatHeaderGps = nullptr;

    s_chatHeaderBattBar = lv_obj_create(s_chatHeaderBar);
    lv_obj_remove_style_all(s_chatHeaderBattBar);
    {
        const int battW = (chatHeaderH >= 25) ? 8 : 7;
        const int battH = (chatHeaderH >= 25) ? 8 : 7;
        lv_obj_set_size(s_chatHeaderBattBar, battW, battH);
    }
    lv_obj_align(s_chatHeaderBattBar, LV_ALIGN_RIGHT_MID, -headerPadX, 0);
    lv_obj_set_style_radius(s_chatHeaderBattBar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_chatHeaderBattBar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_chatHeaderBattBar, headerGoodGreenColor(), 0);
    uiInkFill(s_chatHeaderBattBar);
    lv_obj_set_style_border_width(s_chatHeaderBattBar, 1, 0);
    lv_obj_set_style_border_color(s_chatHeaderBattBar, lv_color_hex(0x274A84), 0);
    lv_obj_set_style_pad_all(s_chatHeaderBattBar, 0, 0);

    s_chatHeaderBattText = lv_label_create(s_chatHeaderBar);
    lv_obj_align_to(s_chatHeaderBattText, s_chatHeaderBattBar, LV_ALIGN_OUT_LEFT_MID, -3, 0);
    lv_obj_set_style_text_font(s_chatHeaderBattText, headerTextFont, 0);
    lv_obj_set_style_text_color(s_chatHeaderBattText, lv_color_hex(0xBFD6FF), 0);

    s_chatHeaderWifi = nullptr;
    s_chatChanAlert = nullptr;

    s_chatHdrGeom.margin = panelMargin;
    s_chatHdrGeom.top = headerTop;
    s_chatHdrGeom.h = chatHeaderH;
    // Where refreshChannelSelectorLabel() leaves the name: flush with the
    // selector's left edge, or 4 px in where a caret shares the button.
    s_chatHdrGeom.titleX = selectorBtnOffsetX + (showSelectorCaret ? 4 : 0);
    s_chatHdrGeom.textYOffset = selectorTextYOffset;
    s_chatHdrGeom.padX = headerPadX;
    s_chatHdrGeom.battDotW = lv_obj_get_style_width(s_chatHeaderBattBar, LV_PART_MAIN);
    s_chatHdrGeom.battDotH = lv_obj_get_style_height(s_chatHeaderBattBar, LV_PART_MAIN);
    s_chatHdrGeom.clockFont = clockTextFont;
    s_chatHdrGeom.textFont = headerTextFont;
    s_chatHdrGeom.iconFont = headerTextFont;

    layoutHeaderInlineItems();

    s_chatPanel = lv_obj_create(screen);
    lv_obj_set_size(s_chatPanel, chatW, chatH);
    lv_obj_align(s_chatPanel, LV_ALIGN_TOP_LEFT, chatX, chatY);
    lv_obj_clear_flag(s_chatPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(
        s_chatPanel,
        chatPanelBackgroundColor(),
        0);
    lv_obj_set_style_bg_opa(s_chatPanel, chatPanelBackgroundOpa(), 0);
    lv_obj_set_style_border_width(s_chatPanel, 1, 0);
    lv_obj_set_style_border_color(s_chatPanel, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_pad_all(s_chatPanel, 4, 0);

    s_chatList = lv_obj_create(s_chatPanel);
#if UI_TOUCH_ONLY_PROFILE
    // A column: the list takes whatever the New Message row under it leaves,
    // and gets that height back when On-screen Buttons hides the row.
    lv_obj_set_flex_flow(s_chatPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_chatPanel, 3, 0);
    lv_obj_set_width(s_chatList, lv_pct(100));
    lv_obj_set_flex_grow(s_chatList, 1);
#else
    lv_obj_set_size(s_chatList, lv_pct(100), lv_pct(100));
    lv_obj_align(s_chatList, LV_ALIGN_TOP_LEFT, 0, 0);
#endif
    lv_obj_add_flag(s_chatList, LV_OBJ_FLAG_SCROLLABLE);
    setupVScroll(s_chatList);
    lv_obj_set_scrollbar_mode(s_chatList, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_opa(s_chatList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_chatList, 0, 0);
    lv_obj_set_style_pad_all(s_chatList, 0, 0);
#if defined(DEVICE_TDECK_PRO)
    lv_obj_set_style_pad_right(s_chatList, kListPadRight, 0);   // bubbles are sized to this
#else
    lv_obj_set_style_pad_right(s_chatList, 0, 0);
#endif
    lv_obj_set_style_pad_row(s_chatList, 1, 0);
    lv_obj_set_style_width(s_chatList, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_chatList, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_chatList, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(s_chatList, 2, LV_PART_SCROLLBAR);
    lv_obj_set_flex_flow(s_chatList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_chatList, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_add_event_cb(s_chatList, onChatListScroll, LV_EVENT_SCROLL, nullptr);

    const lv_font_t *channelNavFont = kMainScreenFont;
    channelNavFont = &lv_font_montserrat_14; // nearest built-in to requested size 13
    int channelNavBtnH = kMainScreenChannelBtnHeight;
    if (channelColW > 0) {   // docked: a list to read down, so smaller
        channelNavFont = &lv_font_montserrat_10;
        channelNavBtnH = 20;
    }

    {
        const int dropdownW = min(max(chatW / 2, 120), 260);

        // Behind the drawer and over everything else: a tap anywhere outside
        // the list closes it. Built first so the list, raised after it on every
        // open, sits on top. No dim on the Pro, where a partial opacity dithers.
        s_channelDrawerScrim = lv_obj_create(screen);
        lv_obj_remove_style_all(s_channelDrawerScrim);
        lv_obj_set_size(s_channelDrawerScrim, lv_disp_get_hor_res(NULL),
                        lv_disp_get_ver_res(NULL));
        lv_obj_set_pos(s_channelDrawerScrim, 0, 0);
        lv_obj_set_style_bg_color(s_channelDrawerScrim, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s_channelDrawerScrim, LV_OPA_40, 0);
        lv_obj_add_flag(s_channelDrawerScrim,
                        (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN));
        lv_obj_clear_flag(s_channelDrawerScrim, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(s_channelDrawerScrim, onChannelDrawerScrimPressed,
                            LV_EVENT_CLICKED, nullptr);

        // The drawer: the display's full height, top edge to bottom edge, over
        // the header and any nav bar, flush with the left edge of the display
        // (or beside a nav column on the left; see channelDrawerSlide()). A
        // sheet the chat's height only read as the chat box getting narrower.
        // Its x is the slide's; it starts hidden, and is placed off screen
        // each time it opens.
        s_channelList = lv_obj_create(screen);
        lv_obj_set_size(s_channelList, dropdownW, lv_disp_get_ver_res(NULL));
        lv_obj_set_pos(s_channelList, navSideInsetLeft(), 0);
        // v9 made lv_obj_flag_t a real enum, so an OR of two flags is an int in
        // C++ and needs the cast back.
        lv_obj_add_flag(s_channelList,
                        (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_HIDDEN));
        setupVScroll(s_channelList);
        lv_obj_set_scrollbar_mode(s_channelList, LV_SCROLLBAR_MODE_AUTO);
        lv_obj_set_style_bg_color(s_channelList, lv_color_hex(0x0F2A5C), 0);
        lv_obj_set_style_bg_opa(s_channelList, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(s_channelList, HAS_UI_THEMES ? 1 : 2, 0);
        lv_obj_set_style_border_color(s_channelList, lv_color_hex(0x335D9D), 0);
        // A drawer, not a popup: square, and edged only on the side that
        // faces the chat -- the others are the display's own edges.
        lv_obj_set_style_border_side(s_channelList, LV_BORDER_SIDE_RIGHT, 0);
        lv_obj_set_style_radius(s_channelList, 0, 0);
        lv_obj_set_style_pad_all(s_channelList, 4, 0);
        lv_obj_set_style_pad_row(s_channelList, 4, 0);
        lv_obj_set_style_width(s_channelList, 2, LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_color(s_channelList, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_opa(s_channelList, LV_OPA_70, LV_PART_SCROLLBAR);
        lv_obj_set_style_radius(s_channelList, 2, LV_PART_SCROLLBAR);
        lv_obj_set_flex_flow(s_channelList, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(s_channelList, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_move_foreground(s_channelList);
    }

#if UI_TOUCH_ONLY_PROFILE
    // New Message under the chat, after camillia-mt's touch-only chat row: on
    // a board with no keyboard there is otherwise no on-screen way to start a
    // channel message. With a message highlighted it reads Reply; a long
    // press still writes a new message.
#if defined(DEVICE_CROWPANEL_50)
    const int chatBtnRowH = 44;
    const lv_font_t *chatActionFont = &lv_font_montserrat_18;
#else
    const int chatBtnRowH = 24;
    const lv_font_t *chatActionFont = &lv_font_montserrat_10;
#endif
    s_chatActBtn = nullptr;
    s_chatBtnRow = lv_obj_create(s_chatPanel);
    lv_obj_set_width(s_chatBtnRow, lv_pct(100));
    lv_obj_set_height(s_chatBtnRow, chatBtnRowH);
    lv_obj_clear_flag(s_chatBtnRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(s_chatBtnRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_chatBtnRow, 0, 0);
    lv_obj_set_style_pad_all(s_chatBtnRow, 0, 0);

    s_chatNewMsgBtn = lv_btn_create(s_chatBtnRow);
    lv_obj_set_size(s_chatNewMsgBtn, lv_pct(100), lv_pct(100));
    lv_obj_set_style_radius(s_chatNewMsgBtn, 5, 0);
    lv_obj_set_style_pad_all(s_chatNewMsgBtn, 2, 0);
    lv_obj_set_style_shadow_width(s_chatNewMsgBtn, 0, 0);
    lv_obj_set_style_bg_color(s_chatNewMsgBtn, lv_color_hex(0x16386F), 0);
    lv_obj_set_style_bg_opa(s_chatNewMsgBtn, LV_OPA_70, 0);
    lv_obj_set_style_border_width(s_chatNewMsgBtn, 1, 0);
    lv_obj_set_style_border_color(s_chatNewMsgBtn, lv_color_hex(0x335D9D), 0);
    lv_obj_add_event_cb(s_chatNewMsgBtn, onChatNewMessagePressed, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(s_chatNewMsgBtn, onChatNewMessageLongPressed, LV_EVENT_LONG_PRESSED,
                        nullptr);

    s_chatNewMsgLabel = lv_label_create(s_chatNewMsgBtn);
    lv_obj_set_style_text_font(s_chatNewMsgLabel, chatActionFont, 0);
    lv_label_set_long_mode(s_chatNewMsgLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_max_width(s_chatNewMsgLabel, lv_pct(100), 0);
    lv_obj_set_style_text_color(s_chatNewMsgLabel, lv_color_hex(0xE8F1FF), 0);
    lv_obj_center(s_chatNewMsgLabel);
    refreshChatComposeButtonState();
    applyOnScreenButtons();
#else
    s_chatNewMsgBtn = nullptr;
    s_chatNewMsgLabel = nullptr;
    s_chatActBtn = nullptr;
    s_chatBtnRow = nullptr;
#endif

    s_chatShortcutBar = lv_obj_create(screen);
    // The width the bar is actually given, for the key-hint label's budget
    // further down. Recorded here rather than read back with lv_obj_get_width():
    // a size just set is not resolved until LVGL lays the screen out, so the
    // query would have returned 0 and left the hint label zero pixels wide.
    int legendBarW = chatW;
    LV_UNUSED(legendBarW);   // no hint label on the touch-only builds
    if (bottomNavEnabled()) {
        // Edge to edge along the bottom, matching appendHeltecBottomNav()'s
        // copy exactly. Anything else and the same six buttons are a different
        // width here than they are one screen in, which reads as the bar
        // jumping every time you navigate.
        if (navIsSideColumn()) {
            // Nav Alignment Left/Right: down one edge, the full height, where
            // every screen's copy of it sits (appendHeltecBottomNav()).
            legendBarW = kSideNavW;
            lv_obj_set_size(s_chatShortcutBar, kSideNavW,
                            lv_disp_get_ver_res(NULL) - kSideNavTopY);
            lv_obj_align(s_chatShortcutBar,
                         navSideLeft() ? LV_ALIGN_TOP_LEFT : LV_ALIGN_TOP_RIGHT,
                         0, kSideNavTopY);
        } else {
            legendBarW = lv_disp_get_hor_res(NULL);
            lv_obj_set_size(s_chatShortcutBar, legendBarW, kBottomNavHeight);
            lv_obj_align(s_chatShortcutBar, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        }
    } else {
        if (channelColW > 0) {
            // Under the docked column as well as the chat, or the key hints
            // run out of room.
            legendBarW = lv_disp_get_hor_res(NULL) - 2 * panelMargin;
            lv_obj_set_size(s_chatShortcutBar, legendBarW, chatLegendH);
            lv_obj_align(s_chatShortcutBar, LV_ALIGN_TOP_LEFT, panelMargin, chatY + chatH + 3);
        } else {
        lv_obj_set_size(s_chatShortcutBar, chatW, chatLegendH);
        lv_obj_align(s_chatShortcutBar, LV_ALIGN_TOP_LEFT, chatX, chatY + chatH + 3);
        }
    }
    lv_obj_clear_flag(s_chatShortcutBar, LV_OBJ_FLAG_SCROLLABLE);
    // panelBg/divider, the same tokens every other panel on this screen takes,
    // so the bar belongs to the theme rather than staying navy under it.
    lv_obj_set_style_bg_color(s_chatShortcutBar, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_chatShortcutBar, LV_OPA_60, 0);
    lv_obj_set_style_border_width(s_chatShortcutBar, 1, 0);
    lv_obj_set_style_border_color(s_chatShortcutBar, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_pad_left(s_chatShortcutBar, 4, 0);
    lv_obj_set_style_pad_right(s_chatShortcutBar, 4, 0);
    lv_obj_set_style_pad_top(s_chatShortcutBar, 0, 0);
    lv_obj_set_style_pad_bottom(s_chatShortcutBar, 0, 0);

    if (bottomNavEnabled()) {
    // Touch nav on a board that also has a keyboard: the same icon row the
    // touch-only builds use, sharing this bar with the GPS/WiFi icons that
    // already lived on it. The key-hint text that used to fill the left is what
    // pays for the room — the buttons plus the status icons is the whole line.
    // The keys themselves still work, and each button that has one now prints
    // it beside its icon, so the hints are on the buttons rather than gone.
    s_chatShortcutText = nullptr;
    populateHeltecBottomNav(s_chatShortcutBar, HELTEC_NAV_HOME);

    // The same cluster the modals' copies of this bar carry.
    buildNavStatusCluster(s_chatShortcutBar, &s_chatStatusBox, &s_chatHeaderGps,
                          &s_chatHeaderWifi, &s_chatChanAlert);
    } else {
    // Bar switched off: fall through to the key-hint strip below, which is the
    // footer this board had before the bar and is still what every other
    // keyboard build draws.
    s_chatShortcutText = lv_label_create(s_chatShortcutBar);
    // Measured against the bar, not the chat column: the two are the same width
    // on most boards, but not where the bar spans the whole display.
#if defined(DEVICE_TDECK_PRO)
    lv_coord_t legendTextW = (lv_coord_t)legendBarW - 10;   // icons on the line below
#else
    lv_coord_t legendTextW = (lv_coord_t)legendBarW - bottomStatusReserveW();
#endif
    if (legendTextW < 40) legendTextW = (lv_coord_t)legendBarW;
    lv_obj_set_width(s_chatShortcutText, legendTextW);
    lv_obj_set_style_text_font(s_chatShortcutText, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_chatShortcutText, lv_color_hex(0xA7C7FF), 0);
    lv_obj_set_style_text_align(s_chatShortcutText, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(s_chatShortcutText, LV_LABEL_LONG_DOT);
#if defined(DEVICE_TDECK_PRO)
    lv_obj_align(s_chatShortcutText, LV_ALIGN_TOP_LEFT, 0, 1);
#else
    lv_obj_align(s_chatShortcutText, LV_ALIGN_LEFT_MID, 2, 0);
#endif
    lv_label_set_text(s_chatShortcutText, chatShortcutHintText());

    s_chatHeaderGps = lv_label_create(s_chatShortcutBar);
    lv_obj_set_style_text_font(s_chatHeaderGps, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_chatHeaderGps, lv_color_hex(0xBFD6FF), 0);
#if defined(DEVICE_TDECK_PRO)
    lv_obj_align(s_chatHeaderGps, LV_ALIGN_BOTTOM_RIGHT, -4, -1);
#else
    lv_obj_align(s_chatHeaderGps, LV_ALIGN_RIGHT_MID, -4, 0);
#endif

    s_chatHeaderWifi = lv_label_create(s_chatShortcutBar);
    lv_obj_set_style_text_font(s_chatHeaderWifi, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_chatHeaderWifi, lv_color_hex(0xBFD6FF), 0);
    lv_obj_align_to(s_chatHeaderWifi, s_chatHeaderGps, LV_ALIGN_OUT_LEFT_MID, -7, 0);

    // Unread messages; see refreshChatAlertIndicator().
    s_chatChanAlert = lv_label_create(s_chatShortcutBar);
    lv_obj_set_style_text_font(s_chatChanAlert, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_chatChanAlert, lv_color_hex(0xF4D35E), 0);
    lv_label_set_text(s_chatChanAlert, LV_SYMBOL_BELL);
    lv_obj_align_to(s_chatChanAlert, s_chatHeaderWifi, LV_ALIGN_OUT_LEFT_MID, -5, 0);
    lv_obj_add_flag(s_chatChanAlert, LV_OBJ_FLAG_HIDDEN);
    }

    // The Global tab (slot CHAN_GLOBAL) first, then the mesh slots, then DMs.
    s_chatTabFont = channelNavFont;
    s_chatTabBtnH = max(channelNavBtnH, 20);
    for (int pos = GLOBAL_CHANNEL_ENABLED ? -1 : 0; pos < MESH_CHANNELS; pos++) {
        const int i = (pos < 0) ? CHAN_GLOBAL : pos;
        createChatTabButton(i);
    }
    for (int n = 0; n < s_dmTabCount; n++) createChatTabButton(s_dmTabOrder[n]);

#if HAS_CHANNEL_PANEL_LOCK
    s_channelColumnFocus = false;
#endif
    if (channelColW > 0) {
        // Docked: the drawer's list, with every channel button in it, becomes a
        // column of the screen. The drawer's own paths stand down
        // (channelListIsDropdown()), so a tap only switches channel.
        lv_obj_set_size(s_channelList, channelColW, (chatY + chatH) - headerTop);
        lv_obj_align(s_channelList, LV_ALIGN_TOP_LEFT, panelMargin + navPadL, headerTop);
        lv_obj_clear_flag(s_channelList, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(s_channelList, lv_color_hex(0x0E285B), 0);
        lv_obj_set_style_bg_opa(s_channelList, LV_OPA_70, 0);
        lv_obj_set_style_border_side(s_channelList, LV_BORDER_SIDE_FULL, 0);
        lv_obj_set_style_radius(s_channelList, 6, 0);
        // The lit row names the channel, so the header need not.
        if (s_channelSelectorBtn) lv_obj_add_flag(s_channelSelectorBtn, LV_OBJ_FLAG_HIDDEN);
    }


    refreshChatComposeButtonState();

    int initialChannel = isChatTab(s_activeChannel) ? s_activeChannel : firstChatTab();
    setActiveChannel(initialChannel);
    // After setActiveChannel, so the selector button has already measured itself
    // and the dropdown can match its width.
    fitChannelDropdownToButtonContent();
    refreshHeaderTime(true);
    refreshHeaderStatus(true);
    lv_scr_load(screen);
}

// Everything parented to s_rootScreen has to be closed through its own path
// while the old tree is still alive: once the root is deleted, lvObjValid()
// cannot tell a stale pointer from a new widget at the same address.
static void closeAllModalsForRebuild() {
    closeSysStatsModal();
    mcScreensCloseAll();
    closeHomeDashboard();

    // Registered dots live in the old tree.
    s_chatDots.count = 0;
    s_dmDots.count = 0;
}

static void rebuildUiForThemeChange(bool reopenCfg) {
    int preservedChannel = isChatTab(s_activeChannel) ? s_activeChannel : firstChatTab();

    for (lv_indev_t *indev = lv_indev_get_next(nullptr); indev;
         indev = lv_indev_get_next(indev)) {
        lv_indev_reset(indev, nullptr);
    }

    closeAllModalsForRebuild();

    lvObjDeleteSafe(s_rootScreen);

    // Explicitly, rather than leaning on the cache's object-pointer check: the
    // rebuild below allocates new buttons immediately after these are freed, so
    // LVGL can hand back the same addresses. A recycled pointer would read as
    // "same object, already painted" and leave a button unstyled.
    invalidateChannelGlowPaint();

    memset(s_channelBtns, 0, sizeof(s_channelBtns));
    memset(s_channelLabels, 0, sizeof(s_channelLabels));
    s_channelStrip = nullptr;
    s_channelList = nullptr;
    s_channelDrawerOpen = false;
    s_channelDrawerScrim = nullptr;
    s_channelSelectorBtn = nullptr;
    s_channelSelectorLabel = nullptr;
    s_channelSelectorCaretLabel = nullptr;
    s_channelSelectorFixedBtnW = 0;
    s_chatHeaderBar = nullptr;
    s_chatHeaderTime = nullptr;
    s_chatHeaderGps = nullptr;
    s_chatHeaderWifi = nullptr;
    s_chatChanAlert = nullptr;
    s_chatHeaderBattText = nullptr;
    s_chatHeaderBattBar = nullptr;
    s_chatPanel = nullptr;
    s_chatList = nullptr;
    s_chatNewMsgBtn = nullptr;
    s_chatNewMsgLabel = nullptr;
    s_chatActBtn = nullptr;
    s_chatBtnRow = nullptr;
    s_chatShortcutBar = nullptr;
    s_chatShortcutText = nullptr;
    s_chatStatusBox = nullptr;

    s_activeChannel = preservedChannel;
    buildUi();
    // Built lit for Home, which the rebuild closed: this is the chat.
    if (s_chatShortcutText == nullptr) navBarSetActive(s_chatShortcutBar, HELTEC_NAV_CHAT);

    for (lv_indev_t *indev = lv_indev_get_next(nullptr); indev;
         indev = lv_indev_get_next(indev)) {
        lv_indev_reset(indev, nullptr);
    }

    if (reopenCfg) reopenCfgModal();
}


static void scheduleUiRebuild(bool reopenCfg) {
    s_uiRebuildPending = true;
    if (reopenCfg) s_uiRebuildReopenCfg = true;
}

static void processPendingUiRebuild() {
    if (!s_uiRebuildPending) return;
    // These own the screen and end on their own; rebuild once they have gone
    // rather than tearing them down mid-flow.
    if (s_tdeckProSleepOverlay) return;
#if defined(DEVICE_TDISPLAY_P4)
    if (kbLandscapePromptUp()) return;
#endif

    const bool reopenCfg = s_uiRebuildReopenCfg;
    s_uiRebuildPending = false;
    s_uiRebuildReopenCfg = false;

    rebuildUiForThemeChange(reopenCfg);
#if HAS_CHANNEL_PANEL_LOCK
    if (s_channelColumnFocusAfterRebuild) {
        s_channelColumnFocusAfterRebuild = false;
        const int sel = s_channelColumnFocusSel;
        s_channelColumnFocusSel = -1;
        s_cardputerDropdownSelection = isChatTab(sel) ? sel : s_activeChannel;
        setChannelColumnFocus(true);
    }
#endif
}

// In-place normalise a serial CLI line: trim whitespace, collapse runs of
// spaces, and lowercase the command so dispatch can use plain strcmp().
static void normalizeSerialCommand(char *line, bool lower) {
    if (!line) return;

    size_t len = strlen(line);
    while (len > 0) {
        char c = line[len - 1];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            line[--len] = '\0';
        } else {
            break;
        }
    }

    size_t start = 0;
    while (line[start] == ' ' || line[start] == '\t') start++;
    if (start > 0) {
        memmove(line, line + start, strlen(line + start) + 1);
    }

    bool lastWasSpace = false;
    size_t out = 0;
    for (size_t i = 0; line[i]; i++) {
        unsigned char c = (unsigned char)line[i];
        if (c == '\t') c = ' ';
        if (c == ' ') {
            if (lastWasSpace) continue;
            lastWasSpace = true;
            line[out++] = ' ';
            continue;
        }
        lastWasSpace = false;
        line[out++] = lower ? (char)tolower(c) : (char)c;
    }
    line[out] = '\0';

    if (out > 0 && line[out - 1] == ' ') {
        line[out - 1] = '\0';
    }
}

// Dispatch a single normalised CLI command.
static void handleSerialCommandLine(char *line) {
    if (!line) return;
    normalizeSerialCommand(line, true);
    if (!line[0]) return;

    if (strcmp(line, "help") == 0 || strcmp(line, "?") == 0) {
        s_cliOut->println("[cli] commands: help | nvs | batt | keys | keys matrix");
        return;
    }

    // On-demand because the boot-time copy is emitted before USB CDC finishes
    // enumerating — on these boards the first second of serial output never
    // reaches the host, and this is exactly the report you need after a reboot.
    if (strcmp(line, "nvs") == 0) {
        logNvsHealth();
        return;
    }

    if (strcmp(line, "batt") == 0 || strcmp(line, "battery") == 0) {
        char snap[192];
        batteryDebugSnapshot(snap, sizeof(snap));
        s_cliOut->println(snap);
        return;
    }

    if (strcmp(line, "keys") == 0 || strcmp(line, "keys trace") == 0) {
        const bool on = !keyboardKeyTrace();
        keyboardSetKeyTrace(on);
        s_cliOut->printf("[cli] key trace %s\n", on ? "ON - press keys to see raw/mapped codes"
                                                 : "off");
        return;
    }

#if defined(DEVICE_TDECK)
    // For the keys the trace above cannot see. The keyboard's own controller
    // swallows some of them -- Alt, and the mic key -- so they never arrive as a
    // character and the only way to identify one is to read the matrix while it
    // is held.
    if (strcmp(line, "keys matrix") == 0) {
        tdeckKeyboardProbeRawMatrix(5000);
        return;
    }
#endif


    s_cliOut->printf("[cli] unknown command: %s\n", line);
    s_cliOut->println("[cli] try: help");
}

// Drain pending bytes from a console and dispatch any complete
// newline-terminated command lines; replies go back to that console.
static void serviceSerialInput(Stream &port, SerialCmdInput &in) {
    while (port.available() > 0) {
        int raw = port.read();
        if (raw < 0) break;

        char c = (char)raw;
        if (c == '\r') continue;

        if (c == '\n') {
            s_cliOut = &port;
            // A cut-off line is dropped, not run: half a `cfg` argument is worse
            // than none.
            if (in.overflow) {
                port.println("[cli] line too long - ignored");
            } else if (in.len > 0) {
                in.buf[in.len] = '\0';
                handleSerialCommandLine(in.buf);
            }
            s_cliOut = &Serial;
            in.len = 0;
            in.buf[0] = '\0';
            in.overflow = false;
            continue;
        }

        if (in.len + 1 < sizeof(in.buf)) {
            in.buf[in.len++] = c;
        } else {
            in.overflow = true;
        }
    }
}

// Called once per loop().
static void serviceSerialCommands() {
    // With the USB companion on, the phone app's frames own the port's input.
    if (!mcCompanionUsbActive()) serviceSerialInput(Serial, s_serialCmdUart);
#if CLI_ON_NATIVE_USB
    serviceSerialInput(USBSerial, s_serialCmdUsb);
#endif
#if SOC_USB_SERIAL_JTAG_SUPPORTED && ARDUINO_USB_MODE && (ARDUINO_USB_CDC_ON_BOOT || CLI_ON_NATIVE_USB)
    // Core 2.0.17's HWCDC can strand output: a write made while it thinks the
    // host is away arms the TX-empty interrupt before queueing, and if that
    // fires in between it finds nothing, disarms itself, and the bytes wait
    // for the next write -- seconds or more. A `cfg` reply stuck like that
    // times out in the web flasher. While anything is queued, do what the
    // driver does to reconnect: arm the interrupt and commit the FIFO, whose
    // (possibly empty) packet the host's pickup turns into that interrupt.
#if ARDUINO_USB_CDC_ON_BOOT
    HWCDC &usbCdc = Serial;
#else
    HWCDC &usbCdc = USBSerial;
#endif
    static int s_usbCdcTxIdleFree = 0;   // ring free space with nothing queued
    const int txFree = usbCdc.availableForWrite();
    if (txFree > s_usbCdcTxIdleFree) s_usbCdcTxIdleFree = txFree;
    if (txFree < s_usbCdcTxIdleFree) {
        usb_serial_jtag_ll_ena_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_IN_EMPTY);
        usb_serial_jtag_ll_txfifo_flush();
    }
#endif
}


#if UI_TANMATSU_LAYOUT
// ── Scrollbar gutters ────────────────────────────────────────────────────────
// LVGL draws a scrollbar inside its container's right edge, on top of the
// children, so anything laid out to that edge is painted over. Rather than
// re-pad the dozens of lists one by one, every container that actually scrolls
// vertically is given enough right padding to clear its own bar. Run after
// each redraw, when layout is current; the padding only ever grows, so a
// container is touched once and the walk is otherwise read-only.
static void reserveScrollbarGutters(lv_obj_t *obj) {
    if (!obj || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)
        && (lv_obj_get_scroll_dir(obj) & LV_DIR_VER)) {
        const lv_scrollbar_mode_t mode = lv_obj_get_scrollbar_mode(obj);
        if (mode != LV_SCROLLBAR_MODE_OFF) {
            const int32_t need = lv_obj_get_style_width(obj, LV_PART_SCROLLBAR)
                               + lv_obj_get_style_pad_right(obj, LV_PART_SCROLLBAR) + 2;
            if (lv_obj_get_style_pad_right(obj, LV_PART_MAIN) < need
                && (mode == LV_SCROLLBAR_MODE_ON
                    || lv_obj_get_scroll_top(obj) > 0
                    || lv_obj_get_scroll_bottom(obj) > 0)) {
                lv_obj_set_style_pad_right(obj, need, LV_PART_MAIN);
            }
        }
    }
    const uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) reserveScrollbarGutters(lv_obj_get_child(obj, (int32_t)i));
}

static void onRefrReadyReserveGutters(lv_event_t *e) {
    lv_display_t *disp = (lv_display_t *)lv_event_get_target(e);
    reserveScrollbarGutters(lv_display_get_screen_active(disp));
    reserveScrollbarGutters(lv_display_get_layer_top(disp));
}
#endif

#if defined(DEVICE_TDECK_PRO)
// ── Page buttons ─────────────────────────────────────────────────────────────
// Dragging a list on e-paper is a panel refresh at every step, so whatever list
// is on top and too long for its box gets a thin scrollbar and, at its right
// edge, an up and a down button that move it a screenful at once. Done here for
// every list rather than where each is built: after each redraw, when layout is
// current. The buttons live on the top layer, so no list has a child it does not
// expect.
static lv_obj_t *s_scrollRailBtn[2] = {nullptr, nullptr};   // up, down
static lv_obj_t *s_scrollRailList = nullptr;

static void onScrollRailPressed(lv_event_t *e) {
    if (!lvObjValid(s_scrollRailList)) return;
    const int dir = (int)(intptr_t)lv_event_get_user_data(e);
    const int32_t h = lv_obj_get_content_height(s_scrollRailList);
    const int32_t step = h > 60 ? h - 24 : h;   // a line or so carries over
    lv_obj_scroll_by_bounded(s_scrollRailList, 0, dir * step, LV_ANIM_OFF);
}

static bool scrollRailOverflows(lv_obj_t *obj) {
    return lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)
           && lv_obj_get_scroll_dir(obj) == LV_DIR_VER
           && !lv_obj_check_type(obj, &lv_textarea_class)
           && (lv_obj_get_scroll_top(obj) > 0 || lv_obj_get_scroll_bottom(obj) > 0);
}

// Where the buttons go: inside the list's border, for its full height.
static lv_area_t scrollRailArea(lv_obj_t *list) {
    lv_area_t a;
    lv_obj_get_coords(list, &a);
    const int32_t in = lv_obj_get_style_border_width(list, LV_PART_MAIN) ? 4 : 0;
    a.x2 -= in;
    a.x1 = a.x2 - kScrollRailW + 1;
    a.y1 += in;
    a.y2 -= in;
    return a;
}

// Nothing (a pop-up, the sleep screen) sits over where its buttons would go.
static bool scrollRailExposed(lv_obj_t *root, lv_obj_t *list) {
    const lv_area_t a = scrollRailArea(list);
    const int32_t ys[3] = {a.y1 + 2, (a.y1 + a.y2) / 2, a.y2 - 2};
    for (int32_t y : ys) {
        lv_point_t p = {(a.x1 + a.x2) / 2, y};
        lv_obj_t *hit = lv_indev_search_obj(root, &p);
        bool mine = hit == nullptr;
        for (lv_obj_t *o = hit; o && !mine; o = lv_obj_get_parent(o)) mine = o == list;
        for (lv_obj_t *o = list; o && !mine; o = lv_obj_get_parent(o)) mine = o == hit;
        if (!mine) return false;
    }
    return true;
}

// A visible bar, in the one gap; writes only what differs, or each redraw would
// ask for the next.
static void scrollRailStyleList(lv_obj_t *list, bool buttons) {
    const int32_t barRight = buttons ? kScrollRailW + 1 : 0;
    if (lv_obj_get_style_bg_opa(list, LV_PART_SCROLLBAR) != LV_OPA_COVER
        || lv_obj_get_style_pad_right(list, LV_PART_SCROLLBAR) != barRight) {
        (lv_obj_set_style_bg_color)(list, paperInk(), LV_PART_SCROLLBAR);
        (lv_obj_set_style_bg_opa)(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
        lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
        lv_obj_set_style_radius(list, 0, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_right(list, barRight, LV_PART_SCROLLBAR);
    }
    if (buttons && lv_obj_get_style_pad_right(list, LV_PART_MAIN) < kListPadRight)
        lv_obj_set_style_pad_right(list, kListPadRight, LV_PART_MAIN);
}

static void scrollRailFind(lv_obj_t *root, lv_obj_t *obj, lv_obj_t *&found) {
    if (!obj || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
    if (scrollRailOverflows(obj)) {
        // The emoji tray has page buttons of its own; a very short list no room.
        const bool buttons = obj != s_emojiPickerGrid && lv_obj_get_height(obj) >= 60;
        scrollRailStyleList(obj, buttons);
        if (buttons && scrollRailExposed(root, obj)) found = obj;   // the last drawn is on top
        return;
    }
    const uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) scrollRailFind(root, lv_obj_get_child(obj, (int32_t)i), found);
}

static void hideScrollRail() {
    s_scrollRailList = nullptr;
    for (lv_obj_t *b : s_scrollRailBtn)
        if (lvObjValid(b) && !lv_obj_has_flag(b, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);
}

static void serviceScrollRail(lv_event_t *e) {
    lv_display_t *disp = (lv_display_t *)lv_event_get_target(e);
    lv_obj_t *root = lv_display_get_screen_active(disp);
    lv_obj_t *list = nullptr;
    if (!s_screenAsleep && !s_tdeckProSleepOverlay) scrollRailFind(root, root, list);
    if (!list) {
        hideScrollRail();
        return;
    }
    s_scrollRailList = list;

    for (int i = 0; i < 2; i++) {
        lv_obj_t *&b = s_scrollRailBtn[i];
        if (!lvObjValid(b)) {
            b = lv_btn_create(lv_display_get_layer_top(disp));
            if (!b) return;
            lv_obj_remove_style_all(b);
            // Outlined: a filled block would bury the arrow.
            lv_obj_set_style_bg_color(b, paperWhite(), 0);
            lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_set_style_border_color(b, paperInk(), 0);
            lv_obj_set_style_radius(b, 4, 0);
            lv_obj_add_event_cb(b, onScrollRailPressed, LV_EVENT_CLICKED,
                                (void *)(intptr_t)(i == 0 ? 1 : -1));
            lv_obj_t *g = lv_label_create(b);
            lv_obj_set_style_text_font(g, &lv_font_montserrat_12, 0);
            lv_obj_set_style_text_color(g, paperInk(), 0);
            lv_label_set_text(g, i == 0 ? LV_SYMBOL_UP : LV_SYMBOL_DOWN);
            lv_obj_center(g);
        }
        const lv_area_t a = scrollRailArea(list);
        const int32_t h = (a.y2 - a.y1 + 1 - 2) / 2;
        const int32_t y = i == 0 ? a.y1 : a.y2 - h + 1;
        if (lv_obj_get_style_x(b, LV_PART_MAIN) != a.x1 || lv_obj_get_style_y(b, LV_PART_MAIN) != y
            || lv_obj_get_style_height(b, LV_PART_MAIN) != h) {
            lv_obj_set_pos(b, a.x1, y);
            lv_obj_set_size(b, kScrollRailW, h);
        }
        if (lv_obj_has_flag(b, LV_OBJ_FLAG_HIDDEN)) lv_obj_remove_flag(b, LV_OBJ_FLAG_HIDDEN);
    }
}
#endif
