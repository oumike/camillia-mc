// SPDX-License-Identifier: GPL-3.0-or-later
// Part of main_lvgl.cpp: repeater and room servers -- logging in, the
// repeater admin screen, and the Tools and Live screens that lead to them.
// The admin flow (log in, status, neighbours, CLI) follows wadamesh's
// src/ui-touch/RepeaterAdminApp.h (GPL-3.0, ALLFATHER-BV/wadamesh); the
// screens are camillia's own.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.
//
// Tools lists the repeaters and room servers we know, plus "Heard recently"
// (Live): every contact by its last advert. Enter on a server logs in, or
// goes straight in if this boot already did: a repeater opens its admin
// screen (status, neighbours, and its thread as a CLI console), a room opens
// as a DM thread whose posts go through McMesh::sendRoomPost().
//
// A server ignores a wrong password, so "Login failed" is McMesh's timeout.

// ── Logins ───────────────────────────────────────────────────────────────────
struct SrvSession {
    uint8_t prefix[6];
    bool used;
    bool admin;
};
static constexpr int kSrvSessions = 8;
static SrvSession s_srvSessions[kSrvSessions] = {};
static int s_srvSessionNext = 0;
static uint8_t s_srvLoginPrefix[6] = {0};
static bool s_srvLoginPending = false;

static SrvSession *srvSessionFind(const uint8_t prefix[6]) {
    for (SrvSession &s : s_srvSessions) {
        if (s.used && memcmp(s.prefix, prefix, 6) == 0) return &s;
    }
    return nullptr;
}

static void srvSessionSet(const uint8_t prefix[6], bool admin) {
    SrvSession *s = srvSessionFind(prefix);
    if (!s) {
        s = &s_srvSessions[s_srvSessionNext];
        s_srvSessionNext = (s_srvSessionNext + 1) % kSrvSessions;
    }
    memcpy(s->prefix, prefix, 6);
    s->used = true;
    s->admin = admin;
}

static bool srvIsServerType(uint8_t type) {
    return type == MC_TYPE_REPEATER || type == MC_TYPE_ROOM;
}

static void openSrvAdmin(const uint8_t prefix[6]);
#if UI_TOUCH_ONLY_PROFILE
static void srvComposeCommand();
#endif

static bool onSrvPasswordCommit(const char *text, char *err, size_t errCap) {
    if (!the_mesh.login(s_srvLoginPrefix, text)) {
        snprintf(err, errCap, "%s", TR("Could not send the login."));
        return false;
    }
    s_srvLoginPending = true;
    ContactInfo ci;
    the_mesh.contactByPrefix(s_srvLoginPrefix, ci);
    openCfgActionMessageModal(TR("Logging in..."), ci.name[0] ? ci.name : TR("Log in"));
    return true;
}

// The password box for one server; its answer is a LoginResult event.
static void openServerLogin(const uint8_t prefix[6]) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(prefix, ci) || !srvIsServerType(ci.type)) return;
    memcpy(s_srvLoginPrefix, prefix, 6);
    static char title[48];
    snprintf(title, sizeof(title), "%s %s", TR("Log in:"), ci.name[0] ? ci.name : "?");
    openSetTextModal(title, "", 15, /*password=*/true, TR("blank = guest"), onSrvPasswordCommit);
}

// Into a server we are logged in to, or its login first.
static void openServer(const uint8_t prefix[6]) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(prefix, ci) || !srvIsServerType(ci.type)) return;
    if (!srvSessionFind(prefix)) {
        openServerLogin(prefix);
        return;
    }
    if (ci.type == MC_TYPE_ROOM) {
        closeNodesModal();
        openDmModalFor(prefix);
    } else {
        openSrvAdmin(prefix);
    }
}

// ── Repeater admin screen ────────────────────────────────────────────────────
// Status and neighbours on the left, the repeater's thread on the right: the
// commands sent with Space and the replies the repeater sends back.
static constexpr int kSrvNeighbours = 10;
static constexpr uint8_t kSrvNbrPrefixLen = 6;   // enough for contactByPrefix()
static constexpr int kSrvWindowMsgs = 40;
static constexpr int kSrvScrollStep = 40;

