// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: the home dashboard. The glance header (clock, date,
// battery, node name) over a band of MeshCore status cards. The trackball
// moves a cursor across the cards and Enter opens what the card is about.

// Defined further down (23_nav.inc / mc_pending.inc).
static void openNavChatShortcut(bool allowChannelList, bool resetChannel);
static void openNodesModal();
static void openCfgModal();

enum HomeDashCursor : uint8_t {
    HOME_CURSOR_NONE = 0,
    HOME_CURSOR_MESSAGES,
    HOME_CURSOR_CONTACTS,
    HOME_CURSOR_RADIO,
};
static constexpr int kHomeCardCount = 3;

struct HomeCards {
    lv_obj_t *card[kHomeCardCount];
    lv_obj_t *value[kHomeCardCount];
    lv_obj_t *detail[kHomeCardCount];
};
static HomeCards s_homeCards = {};
static HomeDashCursor s_homeCursor = HOME_CURSOR_NONE;
static uint32_t s_homeGlanceMinuteKey = UINT32_MAX;
// What the cards last showed; repainted only when it moves.
static uint32_t s_homeCardsKey = UINT32_MAX;

static inline bool homeDashboardVisible() { return lvObjValid(s_homeDash); }

// True only when the dashboard is also the surface on top: anything stacked
// above it on the root screen (other than the nav bar) covers it.
static bool homeDashboardIsForeground() {
    if (!homeDashboardVisible()) return false;
    lv_obj_t *parent = lv_obj_get_parent(s_homeDash);
    if (!parent) return false;

    const int32_t dashIdx = lv_obj_get_index(s_homeDash);
    if (dashIdx < 0) return false;
    const uint32_t childCount = lv_obj_get_child_count(parent);
    for (uint32_t i = (uint32_t)dashIdx + 1; i < childCount; i++) {
        lv_obj_t *above = lv_obj_get_child(parent, (int32_t)i);
        if (!above || above == s_chatShortcutBar) continue;
        if (lv_obj_has_flag(above, LV_OBJ_FLAG_HIDDEN)) continue;
        return false;
    }
    return true;
}

static void homeDashMarkNavBar(bool onDashboard) {
    navBarSetActive(s_chatShortcutBar, onDashboard ? HELTEC_NAV_HOME : HELTEC_NAV_CHAT);
}

// The chat screen's key hints name what the letters do there, not here.
static void homeDashSetFooterMode(bool onDashboard) {
    if (!lvObjValid(s_chatShortcutText)) return;
    if (onDashboard) lv_obj_add_flag(s_chatShortcutText, LV_OBJ_FLAG_HIDDEN);
    else             lv_obj_clear_flag(s_chatShortcutText, LV_OBJ_FLAG_HIDDEN);
}

// True when the bar under the dashboard already shows the Wi-Fi/GPS cluster,
// so the glance header need not carry a second copy.
static bool homeDashFooterShowsStatus() {
    if (!lvObjValid(s_chatShortcutBar)) return false;
    if (!lvObjValid(s_chatHeaderGps) || !lvObjValid(s_chatHeaderWifi)) return false;
    if (navIsSideColumn()) return false;
    for (lv_obj_t *p = lv_obj_get_parent(s_chatHeaderGps); p; p = lv_obj_get_parent(p)) {
        if (p == s_chatShortcutBar) return true;
    }
    return false;
}

static void closeHomeDashboard() {
    homeDashSetFooterMode(false);
    homeDashMarkNavBar(false);
    lvObjDeleteSafe(s_homeDash);
    s_homeGlance = GlanceHeader{};
    s_homeCards = HomeCards{};
    s_homeGlanceMinuteKey = UINT32_MAX;
    s_homeCardsKey = UINT32_MAX;
    s_homeCursor = HOME_CURSOR_NONE;
}

// Where the shortcut bar starts, measured off the bar itself.
static int homeDashboardHeight() {
    const int screenH = lv_disp_get_ver_res(NULL);
    if (navIsSideColumn()) return screenH;
    if (lvObjValid(s_chatShortcutBar) && lvObjValid(s_rootScreen)) {
        lv_obj_update_layout(s_rootScreen);
        const int barY = lv_obj_get_y(s_chatShortcutBar);
        if (barY > 60 && barY <= screenH) return barY;
    }
    return screenH;
}

static void homeDashSetCursor(HomeDashCursor to) {
    s_homeCursor = to;
    for (int i = 0; i < kHomeCardCount; i++) {
        if (!lvObjValid(s_homeCards.card[i])) continue;
        lv_obj_set_style_outline_width(s_homeCards.card[i],
                                       (int)to == i + 1 ? 2 : 0, 0);
    }
}

