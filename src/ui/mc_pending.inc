// SPDX-License-Identifier: GPL-3.0-or-later
// Part of main_lvgl.cpp: temporary stand-ins for the screens later tasks of
// plan 1 rewire onto MeshCore. Each opener puts up a "coming soon" panel in
// the slot the real screen will use, so the close/back logic elsewhere keeps
// working unchanged. Each task deletes the block it replaces.

static void mcPendingPanelClickCb(lv_event_t *e);

// One full-screen panel: the screen's header, and a line saying which update
// brings it.
static lv_obj_t *mcPendingOpenPanel(lv_obj_t *&slot, const char *title, const char *note,
                                    bool comingSoon = true) {
    if (!s_rootScreen) return nullptr;
    if (lvObjValid(slot)) {
        lv_obj_move_foreground(slot);
        return slot;
    }
    closeHomeDashboard();
    lv_obj_t *panel = lv_obj_create(s_rootScreen);
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_align(panel, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(panel, lvColorFrom565(s_ui.bgMain), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(panel, mcPendingPanelClickCb, LV_EVENT_CLICKED, nullptr);

    buildScreenHeader(panel, title);

    lv_obj_t *label = lv_label_create(panel);
    lv_obj_set_width(label, lv_disp_get_hor_res(NULL) - 32);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(label, lvColorFrom565(s_ui.textMain), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    char text[160];
    if (comingSoon) {
        snprintf(text, sizeof(text), "%s\n\n%s\n\n%s", TR("Coming soon"), note,
                 TR("Esc / Home to go back"));
    } else {
        snprintf(text, sizeof(text), "%s\n\n%s", note, TR("Esc / Home to go back"));
    }
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 10);

    slot = panel;
    return panel;
}

static void mcPendingClose(lv_obj_t *&slot) {
    lvObjDeleteSafe(slot);
    slot = nullptr;
}

// ── Task 6: channels, chat and compose ───────────────────────────────────────
static void openChannelActionsModal() {
    mcPendingOpenPanel(s_channelActionsModal, TR("Channels"), "MeshCore channels (Task 6)");
}
static void closeChannelActionsModal() { mcPendingClose(s_channelActionsModal); }
static void openComposePrompt(int initialChar, const char *prefill) {
    (void)initialChar; (void)prefill;
    mcPendingOpenPanel(s_composeModal, TR("Compose"), "Channel messages (Task 6)");
}
static void closeComposePrompt() { mcPendingClose(s_composeModal); }
// No message selection until the chat view exists.
static void clearSelectedMsgContext() {}
static void refreshChatView(bool force) { (void)force; }
static void refreshChatComposeButtonState() {}

// Channel label for the chat header and the lock screen. Task 6 replaces it
// with the channel list proper.
static void mcPendingChannelLabel(int idx, char *out, size_t outLen) {
    if (!out || outLen == 0) return;
    ChannelDetails ch;
    if (idx >= 0 && the_mesh.channelAt(idx, ch) && ch.name[0]) {
        snprintf(out, outLen, "%s", ch.name);
    } else {
        snprintf(out, outLen, "ch%d", idx);
    }
}

// ── Task 7: contacts and direct messages ─────────────────────────────────────
static void openDmModal() {
    mcPendingOpenPanel(s_dmModal, TR("Direct Messages"), "MeshCore direct messages (Task 7)");
}
static void closeDmModal() { mcPendingClose(s_dmModal); }
static void openNodesModal() {
    mcPendingOpenPanel(s_nodesModal, TR("Contacts"), "MeshCore contacts (Task 7)");
}
static void closeNodesModal() { mcPendingClose(s_nodesModal); }
static int mcPendingDmUnreadCount() { return 0; }

// ── Task 9: settings, and the help screen that lives under it ────────────────
static void openCfgModal() {
    mcPendingOpenPanel(s_cfgModal, TR("Settings"), "Settings (Task 9)");
}
static void closeCfgModal() { mcPendingClose(s_cfgModal); }
static void openLegendModal() {
    mcPendingOpenPanel(s_legendModal, TR("Help"), "Help (Task 9)");
}
static void closeLegendModal() { mcPendingClose(s_legendModal); }
static void refreshCfgWifiPickerModal() {}
// Settings' one-line result popup; the low-battery notices use it too.
static void openCfgActionMessageModal(const char *msg, const char *title) {
    mcPendingClose(s_cfgActionMsgModal);
    mcPendingOpenPanel(s_cfgActionMsgModal, title ? title : TR("Notice"),
                       msg ? msg : "", /*comingSoon=*/false);
}
static void closeCfgActionMessageModal() { mcPendingClose(s_cfgActionMsgModal); }

// ── Task 10: tools (repeater and room server admin) ──────────────────────────
static void openLiveToolsModal() {
    mcPendingOpenPanel(s_liveToolsModal, TR("Tools"), "Repeater and room tools (Task 10)");
}
static void closeLiveToolsModal() { mcPendingClose(s_liveToolsModal); }
// The nav bar's Live cell. No live packet feed on MeshCore yet; it lands on
// the same stand-in as Tools.
static void openLiveModal() {
    mcPendingOpenPanel(s_liveModal, TR("Live"), "Repeater and room tools (Task 10)");
}
static void closeLiveModal() { mcPendingClose(s_liveModal); }
static void closeToolScreens(bool closeLive) {
    if (closeLive) closeLiveModal();
}

// ── Shared ───────────────────────────────────────────────────────────────────
static bool mcPendingAnyOpen() {
    return lvObjValid(s_channelActionsModal) || lvObjValid(s_composeModal)
        || lvObjValid(s_dmModal) || lvObjValid(s_nodesModal)
        || lvObjValid(s_cfgModal) || lvObjValid(s_legendModal)
        || lvObjValid(s_liveToolsModal) || lvObjValid(s_liveModal)
        || lvObjValid(s_cfgActionMsgModal);
}

static void mcPendingCloseAll() {
    closeChannelActionsModal();
    closeComposePrompt();
    closeDmModal();
    closeNodesModal();
    closeCfgModal();
    closeLegendModal();
    closeLiveToolsModal();
    closeLiveModal();
    closeCfgActionMessageModal();
}

static void mcPendingPanelClickCb(lv_event_t *e) {
    (void)e;
    mcPendingCloseAll();
    openHomeDashboard();
}