static lv_obj_t *s_srvInfoTitle = nullptr;
static lv_obj_t *s_srvInfoPane = nullptr;
static lv_obj_t *s_srvInfoLabel = nullptr;
static lv_obj_t *s_srvCliTitle = nullptr;
static lv_obj_t *s_srvCliList = nullptr;
static uint8_t s_srvPrefix[6] = {0};
static uint8_t s_srvType = 0;
static char s_srvStatusText[360] = "";
static char s_srvNbrText[560] = "";
static bool s_srvDirty = true;
static uint32_t s_srvRenderedSig = 0;

static void srvRequestStatus() {
    snprintf(s_srvStatusText, sizeof(s_srvStatusText), "%s",
             the_mesh.requestStatus(s_srvPrefix) ? TR("Asking...") : TR("Could not send."));
    s_srvDirty = true;
}

static void srvRequestNeighbours() {
    if (s_srvType != MC_TYPE_REPEATER) return;
    snprintf(s_srvNbrText, sizeof(s_srvNbrText), "%s",
             the_mesh.requestNeighbours(s_srvPrefix, kSrvNeighbours, kSrvNbrPrefixLen)
                 ? TR("Asking...") : TR("Could not send."));
    s_srvDirty = true;
}

static void srvTakeStatus() {
    uint8_t buf[MAX_PACKET_PAYLOAD];
    const size_t n = the_mesh.serverReply(s_srvPrefix, McReq::Status, buf, sizeof(buf));
    McServerStatus st;
    if (!mcParseServerStatus(buf, n, s_srvType == MC_TYPE_ROOM, st)) {
        snprintf(s_srvStatusText, sizeof(s_srvStatusText), "%s", TR("Reply not understood."));
        return;
    }
    mcFormatServerStatus(st, s_srvStatusText, sizeof(s_srvStatusText));
}

static void srvTakeNeighbours() {
    uint8_t buf[MAX_PACKET_PAYLOAD];
    const size_t n = the_mesh.serverReply(s_srvPrefix, McReq::Neighbours, buf, sizeof(buf));
    McNeighbour nb[kSrvNeighbours];
    uint16_t total = 0;
    const int count = mcParseNeighbours(buf, n, kSrvNbrPrefixLen, nb, kSrvNeighbours, &total);
    if (count < 0) {
        snprintf(s_srvNbrText, sizeof(s_srvNbrText), "%s", TR("Reply not understood."));
        return;
    }
    if (count == 0) {
        snprintf(s_srvNbrText, sizeof(s_srvNbrText), "%s", TR("None heard."));
        return;
    }
    size_t used = 0;
    for (int i = 0; i < count && used < sizeof(s_srvNbrText); i++) {
        char name[32], ago[16], snr[12];
        ContactInfo ci;
        if (the_mesh.contactByPrefix(nb[i].prefix, ci) && ci.name[0]) {
            snprintf(name, sizeof(name), "%s", ci.name);
        } else {
            snprintf(name, sizeof(name), "%02x%02x%02x%02x", nb[i].prefix[0], nb[i].prefix[1],
                     nb[i].prefix[2], nb[i].prefix[3]);
        }
        mcFormatDuration(nb[i].heard_ago, ago, sizeof(ago));
        mcFormatSnrQ4(nb[i].snr_q4, snr, sizeof(snr));
        used += snprintf(s_srvNbrText + used, sizeof(s_srvNbrText) - used, "%s%s\n  %s dB, %s %s",
                         i ? "\n" : "", name, snr, ago, TR("ago"));
    }
    if (total > count && used < sizeof(s_srvNbrText)) {
        snprintf(s_srvNbrText + used, sizeof(s_srvNbrText) - used, "\n(%d %s %u)", count,
                 TR("of"), (unsigned)total);
    }
}

