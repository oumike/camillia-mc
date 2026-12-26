// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0): 21_dm.inc, on MeshCore's
// direct messages.
// Part of main_lvgl.cpp: the Direct Messages screen, and what the mesh's
// contact and DM events do to the UI.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.
//
// Conversations on the left, newest first; the selected one's messages on
// the right, drawn by the chat view's renderer (chatRenderThread()) so a DM
// looks like a channel post, ACK marks included. A thread is keyed by the
// contact's 6-byte key prefix (McMesh::dmKey()).

static constexpr int kDmMaxConvs = 48;          // McStore::kMaxThreads
static constexpr int kDmWindowMsgs = 40;        // newest messages built
static constexpr int kDmScrollStep = 40;

static McThreadKey s_dmConvKeys[kDmMaxConvs + 1];
static int s_dmConvCount = 0;
static int s_dmSelection = 0;
static bool s_dmMsgPanelFocused = false;
// A contact opened from Contacts before there is any thread with it.
static uint8_t s_dmExtraPrefix[6] = {0};
static bool s_dmHasExtra = false;
static bool s_dmDirty = true;
static uint32_t s_dmRenderedSig = 0;

static int mcDmUnreadCount() { return the_mesh.dmUnreadTotal(); }

// A contact's name, or its key prefix in hex once it is no longer a contact.
static void dmPeerName(const uint8_t prefix[6], char *out, size_t cap, ContactInfo *ciOut = nullptr) {
    ContactInfo ci;
    if (the_mesh.contactByPrefix(prefix, ci)) {
        snprintf(out, cap, "%s", ci.name[0] ? ci.name : "?");
        if (ciOut) *ciOut = ci;
        return;
    }
    contactPrefixHex(prefix, out, cap);
    if (ciOut) memset(ciOut, 0, sizeof(*ciOut));
}

// True while the selected thread is actually in front of the user.
static bool dmThreadOnScreen() {
    return lvObjValid(s_dmModal) && s_dmPeerValid && !s_screenAsleep && !glanceOverlayHidesUi();
}

static void dmCollectConversations() {
    s_dmConvCount = the_mesh.dmThreads(s_dmConvKeys, kDmMaxConvs);
    if (!s_dmHasExtra) return;
    for (int i = 0; i < s_dmConvCount; i++) {
        if (memcmp(s_dmConvKeys[i].pub_prefix, s_dmExtraPrefix, 6) == 0) {
            s_dmHasExtra = false;   // it has a thread now
            return;
        }
    }
    // The new conversation goes first, where it will be once it has a message.
    memmove(&s_dmConvKeys[1], &s_dmConvKeys[0], sizeof(McThreadKey) * s_dmConvCount);
    s_dmConvKeys[0] = McMesh::dmKey(s_dmExtraPrefix);
    s_dmConvCount++;
}

static void onDmConversationPressed(lv_event_t *e);
static void onDmMessagePressed(lv_event_t *e);

