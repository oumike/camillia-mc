// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0): the Nodes list of
// 15_nodes_list_map.inc and 17_nodes_actions.inc, on MeshCore's contacts.
// Part of main_lvgl.cpp: the Contacts screen and its actions.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.
//
// A MeshCore contact is a node that has adverted to us: a chat client, a
// repeater, a room server or a sensor. Its route is either flood (no path
// known yet) or the path learned from the last message that reached it.

static void openDmChatFor(const uint8_t prefix[6]);
static void openSrvAdmin(const uint8_t prefix[6]);

// What the list shows of one contact, copied out under the mesh lock so the
// list never holds a pointer into meshcomod's table.
struct ContactRow {
    uint8_t prefix[6];
    char name[32];
    uint8_t type;
    uint8_t flags;
    uint8_t pathLen;
    uint32_t lastmod;
    int32_t latE6, lonE6;   // from its adverts; 0/0 when it sent none
};

static constexpr int kContactsMax = MAX_CONTACTS;
// Rows built at a time; the rest exist only in the snapshot.
static constexpr int kContactsWindow = 30;
static constexpr int kContactsPage = 8;

static ContactRow *s_contacts = nullptr;   // PSRAM while the screen is up
static int s_contactsCount = 0;
static int s_contactsSel = 0;
static int s_contactsFirst = 0;            // first row in the built window
static bool s_contactsDirty = true;
static lv_obj_t *s_contactsTitle = nullptr;
static lv_obj_t *s_contactsList = nullptr;
static lv_obj_t *s_contactsDetail = nullptr;
static lv_obj_t *s_contactsRows[kContactsWindow] = {};
// Two panes on a wide display; on a narrow one a single list, with each
// contact's details on a screen of their own (s_contactInfoModal).
static constexpr int kContactsWideMin = 480;
static bool s_contactsWide = false;
static lv_obj_t *s_contactInfoBody = nullptr;
static lv_obj_t *s_contactKeys = nullptr;       // the shortcuts for the contact shown
static uint8_t s_contactInfoPrefix[6] = {0};
// The contact an action menu or confirm is about.
static uint8_t s_contactActionPrefix[6] = {0};

static const char *contactTypeIcon(uint8_t type) {
    switch (type) {
        case MC_TYPE_REPEATER: return LV_SYMBOL_SHUFFLE;
        case MC_TYPE_ROOM:     return LV_SYMBOL_HOME;
        case MC_TYPE_SENSOR:   return LV_SYMBOL_EYE_OPEN;
        default:               return LV_SYMBOL_ENVELOPE;
    }
}

static void contactPrefixHex(const uint8_t prefix[6], char *out, size_t cap) {
    snprintf(out, cap, "%02x%02x%02x%02x%02x%02x", prefix[0], prefix[1], prefix[2], prefix[3],
             prefix[4], prefix[5]);
}

// Favourites first, then the most recently heard.
static bool contactRowBefore(const ContactRow &a, const ContactRow &b) {
    const bool fa = a.flags & 0x01, fb = b.flags & 0x01;
    if (fa != fb) return fa;
    return a.lastmod > b.lastmod;
}

static void contactsSnapshot() {
    if (!s_contacts) return;
    uint8_t keep[6];
    const bool haveKeep = s_contactsSel >= 0 && s_contactsSel < s_contactsCount;
    if (haveKeep) memcpy(keep, s_contacts[s_contactsSel].prefix, 6);

    s_contactsCount = 0;
    const int n = the_mesh.contactCount();
    ContactInfo ci;
    for (int i = 0; i < n && s_contactsCount < kContactsMax; i++) {
        if (!the_mesh.contactAt(i, ci)) continue;
        ContactRow &r = s_contacts[s_contactsCount++];
        memcpy(r.prefix, ci.id.pub_key, 6);
        snprintf(r.name, sizeof(r.name), "%s", ci.name);
        r.type = ci.type;
        r.flags = ci.flags;
        r.pathLen = ci.out_path_len;
        r.lastmod = ci.lastmod;
        r.latE6 = ci.gps_lat;
        r.lonE6 = ci.gps_lon;
    }
    // Insertion sort: the list is mostly in order already between snapshots.
    for (int i = 1; i < s_contactsCount; i++) {
        ContactRow cur = s_contacts[i];
        int j = i;
        while (j > 0 && contactRowBefore(cur, s_contacts[j - 1])) {
            s_contacts[j] = s_contacts[j - 1];
            j--;
        }
        s_contacts[j] = cur;
    }

    // The same contact stays selected; one that has gone leaves the cursor
    // where it was.
    int sel = haveKeep ? min(s_contactsSel, s_contactsCount - 1) : 0;
    if (haveKeep) {
        for (int i = 0; i < s_contactsCount; i++) {
            if (memcmp(s_contacts[i].prefix, keep, 6) == 0) {
                sel = i;
                break;
            }
        }
    }
    s_contactsSel = sel > 0 ? sel : 0;
}