// A tap on a console line does nothing (the chat's own handler would act on
// the channel view).
static void onSrvCliPressed(lv_event_t *e) { (void)e; }

static void refreshSrvAdmin(bool force) {
    if (!s_srvAdminModal) return;
    if (!lvObjAlive(s_srvAdminModal) || !lvObjAlive(s_srvCliList) || !lvObjAlive(s_srvInfoLabel)) {
        closeSrvAdmin();
        return;
    }
    const McThreadKey key = McMesh::dmKey(s_srvPrefix);
    const int count = the_mesh.msgCount(key);
    if (count > 0 && !s_screenAsleep && the_mesh.unread(key) > 0) the_mesh.markRead(key);

    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix(chatThreadRevision(key, count));
    mix(chatRenderContextSignature());
    if (!force && !s_srvDirty && h == s_srvRenderedSig) return;
    s_srvRenderedSig = h;
    s_srvDirty = false;

    ContactInfo ci;
    const bool known = the_mesh.contactByPrefix(s_srvPrefix, ci);
    const SrvSession *sess = srvSessionFind(s_srvPrefix);
    char route[16] = "";
    if (known) mcFormatRoute(ci.out_path_len, route, sizeof(route));
    char title[64];
    snprintf(title, sizeof(title), "%s  (%s)", known ? ci.name : "?",
             sess && sess->admin ? TR("admin") : TR("guest"));
    setLabelTextEmojiSafe(s_srvCliTitle, title);
    lv_label_set_text_fmt(s_srvInfoTitle, "%s  %s", TR("Status"), route);

    static char info[sizeof(s_srvStatusText) + sizeof(s_srvNbrText) + 96];
    if (s_srvType == MC_TYPE_REPEATER) {
        snprintf(info, sizeof(info), "%s\n\n%s\n%s", s_srvStatusText, TR("Neighbours"), s_srvNbrText);
    } else {
        snprintf(info, sizeof(info), "%s", s_srvStatusText);
    }
    setLabelTextEmojiSafe(s_srvInfoLabel, info);

    lv_obj_clean(s_srvCliList);
    if (count == 0) {
        lv_obj_t *empty = lv_label_create(s_srvCliList);
        lv_obj_set_width(empty, lv_pct(100));
        lv_obj_set_style_text_font(empty, scaledChatFont(kChannelChatFont), 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_label_set_text(empty, sess && sess->admin
                                     ? TR("Space to send a command, e.g. ver, clock, get name.")
                                     : TR("Commands need the admin password. I to log in again."));
        return;
    }
    const int start = count > kSrvWindowMsgs ? count - kSrvWindowMsgs : 0;
    const ChatRenderOut out = chatRenderThread(s_srvCliList, key, start, count, -1, 0, onSrvCliPressed);
    lv_obj_update_layout(s_srvCliList);
    if (out.last) lv_obj_scroll_to_view(out.last, LV_ANIM_OFF);
    const int32_t gap = lv_obj_get_scroll_bottom(s_srvCliList);
    if (gap > 0) lv_obj_scroll_to_y(s_srvCliList, lv_obj_get_scroll_y(s_srvCliList) + gap, LV_ANIM_OFF);
}

static void closeSrvAdmin() {
    if (s_composeModal && s_composeTarget == COMPOSE_TARGET_DM) closeComposePrompt();
    lvObjDeleteSafe(s_srvAdminModal);
    s_srvAdminModal = nullptr;
    s_srvInfoTitle = nullptr;
    s_srvInfoPane = nullptr;
    s_srvInfoLabel = nullptr;
    s_srvCliTitle = nullptr;
    s_srvCliList = nullptr;
}

static void openSrvAdmin(const uint8_t prefix[6]) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(prefix, ci)) return;
    closeSrvAdmin();
    if (!s_rootScreen) return;
    if (s_pickMenuModal) closePickMenu();
    closeHomeDashboard();
    memcpy(s_srvPrefix, prefix, 6);
    s_srvType = ci.type;
    s_srvStatusText[0] = '\0';
    s_srvNbrText[0] = '\0';

    const int modalW = lv_disp_get_hor_res(NULL);
    const int modalH = lv_disp_get_ver_res(NULL);
    const int contentW = modalW - 8;
    const int leftW = (contentW * 42) / 100;
    const int rightW = contentW - leftW - 7;

    s_srvAdminModal = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_srvAdminModal, modalW, modalH);
    lv_obj_align(s_srvAdminModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_srvAdminModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_srvAdminModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_srvAdminModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_srvAdminModal, 0, 0);
    lv_obj_set_style_radius(s_srvAdminModal, 0, 0);
    lv_obj_set_style_pad_all(s_srvAdminModal, 4, 0);
    lv_obj_set_style_pad_row(s_srvAdminModal, 4, 0);
    lv_obj_set_flex_flow(s_srvAdminModal, LV_FLEX_FLOW_COLUMN);

    buildScreenHeader(s_srvAdminModal, TR("Repeater"));