static void homeDashOpen(HomeDashCursor target) {
    switch (target) {
        case HOME_CURSOR_MESSAGES: openNavChatShortcut(/*allowChannelList=*/true, /*resetChannel=*/false); break;
        case HOME_CURSOR_CONTACTS: closeHomeDashboard(); openNodesModal(); break;
        case HOME_CURSOR_RADIO:    closeHomeDashboard(); openCfgModal(); break;
        default: break;
    }
}

static void homeDashCardClickCb(lv_event_t *e) {
    const HomeDashCursor target =
        (HomeDashCursor)(uintptr_t)lv_event_get_user_data(e);
    homeDashOpen(target);
}

static int homeDashUnreadTotal() {
    int total = 0;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
        total += the_mesh.unread(McMesh::channelKey((uint8_t)i));
    }
    return total + mcPendingDmUnreadCount();
}

static void refreshHomeCards(bool force) {
    if (!lvObjValid(s_homeCards.card[0])) return;
    const int unread = homeDashUnreadTotal();
    const int contacts = the_mesh.contactCount();
    const uint32_t key = ((uint32_t)(unread & 0xFFFF) << 16) | (uint32_t)(contacts & 0xFFFF);
    if (!force && key == s_homeCardsKey) return;
    s_homeCardsKey = key;

    char buf[48];
    snprintf(buf, sizeof(buf), "%d", unread);
    lv_label_set_text(s_homeCards.value[0], buf);
    lv_label_set_text(s_homeCards.detail[0], unread ? TR("unread") : TR("No new messages"));

    snprintf(buf, sizeof(buf), "%d", contacts);
    lv_label_set_text(s_homeCards.value[1], buf);
    lv_label_set_text(s_homeCards.detail[1], TR("known"));

    McPrefs prefs;
    mcPrefsLoad(prefs, "");
    snprintf(buf, sizeof(buf), "%.3f", (double)prefs.freq);
    lv_label_set_text(s_homeCards.value[2], buf);
    snprintf(buf, sizeof(buf), "BW%.1f SF%u CR%u%s", (double)prefs.bw,
             (unsigned)prefs.sf, (unsigned)prefs.cr, s_radioReady ? "" : " !");
    lv_label_set_text(s_homeCards.detail[2], buf);
}