static const ContactRow *selectedContactRow() {
    if (s_contactsSel < 0 || s_contactsSel >= s_contactsCount || !s_contacts) return nullptr;
    return &s_contacts[s_contactsSel];
}

static void paintContactRow(lv_obj_t *row, bool sel) {
    if (!row) return;
    lv_obj_set_style_border_width(row, sel ? 2 : 1, 0);
    lv_obj_set_style_border_color(row, sel ? lv_color_hex(0x90B4FF) : lv_color_hex(0x2B4D8C), 0);
    lv_obj_set_style_bg_color(row, sel ? lv_color_hex(0x2A4E8F) : lv_color_hex(0x123266), 0);
    lv_obj_set_style_bg_opa(row, sel ? LV_OPA_70 : LV_OPA_40, 0);
}

// Every key that does something to this contact, as handleNodesKey() takes them.
// Enter opens the same actions as a menu.
static void refreshContactKeys(const ContactRow *r) {
    if (!lvObjValid(s_contactKeys)) return;
    if (!r) {
        lv_label_set_text(s_contactKeys, "");
        return;
    }
    const bool server = r->type == MC_TYPE_REPEATER || r->type == MC_TYPE_ROOM;
    char back[24];
    snprintf(back, sizeof(back), TR("%s=Back"), modalCloseKeyLabel());
    char text[256];
    snprintf(text, sizeof(text), "%s%s%s  %s  %s  %s  %s  %s  %s  %s",
             server ? TR("I=Log in") : "", server ? "  " : "",
             r->type == MC_TYPE_REPEATER ? TR("D=Commands")
             : r->type == MC_TYPE_ROOM   ? TR("D=Posts")
                                         : TR("D=Message"),
             TR("P=Path"), TR("R=Reset path"),
             TR("F=Fav"),
             TR("L=Locate"), TR("T=Telemetry"), TR("X=Delete"), back);
    lv_label_set_text(s_contactKeys, text);
}