#if UI_TOUCH_ONLY_PROFILE
    // Space, R, N and I as buttons: there are no keys to press.
    {
        lv_obj_t *row = buildSecondaryHeader(s_srvAdminModal);
        secondaryHeaderBtn(row, TR("Command"), [](lv_event_t *) { srvComposeCommand(); });
        secondaryHeaderBtn(row, TR("Status"), [](lv_event_t *) {
            srvRequestStatus();
            refreshSrvAdmin(true);
        });
        secondaryHeaderBtn(row, TR("Neighbours"), [](lv_event_t *) {
            srvRequestNeighbours();
            refreshSrvAdmin(true);
        });
        secondaryHeaderBtn(row, TR("Log in"), [](lv_event_t *) { openServerLogin(s_srvPrefix); });
    }
#endif

    lv_obj_t *content = lv_obj_create(s_srvAdminModal);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_pad_column(content, 3, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_ROW);

    dmBuildPane(content, leftW, TR("Status"), &s_srvInfoTitle, &s_srvInfoPane, 0);
    lv_obj_set_style_text_color(s_srvInfoTitle, lv_color_hex(0x8FA9D6), 0);
    s_srvInfoLabel = lv_label_create(s_srvInfoPane);
    lv_obj_set_width(s_srvInfoLabel, lv_pct(100));
    lv_obj_set_style_text_font(s_srvInfoLabel, emojiFont(&lv_font_montserrat_10), 0);
    lv_obj_set_style_text_color(s_srvInfoLabel, lv_color_hex(0xD9E8FF), 0);
    lv_label_set_long_mode(s_srvInfoLabel, LV_LABEL_LONG_WRAP);

    lv_obj_t *rule = lv_obj_create(content);
    lv_obj_remove_style_all(rule);
    lv_obj_set_size(rule, 1, lv_pct(100));
    lv_obj_set_style_bg_color(rule, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);

    dmBuildPane(content, rightW, "", &s_srvCliTitle, &s_srvCliList, 1);
    lv_obj_set_style_text_color(s_srvCliTitle, lv_color_hex(0xFFFFFF), 0);

#if !UI_TOUCH_ONLY_PROFILE
    lv_obj_t *hint = lv_label_create(s_srvAdminModal);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_DOT);
    lv_label_set_text_fmt(hint, TR("Space=Command  R=Status  N=Neighbours  I=Log in  %s=Back"),
                          modalCloseKeyLabel());
#endif
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(s_srvAdminModal, HELTEC_NAV_NODES);
#endif

    srvRequestStatus();
    s_srvDirty = true;
    refreshSrvAdmin(true);
}

static void srvComposeCommand() {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(s_srvPrefix, ci)) return;
    openDmComposePrompt(s_srvPrefix, ci.name);
}