static void buildHomeCard(lv_obj_t *row, int idx, const char *title, int cardW, int cardH) {
    lv_obj_t *card = lv_obj_create(row);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, cardW, cardH);
    lv_obj_set_style_bg_color(card, lvColorFrom565(s_ui.panelBg), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 6, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lvColorFrom565(s_ui.divider), 0);
    lv_obj_set_style_outline_color(card, lvColorFrom565(s_ui.selectAccent), 0);
    lv_obj_set_style_outline_pad(card, 1, 0);
    lv_obj_set_style_outline_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 4, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, homeDashCardClickCb, LV_EVENT_CLICKED,
                        (void *)(uintptr_t)(idx + 1));

    lv_obj_t *head = lv_label_create(card);
    lv_obj_set_style_text_font(head, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(head, lvColorFrom565(s_ui.textDim), 0);
    lv_label_set_text(head, title);
    lv_obj_align(head, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *value = lv_label_create(card);
    lv_obj_set_style_text_font(value, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(value, lvColorFrom565(s_ui.textMain), 0);
    lv_label_set_text(value, "");
    lv_obj_align(value, LV_ALIGN_LEFT_MID, 0, 2);

    lv_obj_t *detail = lv_label_create(card);
    lv_obj_set_style_text_font(detail, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(detail, lvColorFrom565(s_ui.textDim), 0);
    lv_obj_set_width(detail, cardW - 8);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
    lv_label_set_text(detail, "");
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    s_homeCards.card[idx] = card;
    s_homeCards.value[idx] = value;
    s_homeCards.detail[idx] = detail;
}

static void refreshHomeDashboard(bool force) {
    if (!homeDashboardVisible()) return;

    const time_t now = time(nullptr);
    const uint32_t minuteKey = (now >= kClockSetEpoch)
                                   ? (uint32_t)(now / 60)
                                   : (0x80000000u | (millis() / 60000UL));
    if (force || minuteKey != s_homeGlanceMinuteKey) {
        updateGlanceHeader(s_homeGlance);
        s_homeGlanceMinuteKey = minuteKey;
        force = true;
    } else if (glanceStatusIconsKey() != s_homeGlance.statusKey) {
        paintGlanceStatusIcons(s_homeGlance);
    }
    refreshHomeCards(force);
}

static void homeDashRaiseBar() {
    if (lvObjValid(s_chatShortcutBar)) lv_obj_move_foreground(s_chatShortcutBar);
}

static void openHomeDashboard() {
    if (!s_rootScreen) return;
    if (homeDashboardVisible()) {
        homeDashSetFooterMode(true);
        homeDashMarkNavBar(true);
        lv_obj_move_foreground(s_homeDash);
        homeDashRaiseBar();
        refreshHomeDashboard(true);
        return;
    }
    closeHomeDashboard();

    const int contentH = homeDashboardHeight();
    const int dashW = (int)lv_disp_get_hor_res(NULL) - navSideInsetLeft() - navSideInsetRight();
    s_homeDash = lv_obj_create(s_rootScreen);
    lv_obj_remove_style_all(s_homeDash);
    lv_obj_set_size(s_homeDash, dashW, lv_disp_get_ver_res(NULL));
    lv_obj_align(s_homeDash, LV_ALIGN_TOP_LEFT, navSideInsetLeft(), 0);
    lv_obj_clear_flag(s_homeDash, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_homeDash, glancePalette(/*themed=*/true).bg, 0);
    lv_obj_set_style_bg_opa(s_homeDash, LV_OPA_COVER, 0);
    // Swallow taps: the chat screen is still built underneath.
    lv_obj_add_flag(s_homeDash, LV_OBJ_FLAG_CLICKABLE);

    buildGlanceHeader(s_homeDash, s_homeGlance, !homeDashFooterShowsStatus(),
                      /*themed=*/true);

    const int bandTop = glanceBandTop();
    const int bandH = contentH - bandTop - 4;
    if (bandH >= 48) {
        constexpr int kGap = 6;
        constexpr int kSide = 6;
        const int cardW = (dashW - 2 * kSide - kGap * (kHomeCardCount - 1)) / kHomeCardCount;
        const int cardH = bandH > 76 ? 76 : bandH;
        lv_obj_t *row = lv_obj_create(s_homeDash);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, dashW - 2 * kSide, cardH + 4);
        lv_obj_align(row, LV_ALIGN_TOP_LEFT, kSide, bandTop);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        buildHomeCard(row, 0, TR("Messages"), cardW, cardH);
        buildHomeCard(row, 1, TR("Contacts"), cardW, cardH);
        buildHomeCard(row, 2, TR("Radio"), cardW, cardH);
    }

    s_homeGlanceMinuteKey = UINT32_MAX;
    refreshHomeDashboard(true);
    homeDashSetFooterMode(true);
    homeDashMarkNavBar(true);
    lv_obj_move_foreground(s_homeDash);
    homeDashRaiseBar();
}

// The dashboard has one face; the band does not turn.
static void homeDashCarouselGo(int delta) {
    (void)delta;
}

// Down puts the cursor on the first card, Left/Right step across the cards,
// Up/Down off the row put it away. Enter opens what the cursor is on.
// Returns true when the key was the cursor's.
static bool homeDashCursorKey(char k) {
    const bool up    = (k == KEY_SCROLL_UP || k == 'j' || k == 'J');
    const bool down  = (k == KEY_SCROLL_DN || k == 'k' || k == 'K');
    const bool left  = (k == KEY_PREV_CHAN);
    const bool right = (k == KEY_NEXT_CHAN);
    const bool enter = (k == KEY_ENTER || k == KEY_ROLLER);
    const bool back  = (k == KEY_ESCAPE || k == KEY_BACKSPACE);

    if (!lvObjValid(s_homeCards.card[0])) return false;
    if (s_homeCursor == HOME_CURSOR_NONE) {
        if (down || left || right) {
            homeDashSetCursor(right || down ? HOME_CURSOR_MESSAGES : HOME_CURSOR_RADIO);
            return true;
        }
        return false;
    }
    if (enter) { homeDashOpen(s_homeCursor); return true; }
    if (left || right) {
        int next = (int)s_homeCursor + (right ? 1 : -1);
        if (next < 1) next = kHomeCardCount;
        if (next > kHomeCardCount) next = 1;
        homeDashSetCursor((HomeDashCursor)next);
        return true;
    }
    if (up || down) { homeDashSetCursor(HOME_CURSOR_NONE); return true; }
    homeDashSetCursor(HOME_CURSOR_NONE);
    return back;
}

// The lock screen's carousel is not part of this shell: its message band is
// laid out straight onto the overlay (buildLockCarousel() returning nullptr is
// the documented fallback).
static lv_obj_t *buildLockCarousel(lv_obj_t *overlay, int top, int height) {
    (void)overlay; (void)top; (void)height;
    return nullptr;
}
static void resetLockCarousel() {}
static void refreshLockCarouselPage() {}
static void serviceLockCarousel(uint32_t nowMs) { (void)nowMs; }