static lv_obj_t *buildContactKeys(lv_obj_t *parent) {
    s_contactKeys = lv_label_create(parent);
    lv_obj_set_width(s_contactKeys, lv_pct(100));
    lv_obj_set_style_text_font(s_contactKeys, HAS_TOUCH ? &lv_font_montserrat_10 : &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_contactKeys, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(s_contactKeys, LV_LABEL_LONG_WRAP);
    return s_contactKeys;
}

static void refreshContactsDetail() {
    if (!lvObjValid(s_contactsDetail)) return;
    const ContactRow *r = selectedContactRow();
    // The info screen is about one contact; if the list moved off it (deleted
    // or pushed out), the screen goes rather than show another one.
    if (s_contactInfoModal && (!r || memcmp(r->prefix, s_contactInfoPrefix, 6) != 0)) {
        closeContactInfo();
        return;
    }
    refreshContactKeys(r);
    if (!r) {
        lv_label_set_text(s_contactsDetail,
                          TR("No contacts yet.\n\nNodes appear here when they advert. "
                             "Send your own from Channel Actions (A) in the chat."));
        return;
    }
    char key[16], age[12], route[16];
    contactPrefixHex(r->prefix, key, sizeof(key));
    mcFormatAge(the_mesh.rtcNow(), r->lastmod, age, sizeof(age));
    mcFormatRoute(r->pathLen, route, sizeof(route));
    char pos[48] = "";
    if (mapPosE6Valid(r->latE6, r->lonE6)) {
        snprintf(pos, sizeof(pos), "\n%s: %.5f, %.5f", TR("Position"),
                 mapE6ToDeg(r->latE6), mapE6ToDeg(r->lonE6));
    }
    char text[256];
    // The info screen has the name in its header already.
    char name[40] = "";
    if (!s_contactInfoModal) snprintf(name, sizeof(name), "%s\n", r->name[0] ? r->name : "?");
    snprintf(text, sizeof(text), "%s%s: %s\n%s: %s\n%s: %s\n%s: %s%s%s%s",
             name,
             TR("Type"), TR(mcContactTypeName(r->type)),
             TR("Key"), key,
             TR("Heard"), age,
             TR("Route"), route,
             pos,
             (r->flags & 0x01) ? "\n" : "", (r->flags & 0x01) ? TR("Favourite") : "");
    setLabelTextEmojiSafe(s_contactsDetail, text);
}

static void onContactRowPressed(lv_event_t *e);

// Rebuilds the window of rows around the selection.
static void buildContactRows() {
    if (!lvObjValid(s_contactsList)) return;
    lv_obj_clean(s_contactsList);
    memset(s_contactsRows, 0, sizeof(s_contactsRows));

    if (s_contactsSel < s_contactsFirst || s_contactsSel >= s_contactsFirst + kContactsWindow) {
        s_contactsFirst = s_contactsSel - kContactsWindow / 2;
    }
    if (s_contactsFirst > s_contactsCount - kContactsWindow) {
        s_contactsFirst = s_contactsCount - kContactsWindow;
    }
    if (s_contactsFirst < 0) s_contactsFirst = 0;

    const uint32_t now = the_mesh.rtcNow();
    const lv_font_t *nameFont = emojiFont(&lv_font_montserrat_12);
    for (int w = 0; w < kContactsWindow; w++) {
        const int i = s_contactsFirst + w;
        if (i >= s_contactsCount) break;
        const ContactRow &r = s_contacts[i];

        lv_obj_t *row = lv_btn_create(s_contactsList);
        s_contactsRows[w] = row;
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, 22);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_left(row, 3, 0);
        lv_obj_set_style_pad_right(row, 3, 0);
        lv_obj_set_style_pad_top(row, 1, 0);
        lv_obj_set_style_pad_bottom(row, 1, 0);
        lv_obj_set_style_pad_column(row, 4, 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_event_cb(row, onContactRowPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        paintContactRow(row, i == s_contactsSel);

        lv_obj_t *icon = lv_label_create(row);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(icon, lv_color_hex(0xA7C7FF), 0);
        lv_label_set_text(icon, contactTypeIcon(r.type));

        lv_obj_t *name = lv_label_create(row);
        lv_obj_set_flex_grow(name, 1);
        lv_obj_set_style_text_font(name, nameFont, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(0xE8F1FF), 0);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        char nameText[40];
        snprintf(nameText, sizeof(nameText), "%s%s", (r.flags & 0x01) ? "* " : "",
                 r.name[0] ? r.name : "?");
        setLabelTextEmojiSafe(name, nameText);

        char age[12], route[16], meta[32];
        mcFormatAge(now, r.lastmod, age, sizeof(age));
        mcFormatRoute(r.pathLen, route, sizeof(route));
        snprintf(meta, sizeof(meta), "%s  %s", route, age);
        lv_obj_t *metaLbl = lv_label_create(row);
        lv_obj_set_style_text_font(metaLbl, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(metaLbl, lv_color_hex(0xA7C7FF), 0);
        lv_label_set_text(metaLbl, meta);
    }

    if (s_contactsCount == 0) {
        lv_obj_t *empty = lv_label_create(s_contactsList);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_text(empty, TR("No contacts"));
    }
    lv_obj_update_layout(s_contactsList);
    const int w = s_contactsSel - s_contactsFirst;
    if (w >= 0 && w < kContactsWindow && s_contactsRows[w]) {
        lv_obj_scroll_to_view(s_contactsRows[w], LV_ANIM_OFF);
    }
}

static void refreshContactsTitle() {
    if (!lvObjValid(s_contactsTitle)) return;
    char title[32];
    snprintf(title, sizeof(title), "%s (%d)", TR("Contacts"), s_contactsCount);
    screenHeaderSetTitle(s_contactsTitle, title);
}

static void refreshNodesModal(bool force) {
    if (!s_nodesModal) return;
    if (!lvObjAlive(s_nodesModal)) {
        closeNodesModal();
        return;
    }
    if (!force && !s_contactsDirty) return;
    s_contactsDirty = false;
    contactsSnapshot();
    refreshContactsTitle();
    buildContactRows();
    refreshContactsDetail();
}

// Moves the cursor; rebuilds only when it leaves the built window.
static void contactsSelect(int next) {
    if (s_contactsCount <= 0) return;
    if (next < 0) next = 0;
    if (next >= s_contactsCount) next = s_contactsCount - 1;
    if (next == s_contactsSel) return;
    const int oldW = s_contactsSel - s_contactsFirst;
    s_contactsSel = next;
    const int w = next - s_contactsFirst;
    if (w < 0 || w >= kContactsWindow || !s_contactsRows[w]) {
        buildContactRows();
    } else {
        if (oldW >= 0 && oldW < kContactsWindow) paintContactRow(s_contactsRows[oldW], false);
        paintContactRow(s_contactsRows[w], true);
        lv_obj_scroll_to_view(s_contactsRows[w], LV_ANIM_OFF);
    }
    refreshContactsDetail();
}

// ── Actions ──────────────────────────────────────────────────────────────────
enum : int {
    CONTACT_ACTION_DM = 0,
    CONTACT_ACTION_PATH,
    CONTACT_ACTION_RESET,
    CONTACT_ACTION_FAV,
    CONTACT_ACTION_LOCATE,
    CONTACT_ACTION_DELETE,
    CONTACT_ACTION_LOGIN,   // repeaters and room servers only
    CONTACT_ACTION_TELEM,
    CONTACT_ACTION_COUNT
};
// What each row of the open action menu does; the menu differs by type.
static int s_contactActionMap[CONTACT_ACTION_COUNT];

static void contactShowPath(const uint8_t prefix[6]) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(prefix, ci)) return;
    char route[16];
    char path[MAX_PATH_SIZE * 3 + 8];
    mcFormatRoute(ci.out_path_len, route, sizeof(route));
    mcFormatPath(ci.out_path, ci.out_path_len, path, sizeof(path));
    char text[sizeof(path) + 96];
    if (mcPathHops(ci.out_path_len) > 0) {
        snprintf(text, sizeof(text), "%s: %s\n\n%s", ci.name, route, path);
    } else if (mcPathHops(ci.out_path_len) == 0) {
        snprintf(text, sizeof(text), "%s: %s\n\n%s", ci.name, route,
                 TR("In direct radio range, no repeaters between."));
    } else {
        snprintf(text, sizeof(text), "%s: %s\n\n%s", ci.name, route,
                 TR("No path known. Messages flood until one is learned."));
    }
    openCfgActionMessageModal(text, TR("Path"));
}

static void onContactDeleteConfirm(int idx) {
    if (idx != 1) return;
    if (!the_mesh.deleteContact(s_contactActionPrefix)) {
        openCfgActionMessageModal(TR("Contact could not be deleted."), TR("Delete"));
    } else {
        closeContactInfo();
    }
    s_contactsDirty = true;
    refreshNodesModal(true);
}

// Contact flags bits 1..3 are the telemetry this contact may ask us for (base,
// location, environment), as the stock companion keeps them.
static const uint8_t kContactTelemBits[] = {MC_TELEM_PERM_BASE << 1, MC_TELEM_PERM_LOC << 1,
                                            MC_TELEM_PERM_ENV << 1};
static void openContactTelemMenu(int sel = 0);

static void onContactTelemPicked(int idx) {
    if (idx < 0 || idx >= 3) return;
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(s_contactActionPrefix, ci)) return;
    if (the_mesh.setContactFlags(s_contactActionPrefix, ci.flags ^ kContactTelemBits[idx])) {
        s_contactsDirty = true;
        openContactTelemMenu(idx);   // stays open for more toggles
    }
}