static bool handleSrvAdminKey(int k) {
    if (!s_srvAdminModal) return false;
    if (isModalCloseKey(k)) {
        closeSrvAdmin();
    } else if (k == ' ' || k == KEY_ENTER || k == KEY_ROLLER) {
        srvComposeCommand();
    } else if (k == 'r' || k == 'R') {
        srvRequestStatus();
        refreshSrvAdmin(true);
    } else if (k == 'n' || k == 'N') {
        srvRequestNeighbours();
        refreshSrvAdmin(true);
    } else if (k == 'i' || k == 'I') {
        openServerLogin(s_srvPrefix);
    } else if (k == 'h' || k == 'H') {
        mcScreensCloseAll();
        openHomeDashboard();
    } else if (k == KEY_SCROLL_UP && lvObjValid(s_srvCliList)) {
        lv_obj_scroll_by_bounded(s_srvCliList, 0, kSrvScrollStep, LV_ANIM_OFF);
    } else if (k == KEY_SCROLL_DN && lvObjValid(s_srvCliList)) {
        lv_obj_scroll_by_bounded(s_srvCliList, 0, -kSrvScrollStep, LV_ANIM_OFF);
    } else if (k == KEY_PREV_CHAN && lvObjValid(s_srvInfoPane)) {
        lv_obj_scroll_by_bounded(s_srvInfoPane, 0, kSrvScrollStep, LV_ANIM_OFF);
    } else if (k == KEY_NEXT_CHAN && lvObjValid(s_srvInfoPane)) {
        lv_obj_scroll_by_bounded(s_srvInfoPane, 0, -kSrvScrollStep, LV_ANIM_OFF);
    }
    return true;
}

// ── Repeaters & rooms, and Live ──────────────────────────────────────────────
// Two lists of contacts, most recently heard first, sharing one builder, both
// opened over Contacts. Repeaters & rooms has a "Heard recently" row first,
// then the servers; Live (Heard recently) has every contact, as the newest
// adverts.
struct SrvRow {
    uint8_t prefix[6];
    char name[32];
    uint8_t type;
    uint8_t pathLen;
    uint32_t lastmod;
};
static constexpr int kSrvListRows = 30;

struct SrvList {
    lv_obj_t **modal;
    lv_obj_t *list;
    SrvRow rows[kSrvListRows];
    int count;
    int sel;
    bool liveRow;     // Repeaters & rooms: row 0 opens Live
    bool serversOnly;
    bool dirty;
    uint32_t sig;
};
static SrvList s_serversList = {&s_serversModal, nullptr, {}, 0, 0, true, true, true, 0};
static SrvList s_liveListView = {&s_liveModal, nullptr, {}, 0, 0, false, false, true, 0};

static void srvListSnapshot(SrvList &L) {
    L.count = 0;
    const int n = the_mesh.contactCount();
    ContactInfo ci;
    for (int i = 0; i < n; i++) {
        if (!the_mesh.contactAt(i, ci)) continue;
        if (L.serversOnly && !srvIsServerType(ci.type)) continue;
        SrvRow r;
        memcpy(r.prefix, ci.id.pub_key, 6);
        snprintf(r.name, sizeof(r.name), "%s", ci.name[0] ? ci.name : "?");
        r.type = ci.type;
        r.pathLen = ci.out_path_len;
        r.lastmod = ci.lastmod;
        // Kept sorted newest first; the oldest falls off a full list.
        int j = L.count < kSrvListRows ? L.count++ : kSrvListRows;
        if (j == kSrvListRows && r.lastmod <= L.rows[kSrvListRows - 1].lastmod) continue;
        if (j == kSrvListRows) j = kSrvListRows - 1;
        while (j > 0 && L.rows[j - 1].lastmod < r.lastmod) {
            L.rows[j] = L.rows[j - 1];
            j--;
        }
        L.rows[j] = r;
    }
}

static int srvListRowCount(const SrvList &L) { return L.count + (L.liveRow ? 1 : 0); }

// The contact behind a list row, or null for the Live row.
static const SrvRow *srvListRowAt(const SrvList &L, int idx) {
    if (L.liveRow) idx--;
    return idx >= 0 && idx < L.count ? &L.rows[idx] : nullptr;
}