static void dmBuildConversationRows(const lv_font_t *font) {
    lv_obj_clean(s_dmConvList);
    lv_obj_t *selRow = nullptr;
    for (int i = 0; i < s_dmConvCount; i++) {
        const bool sel = (i == s_dmSelection);
        lv_obj_t *row = lv_btn_create(s_dmConvList);
        lv_obj_set_width(row, lv_pct(97));
        lv_obj_set_height(row, 22);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_left(row, 3, 0);
        lv_obj_set_style_pad_right(row, 3, 0);
        lv_obj_set_style_pad_top(row, 1, 0);
        lv_obj_set_style_pad_bottom(row, 1, 0);
        lv_obj_set_style_border_width(row, sel ? 2 : 1, 0);
        lv_obj_set_style_border_color(row, sel ? lv_color_hex(0x90B4FF) : lv_color_hex(0x2B4D8C), 0);
        lv_obj_set_style_bg_color(row, sel ? lv_color_hex(0x2A4E8F) : lv_color_hex(0x123266), 0);
        lv_obj_set_style_bg_opa(row, sel ? LV_OPA_70 : LV_OPA_40, 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_add_event_cb(row, onDmConversationPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (sel) selRow = row;

        char name[32];
        dmPeerName(s_dmConvKeys[i].pub_prefix, name, sizeof(name));
        const int unread = the_mesh.unread(s_dmConvKeys[i]);
        char text[48];
        if (unread > 0) snprintf(text, sizeof(text), "%s (%d)", name, unread);
        else            snprintf(text, sizeof(text), "%s", name);

        lv_obj_t *lbl = lv_label_create(row);
        lv_obj_set_width(lbl, lv_pct(100));
        lv_obj_set_style_text_font(lbl, font, 0);
        lv_obj_set_style_text_color(lbl, unread > 0 ? lv_color_hex(0xFFE08A) : lv_color_hex(0xE8F1FF), 0);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
        setLabelTextEmojiSafe(lbl, text);
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 0, 0);
    }
    if (s_dmConvCount == 0) {
        lv_obj_t *empty = lv_label_create(s_dmConvList);
        lv_obj_set_width(empty, lv_pct(100));
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_label_set_text(empty, TR("No conversations. N for Contacts, then D to write."));
    }
    lv_obj_update_layout(s_dmConvList);
    if (selRow) lv_obj_scroll_to_view(selRow, LV_ANIM_OFF);
}

// The thread dmBuildMessages() last drew, for a tap on one of its messages.
static McThreadKey s_dmMsgKey = {};

static void dmBuildMessages(const McThreadKey *key) {
    lv_obj_clean(s_dmMsgList);
    s_dmMsgKey = key ? *key : McThreadKey{};
    const int count = key ? the_mesh.msgCount(*key) : 0;
    if (count == 0) {
        lv_obj_t *empty = lv_label_create(s_dmMsgList);
        lv_obj_set_width(empty, lv_pct(100));
        lv_obj_set_style_text_font(empty, scaledChatFont(kChannelChatFont), 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_label_set_text(empty, key ? TR("No messages yet. Space to write.") : "");
        return;
    }
    const int start = count > kDmWindowMsgs ? count - kDmWindowMsgs : 0;
    const ChatRenderOut out =
        chatRenderThread(s_dmMsgList, *key, start, count, -1, 0, onDmMessagePressed);
    lv_obj_update_layout(s_dmMsgList);
    if (out.last) lv_obj_scroll_to_view(out.last, LV_ANIM_OFF);
    const int32_t gap = lv_obj_get_scroll_bottom(s_dmMsgList);
    if (gap > 0) lv_obj_scroll_to_y(s_dmMsgList, lv_obj_get_scroll_y(s_dmMsgList) + gap, LV_ANIM_OFF);
}

static void refreshDmPanelFocusStyles() {
    const lv_color_t on = lv_color_hex(0xFFFFFF);
    const lv_color_t off = lv_color_hex(0x8FA9D6);
    if (lvObjValid(s_dmConvTitle)) {
        lv_obj_set_style_text_color(s_dmConvTitle, s_dmMsgPanelFocused ? off : on, 0);
    }
    if (lvObjValid(s_dmMsgTitle)) {
        lv_obj_set_style_text_color(s_dmMsgTitle, s_dmMsgPanelFocused ? on : off, 0);
    }
}

static void refreshDmModal(bool force) {
    if (!s_dmModal) return;
    if (!lvObjAlive(s_dmModal) || !lvObjAlive(s_dmConvList) || !lvObjAlive(s_dmMsgList)) {
        closeDmModal();
        return;
    }

    dmCollectConversations();
    // Keep the same contact selected as the list reorders under it.
    int sel = -1;
    if (s_dmPeerValid) {
        for (int i = 0; i < s_dmConvCount; i++) {
            if (memcmp(s_dmConvKeys[i].pub_prefix, s_dmPeer, 6) == 0) {
                sel = i;
                break;
            }
        }
    }
    if (sel < 0) sel = min(s_dmSelection, s_dmConvCount - 1);
    if (sel < 0) sel = 0;
    s_dmSelection = sel;
    const McThreadKey *key = s_dmConvCount > 0 ? &s_dmConvKeys[sel] : nullptr;
    s_dmPeerValid = key != nullptr;
    if (key) memcpy(s_dmPeer, key->pub_prefix, 6);
    else s_dmMsgPanelFocused = false;

    if (key && dmThreadOnScreen() && the_mesh.unread(*key) > 0) the_mesh.markRead(*key);

    // Everything the two panes show, so an unchanged screen is left alone.
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix((uint32_t)s_dmConvCount);
    mix((uint32_t)s_dmSelection);
    mix(s_dmMsgPanelFocused ? 1u : 0u);
    for (int i = 0; i < s_dmConvCount; i++) {
        uint32_t p;
        memcpy(&p, s_dmConvKeys[i].pub_prefix, 4);
        mix(p);
        mix((uint32_t)the_mesh.unread(s_dmConvKeys[i]));
    }
    if (key) mix(chatThreadRevision(*key, the_mesh.msgCount(*key)));
    mix(chatRenderContextSignature());
    if (!force && !s_dmDirty && h == s_dmRenderedSig) return;
    s_dmDirty = false;
    s_dmRenderedSig = h;

    dmBuildConversationRows(&lv_font_montserrat_12);

    if (lvObjValid(s_dmMsgTitle)) {
        if (key) {
            char name[32], route[16], title[64];
            ContactInfo ci;
            dmPeerName(key->pub_prefix, name, sizeof(name), &ci);
            if (ci.name[0]) {
                mcFormatRoute(ci.out_path_len, route, sizeof(route));
                snprintf(title, sizeof(title), "%s  (%s)", name, route);
            } else {
                snprintf(title, sizeof(title), "%s  (%s)", name, TR("not a contact"));
            }
            setLabelTextEmojiSafe(s_dmMsgTitle, title);
        } else {
            lv_label_set_text(s_dmMsgTitle, TR("Messages"));
        }
    }
    dmBuildMessages(key);
    refreshDmPanelFocusStyles();
}

static void dmSelect(int idx) {
    if (idx < 0 || idx >= s_dmConvCount) return;
    s_dmSelection = idx;
    memcpy(s_dmPeer, s_dmConvKeys[idx].pub_prefix, 6);
    s_dmPeerValid = true;
    refreshDmModal(true);
}

static void dmComposeToSelected() {
    if (!s_dmPeerValid) return;
    char name[32];
    dmPeerName(s_dmPeer, name, sizeof(name));
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(s_dmPeer, ci)) {
        openCfgActionMessageModal(TR("No longer a contact; wait for its next advert."),
                                  TR("Direct message"));
        return;
    }
    openDmComposePrompt(s_dmPeer, name);
}

static void onDmConversationPressed(lv_event_t *e) {
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    s_dmMsgPanelFocused = (idx == s_dmSelection);
    dmSelect(idx);
}

// First tap focuses the thread; a tap on one of our messages after that
// lists the repeaters heard passing it on.
static void onDmMessagePressed(lv_event_t *e) {
    if (!s_dmMsgPanelFocused) {
        s_dmMsgPanelFocused = true;
        refreshDmModal(true);
        return;
    }
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    McMsg m;
    if (the_mesh.msgAt(s_dmMsgKey, idx, m)) openRepeatersModal(m);
}

static lv_obj_t *dmBuildPane(lv_obj_t *parent, int width, const char *titleText,
                             lv_obj_t **titleOut, lv_obj_t **listOut, lv_coord_t rowGap) {
    lv_obj_t *pane = lv_obj_create(parent);
    lv_obj_set_size(pane, width, lv_pct(100));
    lv_obj_clear_flag(pane, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(pane, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pane, 0, 0);
    lv_obj_set_style_pad_all(pane, 2, 0);
    lv_obj_set_style_pad_row(pane, 2, 0);
    lv_obj_set_flex_flow(pane, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *title = lv_label_create(pane);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_font(title, emojiFont(&lv_font_montserrat_10), 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_label_set_text(title, titleText);
    *titleOut = title;

    lv_obj_t *list = lv_obj_create(pane);
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_flex_grow(list, 1);
    setupVScroll(list);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 0, 0);
    lv_obj_set_style_pad_right(list, 6, 0);
    lv_obj_set_style_pad_row(list, rowGap, 0);
    lv_obj_set_style_width(list, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(list, 2, LV_PART_SCROLLBAR);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    *listOut = list;
    return pane;
}

static void closeDmModal() {
    if (s_composeModal && s_composeTarget == COMPOSE_TARGET_DM) closeComposePrompt();
    lvObjDeleteSafe(s_dmModal);
    s_dmModal = nullptr;
    s_dmConvTitle = nullptr;
    s_dmConvList = nullptr;
    s_dmMsgTitle = nullptr;
    s_dmMsgList = nullptr;
    s_dmPeerValid = false;
    s_dmHasExtra = false;
    s_dmMsgPanelFocused = false;
}

static void openDmModal() {
    if (s_dmModal && !lvObjAlive(s_dmModal)) closeDmModal();
    if (!s_rootScreen || s_dmModal) return;
    if (s_composeModal) closeComposePrompt();
    if (s_pickMenuModal) closePickMenu();
    closeChannelActionsModal();
    closeNodesModal();
    closeHomeDashboard();

    const int modalW = lv_disp_get_hor_res(NULL);
    const int modalH = lv_disp_get_ver_res(NULL);
    const int contentW = navContentW() - 8;
    const int leftW = max(96, (contentW * 38) / 100);
    const int rightW = contentW - leftW - 7;

    s_dmModal = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_dmModal, modalW, modalH);
    lv_obj_align(s_dmModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_dmModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_dmModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_dmModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_dmModal, 0, 0);
    lv_obj_set_style_radius(s_dmModal, 0, 0);
    lv_obj_set_style_pad_all(s_dmModal, 4, 0);
    lv_obj_set_style_pad_row(s_dmModal, 4, 0);
    lv_obj_set_flex_flow(s_dmModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_dmModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    buildScreenHeader(s_dmModal, TR("Direct Messages"));
#if UI_TOUCH_ONLY_PROFILE
    // Space as a button: Write to the selected conversation.
    secondaryHeaderBtn(buildSecondaryHeader(s_dmModal), TR("Write"),
                       [](lv_event_t *) { dmComposeToSelected(); });
#endif

    lv_obj_t *content = lv_obj_create(s_dmModal);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_pad_column(content, 3, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_ROW);

    dmBuildPane(content, leftW, TR("Conversations"), &s_dmConvTitle, &s_dmConvList, 2);

    lv_obj_t *rule = lv_obj_create(content);
    lv_obj_remove_style_all(rule);
    lv_obj_set_size(rule, 1, lv_pct(100));
    lv_obj_set_style_bg_color(rule, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);

    lv_obj_t *msgPane =
        dmBuildPane(content, rightW, TR("Messages"), &s_dmMsgTitle, &s_dmMsgList, 1);
#if UI_TOUCH_ONLY_PROFILE
    // New Message under the open conversation, as on camillia-mt's DM screen.
    if (!onScreenButtonsHidden()) {
        lv_obj_t *newBtn = lv_btn_create(msgPane);
        lv_obj_set_width(newBtn, lv_pct(100));
#if defined(DEVICE_CROWPANEL_50)
        lv_obj_set_height(newBtn, 44);
#else
        lv_obj_set_height(newBtn, 24);
#endif
        lv_obj_set_style_radius(newBtn, 4, 0);
        lv_obj_set_style_pad_all(newBtn, 2, 0);
        lv_obj_set_style_shadow_width(newBtn, 0, 0);
        lv_obj_set_style_bg_color(newBtn, lv_color_hex(0x16386F), 0);
        lv_obj_set_style_bg_opa(newBtn, LV_OPA_80, 0);
        lv_obj_set_style_border_width(newBtn, 1, 0);
        lv_obj_set_style_border_color(newBtn, lv_color_hex(0x8FB5E6), 0);
        lv_obj_add_event_cb(newBtn, [](lv_event_t *) { dmComposeToSelected(); },
                            LV_EVENT_CLICKED, nullptr);
        lv_obj_t *newLbl = lv_label_create(newBtn);
#if defined(DEVICE_CROWPANEL_50)
        lv_obj_set_style_text_font(newLbl, &lv_font_montserrat_18, 0);
#else
        lv_obj_set_style_text_font(newLbl, &lv_font_montserrat_10, 0);
#endif
        lv_obj_set_style_text_color(newLbl, lv_color_hex(0xE8F1FF), 0);
        lv_label_set_long_mode(newLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_max_width(newLbl, lv_pct(100), 0);
        lv_label_set_text_fmt(newLbl, "%s  %s", LV_SYMBOL_EDIT, TR("New Message"));
        lv_obj_center(newLbl);
    }
#else
    (void)msgPane;
#endif

#if !UI_TOUCH_ONLY_PROFILE
    lv_obj_t *hint = lv_label_create(s_dmModal);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_DOT);
    lv_label_set_text_fmt(hint, TR("Enter=Open  Space=Write  N=Contacts  %s=Back"),
                          modalCloseKeyLabel());
#endif
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(s_dmModal, HELTEC_NAV_DM);
#endif

    s_dmSelection = 0;
    s_dmDirty = true;
    refreshDmModal(true);
}

// The DM screen on one contact's conversation, ready to read or write.
static void openDmModalFor(const uint8_t prefix[6]) {
    closeDmModal();
    openDmModal();
    if (!s_dmModal) return;
    // After opening: its first draw selects the newest conversation.
    memcpy(s_dmExtraPrefix, prefix, 6);
    memcpy(s_dmPeer, prefix, 6);
    s_dmHasExtra = true;
    s_dmPeerValid = true;
    s_dmMsgPanelFocused = true;
    refreshDmModal(true);
}

// Keys while the DM screen is up. True when taken.
static bool handleDmKey(int k) {
    if (!s_dmModal) return false;
    if (isModalCloseKey(k)) {
        if (s_dmMsgPanelFocused) {
            s_dmMsgPanelFocused = false;
            refreshDmModal(true);
        } else {
            closeDmModal();
        }
        return true;
    }
    if (k == ' ') {
        dmComposeToSelected();
        return true;
    }
    if (k == 'n' || k == 'N') {
        closeDmModal();
        openNodesModal();
        return true;
    }
    if (k == 'h' || k == 'H') {
        closeDmModal();
        openHomeDashboard();
        return true;
    }
    if (s_dmMsgPanelFocused) {
        if (k == KEY_SCROLL_UP && lvObjValid(s_dmMsgList)) {
            lv_obj_scroll_by_bounded(s_dmMsgList, 0, kDmScrollStep, LV_ANIM_OFF);
        } else if (k == KEY_SCROLL_DN && lvObjValid(s_dmMsgList)) {
            lv_obj_scroll_by_bounded(s_dmMsgList, 0, -kDmScrollStep, LV_ANIM_OFF);
        } else if (k == KEY_PREV_CHAN) {
            s_dmMsgPanelFocused = false;
            refreshDmModal(true);
        } else if (k == KEY_ENTER || k == KEY_ROLLER) {
            dmComposeToSelected();
        }
        return true;
    }
    if (k == KEY_SCROLL_UP) {
        dmSelect(s_dmSelection - 1);
    } else if (k == KEY_SCROLL_DN) {
        dmSelect(s_dmSelection + 1);
    } else if ((k == KEY_ENTER || k == KEY_ROLLER || k == KEY_NEXT_CHAN) && s_dmPeerValid) {
        s_dmMsgPanelFocused = true;
        refreshDmModal(true);
    }
    return true;
}

// ── Mesh events ──────────────────────────────────────────────────────────────
// Contact and DM events mark the two screens stale; the UI tick redraws them.
static void mcHandleContactEvent(const McEvent &ev) {
    switch (ev.type) {
        case McEvt::MsgAdded:
        case McEvt::AckChanged:
            // A failure tick carries no key; it may be any thread's.
            if (!ev.key.is_channel) s_dmDirty = true;
            break;
        case McEvt::ContactChanged:
        case McEvt::ContactRemoved:
        case McEvt::PathChanged:
            s_contactsDirty = true;
            s_dmDirty = true;
            break;
        default:
            break;
    }
}

// From the UI tick: redraw whichever of the two screens is up, if stale.
static void refreshContactScreens() {
    if (s_dmModal) refreshDmModal(false);
    if (s_nodesModal) refreshNodesModal(false);
    refreshServerScreens();
    toolsSampleTick();
    refreshToolsScreens();
}