static void openContactTelemMenu(int sel) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(s_contactActionPrefix, ci)) return;
    static const char *kNames[] = {TR_NOOP("Battery"), TR_NOOP("Location"), TR_NOOP("Environment")};
    static char text[3][40];
    static const char *labels[3];
    for (int i = 0; i < 3; i++) {
        snprintf(text[i], sizeof text[i], "[%c] %s", (ci.flags & kContactTelemBits[i]) ? 'x' : ' ',
                 TR(kNames[i]));
        labels[i] = text[i];
    }
    static char title[64];
    snprintf(title, sizeof title, "%s\n%s", TR("Telemetry they may request"), ci.name);
    openPickMenu(title, labels, 3, "ble", onContactTelemPicked, sel);
}

static void contactRunAction(int action) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(s_contactActionPrefix, ci)) return;
    switch (action) {
        case CONTACT_ACTION_DM:
            if (ci.type == MC_TYPE_REPEATER) openSrvAdmin(s_contactActionPrefix);
            else                             openDmChatFor(s_contactActionPrefix);
            break;
        case CONTACT_ACTION_PATH:
            contactShowPath(s_contactActionPrefix);
            break;
        case CONTACT_ACTION_RESET:
            if (the_mesh.resetPath(s_contactActionPrefix)) {
                openCfgActionMessageModal(TR("Path reset. The next message floods and learns a new one."),
                                          TR("Reset path"));
            }
            s_contactsDirty = true;
            break;
        case CONTACT_ACTION_FAV:
            the_mesh.setFavourite(s_contactActionPrefix, !(ci.flags & 0x01));
            s_contactsDirty = true;
            refreshNodesModal(true);
            break;
        case CONTACT_ACTION_LOCATE:
            if (!openNodeLocateModal(s_contactActionPrefix)) {
                openCfgActionMessageModal(TR("No position in this contact's adverts."),
                                          TR("Locate"));
            }
            break;
        case CONTACT_ACTION_LOGIN:
            openServerLogin(s_contactActionPrefix);
            break;
        case CONTACT_ACTION_TELEM:
            openContactTelemMenu();
            break;
        case CONTACT_ACTION_DELETE: {
            static char title[64];
            snprintf(title, sizeof(title), "%s\n%s", TR("Delete contact?"), ci.name);
            static const char *labels[2];
            labels[0] = TR("(N)o, keep");
            labels[1] = TR("(Y)es, delete");
            openPickMenu(title, labels, 2, "ny", onContactDeleteConfirm, 0);
            break;
        }
        default:
            break;
    }
}