static void onSrvListRowPressed(lv_event_t *e);

static lv_obj_t *srvListAddRow(SrvList &L, int idx, const char *text, bool sel) {
    lv_obj_t *row = lv_btn_create(L.list);
    lv_obj_set_width(row, lv_pct(98));
    lv_obj_set_height(row, 24);
    lv_obj_set_style_radius(row, 4, 0);
    lv_obj_set_style_pad_hor(row, 4, 0);
    lv_obj_set_style_pad_ver(row, 1, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    paintContactRow(row, sel);
    lv_obj_add_event_cb(row, onSrvListRowPressed, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
    lv_obj_t *lbl = lv_label_create(row);
    lv_obj_set_width(lbl, lv_pct(100));
    lv_obj_set_style_text_font(lbl, emojiFont(&lv_font_montserrat_12), 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xE8F1FF), 0);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    setLabelTextEmojiSafe(lbl, text);
    lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 0, 0);
    return row;
}

static void refreshSrvList(SrvList &L, bool force) {
    if (!*L.modal) return;
    if (!lvObjAlive(*L.modal) || !lvObjAlive(L.list)) {
        if (&L == &s_serversList) closeServersModal();
        else closeLiveModal();
        return;
    }
    if (!force && !L.dirty) return;
    L.dirty = false;
    srvListSnapshot(L);
    const int total = srvListRowCount(L);
    if (L.sel >= total) L.sel = total - 1;
    if (L.sel < 0) L.sel = 0;

    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix((uint32_t)L.count);
    mix((uint32_t)L.sel);
    mix(the_mesh.rtcNow() / 60);   // ages are shown in minutes and up
    for (int i = 0; i < L.count; i++) {
        uint32_t p;
        memcpy(&p, L.rows[i].prefix, 4);
        mix(p);
        mix(L.rows[i].lastmod);
        mix(L.rows[i].pathLen);
        mix(srvSessionFind(L.rows[i].prefix) ? 1u : 0u);
    }
    if (!force && h == L.sig) return;
    L.sig = h;

    lv_obj_clean(L.list);
    lv_obj_t *selRow = nullptr;
    const uint32_t now = the_mesh.rtcNow();
    for (int i = 0; i < total; i++) {
        const SrvRow *r = srvListRowAt(L, i);
        char text[96];
        if (!r) {
            snprintf(text, sizeof(text), "%s  %s", LV_SYMBOL_LIST, TR("Heard recently"));
        } else {
            char route[16], age[16];
            mcFormatRoute(r->pathLen, route, sizeof(route));
            mcFormatAge(now, r->lastmod, age, sizeof(age));
            snprintf(text, sizeof(text), "%s  %s%s   %s, %s", contactTypeIcon(r->type), r->name,
                     srvSessionFind(r->prefix) ? "  " LV_SYMBOL_OK : "", route, age);
        }
        lv_obj_t *row = srvListAddRow(L, i, text, i == L.sel);
        if (i == L.sel) selRow = row;
    }
    if (total == 0 || (L.liveRow && L.count == 0)) {
        lv_obj_t *empty = lv_label_create(L.list);
        lv_obj_set_width(empty, lv_pct(100));
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_label_set_text(empty, L.liveRow ? TR("No repeaters or room servers heard yet.")
                                           : TR("Nothing heard yet."));
    }
    lv_obj_update_layout(L.list);
    if (selRow) lv_obj_scroll_to_view(selRow, LV_ANIM_OFF);
}

static void srvListActivate(SrvList &L, bool forceLogin) {
    const SrvRow *r = srvListRowAt(L, L.sel);
    if (!r) {
        if (L.liveRow && L.sel == 0) openLiveModal();
        return;
    }
    uint8_t prefix[6];
    memcpy(prefix, r->prefix, 6);
    if (srvIsServerType(r->type)) {
        if (forceLogin) openServerLogin(prefix);
        else openServer(prefix);
    } else if (r->type == MC_TYPE_CHAT) {
        openDmModalFor(prefix);
    }
}

static void onSrvListRowPressed(lv_event_t *e) {
    SrvList &L = lvObjValid(s_liveModal) ? s_liveListView : s_serversList;
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx == L.sel) {
        srvListActivate(L, false);
    } else {
        L.sel = idx;
        refreshSrvList(L, true);
    }
}

static void openSrvList(SrvList &L, const char *title, const char *hint) {
    if (*L.modal && !lvObjAlive(*L.modal)) {
        lvObjDeleteSafe(*L.modal);
        *L.modal = nullptr;
    }
    if (!s_rootScreen) return;
    if (*L.modal) {
        lv_obj_move_foreground(*L.modal);
        return;
    }
    if (s_pickMenuModal) closePickMenu();
    closeHomeDashboard();

    lv_obj_t *m = lv_obj_create(s_rootScreen);
    *L.modal = m;
    lv_obj_set_size(m, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_align(m, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(m, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(m, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(m, 0, 0);
    lv_obj_set_style_radius(m, 0, 0);
    lv_obj_set_style_pad_all(m, 4, 0);
    lv_obj_set_style_pad_row(m, 4, 0);
    lv_obj_set_flex_flow(m, LV_FLEX_FLOW_COLUMN);

    buildScreenHeader(m, title);

    L.list = lv_obj_create(m);
    lv_obj_set_width(L.list, lv_pct(100));
    lv_obj_set_flex_grow(L.list, 1);
    setupVScroll(L.list);
    lv_obj_set_scrollbar_mode(L.list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_opa(L.list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(L.list, 0, 0);
    lv_obj_set_style_pad_all(L.list, 0, 0);
    lv_obj_set_style_pad_right(L.list, 6, 0);
    lv_obj_set_style_pad_row(L.list, 2, 0);
    lv_obj_set_style_width(L.list, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(L.list, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(L.list, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_flex_flow(L.list, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *h = lv_label_create(m);
    lv_obj_set_width(h, lv_pct(100));
    lv_obj_set_style_text_font(h, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(h, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(h, LV_LABEL_LONG_DOT);
#if UI_TOUCH_ONLY_PROFILE
    (void)hint;
    lv_label_set_text(h, TR("Tap to select, tap again to open"));
#else
    lv_label_set_text_fmt(h, hint, modalCloseKeyLabel());
#endif
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(m, HELTEC_NAV_NODES);
#endif

    L.sel = 0;
    L.sig = 0;
    refreshSrvList(L, true);
}

static void closeSrvList(SrvList &L) {
    lvObjDeleteSafe(*L.modal);
    *L.modal = nullptr;
    L.list = nullptr;
}

static void openServersModal() {
    openSrvList(s_serversList, TR("Repeaters & rooms"), TR("Enter=Open  I=Log in  %s=Back"));
}
static void closeServersModal() { closeSrvList(s_serversList); }
static void openLiveModal() {
    openSrvList(s_liveListView, TR("Heard recently"), TR("Enter=Message / Log in  %s=Back"));
}
static void closeLiveModal() {
    closeSrvList(s_liveListView);
}

static bool handleSrvListKey(SrvList &L, int k) {
    if (!*L.modal) return false;
    const int total = srvListRowCount(L);
    if (isModalCloseKey(k)) {
        closeSrvList(L);
    } else if (k == KEY_SCROLL_UP || k == KEY_PREV_CHAN) {
        if (L.sel > 0) L.sel--;
        refreshSrvList(L, true);
    } else if (k == KEY_SCROLL_DN || k == KEY_NEXT_CHAN) {
        if (L.sel < total - 1) L.sel++;
        refreshSrvList(L, true);
    } else if (k == KEY_ENTER || k == KEY_ROLLER) {
        srvListActivate(L, false);
    } else if (k == 'i' || k == 'I') {
        srvListActivate(L, true);
    } else if (k == 'h' || k == 'H') {
        mcScreensCloseAll();
        openHomeDashboard();
    }
    return true;
}

// Keys while one of this file's screens is on top. True when taken.
static bool handleServerScreensKey(int k) {
    if (handleSrvAdminKey(k)) return true;
    if (handleSrvListKey(s_liveListView, k)) return true;
    return handleSrvListKey(s_serversList, k);
}

// ── Mesh events ──────────────────────────────────────────────────────────────
static void mcHandleServerEvent(const McEvent &ev) {
    switch (ev.type) {
        case McEvt::LoginResult: {
            if (!s_srvLoginPending || memcmp(ev.key.pub_prefix, s_srvLoginPrefix, 6) != 0) break;
            s_srvLoginPending = false;
            closeCfgActionMessageModal();
            ContactInfo ci;
            the_mesh.contactByPrefix(s_srvLoginPrefix, ci);
            if (!(ev.arg & 1)) {
                openCfgActionMessageModal(
                    TR("Login failed: wrong password, or the server is out of reach."),
                    ci.name[0] ? ci.name : TR("Log in"));
                break;
            }
            srvSessionSet(s_srvLoginPrefix, (ev.arg & 2) != 0);
            s_serversList.dirty = true;
            s_liveListView.dirty = true;
            if (s_srvAdminModal && memcmp(s_srvPrefix, s_srvLoginPrefix, 6) == 0) {
                srvRequestStatus();
                refreshSrvAdmin(true);
            } else {
                openServer(s_srvLoginPrefix);
            }
            break;
        }
        case McEvt::ServerReply: {
            if (!s_srvAdminModal || memcmp(ev.key.pub_prefix, s_srvPrefix, 6) != 0) break;
            const McReq kind = (McReq)ev.seq;
            if (kind == McReq::Status) {
                if (ev.arg) srvTakeStatus();
                else snprintf(s_srvStatusText, sizeof(s_srvStatusText), "%s", TR("No reply."));
                // One request at a time: the neighbours follow the status.
                if (s_srvType == MC_TYPE_REPEATER && !s_srvNbrText[0]) srvRequestNeighbours();
            } else if (kind == McReq::Neighbours) {
                if (ev.arg) srvTakeNeighbours();
                else snprintf(s_srvNbrText, sizeof(s_srvNbrText), "%s", TR("No reply."));
            }
            s_srvDirty = true;
            break;
        }
        case McEvt::MsgAdded:
        case McEvt::AckChanged:
            if (!ev.key.is_channel) s_srvDirty = true;
            break;
        case McEvt::ContactChanged:
        case McEvt::ContactRemoved:
        case McEvt::PathChanged:
            s_serversList.dirty = true;
            s_liveListView.dirty = true;
            s_srvDirty = true;
            break;
        default:
            break;
    }
}

// From the UI tick: redraw whichever of these screens is up, if stale.
static void refreshServerScreens() {
    if (s_srvAdminModal) refreshSrvAdmin(false);
    // Ages move on with no event; once a minute is enough for them.
    static uint32_t lastAgeTick = 0;
    const uint32_t nowMin = millis() / 60000;
    if (nowMin != lastAgeTick) {
        lastAgeTick = nowMin;
        s_serversList.dirty = true;
        s_liveListView.dirty = true;
    }
    if (s_serversModal) refreshSrvList(s_serversList, false);
    if (s_liveModal) refreshSrvList(s_liveListView, false);
}

// ── Shared ───────────────────────────────────────────────────────────────────
// Every MeshCore screen and popup, for global navigation and the UI rebuild.
static void mcScreensCloseAll() {
    closeChannelActionsModal();
    closeChanCfgModal();
    closeEmojiPicker();
    closeComposePrompt();
    closePickMenu();
    closeSetTextModal();
    closeSrvAdmin();
    closeDmModal();
    closeNodesModal();
    closeCfgModal();
    closeLegendModal();
    closeServersModal();
    closeLiveModal();
    closeToolScreens(true);
    closeCfgActionMessageModal();
}