static void onContactActionPicked(int idx) {
    if (idx >= 0 && idx < CONTACT_ACTION_COUNT) contactRunAction(s_contactActionMap[idx]);
}

static void openContactActions() {
    const ContactRow *r = selectedContactRow();
    if (!r) return;
    memcpy(s_contactActionPrefix, r->prefix, 6);
    static char title[48];
    snprintf(title, sizeof(title), "%s", r->name[0] ? r->name : "?");
    static const char *labels[CONTACT_ACTION_COUNT];
    static char keys[CONTACT_ACTION_COUNT + 1];
    int n = 0;
    auto add = [&](int action, const char *label, char key) {
        s_contactActionMap[n] = action;
        labels[n] = label;
        keys[n++] = key;
    };
    const bool server = r->type == MC_TYPE_REPEATER || r->type == MC_TYPE_ROOM;
    if (server) add(CONTACT_ACTION_LOGIN, TR("Log (i)n"), 'i');
    add(CONTACT_ACTION_DM, r->type == MC_TYPE_REPEATER ? TR("(D) Command line")
                       : r->type == MC_TYPE_ROOM       ? TR("(D) Room posts")
                                                       : TR("(D)irect message"), 'd');
    add(CONTACT_ACTION_PATH, TR("Show (p)ath"), 'p');
    add(CONTACT_ACTION_RESET, TR("(R)eset path"), 'r');
    add(CONTACT_ACTION_FAV, (r->flags & 0x01) ? TR("Un(f)avourite") : TR("(F)avourite"), 'f');
    add(CONTACT_ACTION_LOCATE, TR("(L)ocate"), 'l');
    add(CONTACT_ACTION_TELEM, TR("(T)elemetry sharing"), 't');
    add(CONTACT_ACTION_DELETE, TR("(X) Delete"), 'x');
    keys[n] = '\0';
    openPickMenu(title, labels, n, keys, onContactActionPicked);
}

// ── Contact info (narrow displays) ───────────────────────────────────────────
static void closeContactInfo() {
    if (!s_contactInfoModal) return;
    lvObjDeleteSafe(s_contactInfoModal);
    s_contactInfoModal = nullptr;
    s_contactInfoBody = nullptr;
    s_contactKeys = nullptr;
    s_contactsDetail = nullptr;
}

#if HAS_TOUCH
static void onContactInfoActionsPressed(lv_event_t *) { openContactActions(); }
static void onContactInfoBackPressed(lv_event_t *) { closeContactInfo(); }
#endif

static lv_obj_t *contactsButton(lv_obj_t *parent, const char *text, lv_event_cb_t cb) {
    lv_obj_t *b = lv_btn_create(parent);
    lv_obj_set_height(b, 24);
    lv_obj_set_style_radius(b, 4, 0);
    lv_obj_set_style_pad_hor(b, 8, 0);
    lv_obj_set_style_pad_ver(b, 1, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    paintContactRow(b, false);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xE8F1FF), 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

// The selected contact on a screen of its own, with the Actions menu a button
// away. On a wide display the right pane already is this, so it does nothing.
static void openContactInfo() {
    const ContactRow *r = selectedContactRow();
    if (!r || !s_nodesModal || s_contactsWide || !s_rootScreen) return;
    if (s_contactInfoModal) closeContactInfo();
    memcpy(s_contactInfoPrefix, r->prefix, 6);

    lv_obj_t *m = lv_obj_create(s_rootScreen);
    s_contactInfoModal = m;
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

    char title[48];
    snprintf(title, sizeof(title), "%s %s", contactTypeIcon(r->type), r->name[0] ? r->name : "?");
    buildScreenHeader(m, title);

    s_contactInfoBody = lv_obj_create(m);
    lv_obj_set_width(s_contactInfoBody, lv_pct(100));
    lv_obj_set_flex_grow(s_contactInfoBody, 1);
    setupVScroll(s_contactInfoBody);
    lv_obj_set_style_bg_opa(s_contactInfoBody, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_contactInfoBody, 0, 0);
    lv_obj_set_style_pad_all(s_contactInfoBody, 2, 0);
    s_contactsDetail = lv_label_create(s_contactInfoBody);
    lv_obj_set_width(s_contactsDetail, lv_pct(100));
    lv_obj_set_style_text_font(s_contactsDetail, emojiFont(&lv_font_montserrat_12), 0);
    lv_obj_set_style_text_color(s_contactsDetail, lv_color_hex(0xD9E8FF), 0);
    lv_label_set_long_mode(s_contactsDetail, LV_LABEL_LONG_WRAP);

#if HAS_TOUCH
    lv_obj_t *btns = lv_obj_create(m);
    lv_obj_remove_style_all(btns);
    lv_obj_set_size(btns, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(btns, 6, 0);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_clear_flag(btns, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *act = contactsButton(btns, TR("Actions"), onContactInfoActionsPressed);
    lv_obj_set_flex_grow(act, 1);
    contactsButton(btns, TR("Back"), onContactInfoBackPressed);
#endif

#if !UI_TOUCH_ONLY_PROFILE
    buildContactKeys(m);
#endif
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(m, HELTEC_NAV_NODES);
#endif
    refreshContactsDetail();
}

static void onContactRowPressed(lv_event_t *e) {
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!s_contactsWide) {
        contactsSelect(idx);
        openContactInfo();
    } else if (idx == s_contactsSel) {
        openContactActions();
    } else {
        contactsSelect(idx);
    }
}

static void onContactsServersPressed(lv_event_t *) { openServersModal(); }
#if HAS_TOUCH
static void onContactsActionsPressed(lv_event_t *) { openContactActions(); }
#endif

// ── Screen ───────────────────────────────────────────────────────────────────
static void closeNodesModal() {
    if (s_pickMenuModal) closePickMenu();
    // The screens opened over Contacts go with it.
    closeContactInfo();
    closeSrvAdmin();
    closeLiveModal();
    closeServersModal();
    // The map is opened from here and goes with it, so every path that
    // leaves Contacts (nav bar, Home, close) takes it down too.
    if (s_nodeLocateModal) closeNodeLocateModal();
    lvObjDeleteSafe(s_nodesModal);
    s_nodesModal = nullptr;
    s_contactsTitle = nullptr;
    s_contactsList = nullptr;
    s_contactKeys = nullptr;
    s_contactsDetail = nullptr;
    memset(s_contactsRows, 0, sizeof(s_contactsRows));
    if (s_contacts) {
        heap_caps_free(s_contacts);
        s_contacts = nullptr;
    }
    s_contactsCount = 0;
}

static void openNodesModal() {
    if (s_nodesModal && !lvObjAlive(s_nodesModal)) closeNodesModal();
    if (!s_rootScreen || s_nodesModal) return;
    if (s_composeModal) closeComposePrompt();
    // Opened from Contacts now; left over from before, they would sit under it.
    closeSrvAdmin();
    closeLiveModal();
    closeServersModal();
    if (s_pickMenuModal) closePickMenu();
    closeChannelActionsModal();
    closeHomeDashboard();

    s_contacts = (ContactRow *)heap_caps_malloc(sizeof(ContactRow) * kContactsMax,
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_contacts) {
        s_contacts = (ContactRow *)heap_caps_malloc(sizeof(ContactRow) * kContactsMax,
                                                    MALLOC_CAP_8BIT);
    }
    if (!s_contacts) return;
    s_contactsCount = 0;
    s_contactsSel = 0;
    s_contactsFirst = 0;

    const int modalW = lv_disp_get_hor_res(NULL);
    const int modalH = lv_disp_get_ver_res(NULL);
    s_contactsWide = navContentW() >= kContactsWideMin;
    const int contentW = navContentW() - 8;
    const int leftW = s_contactsWide ? (contentW * 52) / 100 : contentW;
    const int rightW = contentW - leftW - 7;

    s_nodesModal = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_nodesModal, modalW, modalH);
    lv_obj_align(s_nodesModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_nodesModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_nodesModal, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(s_nodesModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_nodesModal, 0, 0);
    lv_obj_set_style_radius(s_nodesModal, 0, 0);
    lv_obj_set_style_pad_all(s_nodesModal, 4, 0);
    lv_obj_set_style_pad_row(s_nodesModal, 4, 0);
    lv_obj_set_flex_flow(s_nodesModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_nodesModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    s_contactsTitle = buildScreenHeader(s_nodesModal, TR("Contacts"));

#if UI_TOUCH_ONLY_PROFILE
    // S, M and G as buttons: there are no keys to press.
    {
        lv_obj_t *row = buildSecondaryHeader(s_nodesModal);
        char srvText[48];
        snprintf(srvText, sizeof(srvText), "%s %s", LV_SYMBOL_SHUFFLE, TR("Repeaters & rooms"));
        secondaryHeaderBtn(row, srvText, onContactsServersPressed);
        secondaryHeaderBtn(row, TR("Map"), [](lv_event_t *) { openNodesMapModal(); });
        secondaryHeaderBtn(row, TR("GPS"), [](lv_event_t *) { openLocationMenu(); });
    }
#else
    char srvText[48];
    snprintf(srvText, sizeof(srvText), "%s  %s", LV_SYMBOL_SHUFFLE, TR("Repeaters & rooms (S)"));
    lv_obj_t *srvBtn = contactsButton(s_nodesModal, srvText, onContactsServersPressed);
    lv_obj_set_width(srvBtn, lv_pct(100));
    lv_obj_set_height(srvBtn, 22);
    if (lv_obj_t *l = lv_obj_get_child(srvBtn, 0)) lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
#endif

    lv_obj_t *content = lv_obj_create(s_nodesModal);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_pad_column(content, 3, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_ROW);

    s_contactsList = lv_obj_create(content);
    lv_obj_set_size(s_contactsList, leftW, lv_pct(100));
    setupVScroll(s_contactsList);
    lv_obj_set_scrollbar_mode(s_contactsList, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_opa(s_contactsList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_contactsList, 0, 0);
    lv_obj_set_style_pad_all(s_contactsList, 0, 0);
    lv_obj_set_style_pad_right(s_contactsList, kListPadRight, 0);
    lv_obj_set_style_pad_row(s_contactsList, 2, 0);
    lv_obj_set_style_width(s_contactsList, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_contactsList, lv_color_hex(0x8FB5E6), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_contactsList, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_flex_flow(s_contactsList, LV_FLEX_FLOW_COLUMN);

    if (s_contactsWide) {
    // A single rule between the panes, as on the DM screen.
    lv_obj_t *rule = lv_obj_create(content);
    lv_obj_remove_style_all(rule);
    lv_obj_set_size(rule, 1, lv_pct(100));
    lv_obj_set_style_bg_color(rule, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
    uiInkFill(rule);

    lv_obj_t *right = lv_obj_create(content);
    lv_obj_set_size(right, rightW, lv_pct(100));
    setupVScroll(right);
    lv_obj_set_style_bg_opa(right, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(right, 0, 0);
    lv_obj_set_style_pad_all(right, 2, 0);
    lv_obj_set_style_pad_row(right, 6, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    s_contactsDetail = lv_label_create(right);
    lv_obj_set_width(s_contactsDetail, lv_pct(100));
    lv_obj_set_style_text_font(s_contactsDetail, emojiFont(&lv_font_montserrat_12), 0);
    lv_obj_set_style_text_color(s_contactsDetail, lv_color_hex(0xD9E8FF), 0);
    lv_label_set_long_mode(s_contactsDetail, LV_LABEL_LONG_WRAP);
#if HAS_TOUCH
    contactsButton(right, TR("Actions"), onContactsActionsPressed);
#endif
#if !UI_TOUCH_ONLY_PROFILE
    buildContactKeys(right);
#endif
    }

#if !UI_TOUCH_ONLY_PROFILE
    lv_obj_t *hint = lv_label_create(s_nodesModal);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_DOT);
    lv_label_set_text_fmt(hint,
                          s_contactsWide ? TR("Enter=Actions  S=Repeaters  M=Map  G=GPS  %s=Back")
                                         : TR("Enter=Open  S=Repeaters  M=Map  G=GPS  %s=Back"),
                          modalCloseKeyLabel());
#endif
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(s_nodesModal, HELTEC_NAV_NODES);
#endif

    s_contactsDirty = true;
    refreshNodesModal(true);
}

// Keys while Contacts is up (under any menu it opened). True when taken.
static bool handleNodesKey(int k) {
    if (!s_nodesModal) return false;
    // The server list and Live sit over Contacts and take the keys.
    if (s_serversModal || s_liveModal) return false;
    const ContactRow *r = selectedContactRow();
    const bool info = s_contactInfoModal != nullptr;
    if (isModalCloseKey(k)) {
        if (info) closeContactInfo();
        else closeNodesModal();
    } else if (info && (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN || k == KEY_PREV_CHAN ||
                        k == KEY_NEXT_CHAN || k == KEY_PAGE_UP || k == KEY_PAGE_DN)) {
        const bool up = k == KEY_SCROLL_UP || k == KEY_PREV_CHAN || k == KEY_PAGE_UP;
        if (lvObjValid(s_contactInfoBody)) {
            lv_obj_scroll_by_bounded(s_contactInfoBody, 0, up ? 40 : -40, LV_ANIM_OFF);
        }
    } else if (k == KEY_SCROLL_UP) {
        contactsSelect(s_contactsSel - 1);
    } else if (k == KEY_SCROLL_DN) {
        contactsSelect(s_contactsSel + 1);
    } else if (k == KEY_PREV_CHAN || k == KEY_PAGE_UP) {
        contactsSelect(s_contactsSel - kContactsPage);
    } else if (k == KEY_NEXT_CHAN || k == KEY_PAGE_DN) {
        contactsSelect(s_contactsSel + kContactsPage);
    } else if (k == KEY_ENTER || k == KEY_ROLLER) {
        if (info || s_contactsWide) openContactActions();
        else openContactInfo();
    } else if (k == 'h' || k == 'H') {
        closeNodesModal();
        openHomeDashboard();
    } else if (!info && (k == 'm' || k == 'M')) {
        openNodesMapModal();
    } else if (!info && (k == 'g' || k == 'G')) {
        openLocationMenu();
    } else if (!info && (k == 's' || k == 'S')) {
        openServersModal();
    } else if (r) {
        memcpy(s_contactActionPrefix, r->prefix, 6);
        switch (k) {
            case 'd': case 'D': case ' ': contactRunAction(CONTACT_ACTION_DM); break;
            case 'p': case 'P': contactRunAction(CONTACT_ACTION_PATH); break;
            case 'r': case 'R': contactRunAction(CONTACT_ACTION_RESET); break;
            case 'f': case 'F': contactRunAction(CONTACT_ACTION_FAV); break;
            case 'l': case 'L': contactRunAction(CONTACT_ACTION_LOCATE); break;
            case 't': case 'T': contactRunAction(CONTACT_ACTION_TELEM); break;
            case 'x': case 'X': contactRunAction(CONTACT_ACTION_DELETE); break;
            case 'i': case 'I':
                if (r->type == MC_TYPE_REPEATER || r->type == MC_TYPE_ROOM) {
                    contactRunAction(CONTACT_ACTION_LOGIN);
                }
                break;
            default: break;
        }
    }
    return true;
}
