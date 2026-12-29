// SPDX-License-Identifier: GPL-3.0-or-later
// Part of main_lvgl.cpp: direct-message conversations as tabs of the chat
// screen, and what the mesh's contact and DM events do to the UI.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.
//
// Each conversation is a button in the channel list, after the channels and
// newest first, and opens in the chat view like a channel. A thread is keyed
// by the contact's 6-byte key prefix (McMesh::dmKey()). A repeater's thread is
// a terminal, not a conversation: it has its own screen (openSrvAdmin()).

static void createChatTabButton(int i);
static void fitChannelDropdownToButtonContent();

static bool s_dmDirty = true;
// A conversation opened before it has a message, listed all the same.
static uint8_t s_dmOpened[6] = {0};
static bool s_dmHasOpened = false;
// The repeater threads, whose unread replies are not direct messages.
static McThreadKey s_dmTerminals[McStore::kMaxThreads];
static int s_dmTerminalCount = 0;

static int mcDmUnreadCount() {
    int n = the_mesh.dmUnreadTotal();
    for (int i = 0; i < s_dmTerminalCount && n > 0; i++) n -= the_mesh.unread(s_dmTerminals[i]);
    return n > 0 ? n : 0;
}

// Whether a thread is a repeater's. One that is no longer a contact is known by
// the commands in it, which unlike a message never wait for an ACK.
static bool dmIsTerminal(const McThreadKey &key) {
    ContactInfo ci;
    if (the_mesh.contactByPrefix(key.pub_prefix, ci)) return ci.type == MC_TYPE_REPEATER;
    ChatMsg m;
    const int count = chatMsgCount(key);
    for (int i = 0; i < count; i++) {
        if (chatMsgAt(key, i, m) && m.outgoing && m.ack == McAck::None) return true;
    }
    return false;
}

static int dmTabOf(const uint8_t prefix[6]) {
    for (int i = 0; i < DM_TABS; i++) {
        if (s_dmTabs[i].used && memcmp(s_dmTabs[i].prefix, prefix, 6) == 0) return CHAN_DM_FIRST + i;
    }
    return -1;
}

// Brings the tabs in line with the stored threads: the newest DM_TABS of them,
// but always the one being read and any with something unread.
static void refreshDmTabs() {
    if (!s_dmDirty) {
        // Read on the phone or the web page, which send no event.
        for (int i = 0; i < s_dmTabCount; i++) {
            const int tab = s_dmTabOrder[i];
            if (s_channelNeedsAttention[tab]) mcNoteChannelActivity(tab);
        }
        return;
    }
    s_dmDirty = false;

    static McThreadKey keys[McStore::kMaxThreads];
    const int stored = the_mesh.dmThreads(keys, McStore::kMaxThreads);
    int n = 0;
    s_dmTerminalCount = 0;
    for (int i = 0; i < stored; i++) {
        if (dmIsTerminal(keys[i])) s_dmTerminals[s_dmTerminalCount++] = keys[i];
        else                       keys[n++] = keys[i];
    }

    ContactInfo ci;
    if (s_dmHasOpened) {
        for (int i = 0; i < n && s_dmHasOpened; i++) {
            if (memcmp(keys[i].pub_prefix, s_dmOpened, 6) == 0) s_dmHasOpened = false;   // it has a thread now
        }
        if (s_dmHasOpened && !the_mesh.contactByPrefix(s_dmOpened, ci)) s_dmHasOpened = false;
    }

    bool take[McStore::kMaxThreads] = {};
    int room = DM_TABS - (s_dmHasOpened ? 1 : 0);
    for (int pass = 0; pass < 3; pass++) {
        for (int i = 0; i < n && room > 0; i++) {
            if (take[i]) continue;
            const bool wanted = pass == 0   ? dmTabOf(keys[i].pub_prefix) == s_activeChannel
                                : pass == 1 ? the_mesh.unread(keys[i]) > 0
                                            : true;
            if (!wanted) continue;
            take[i] = true;
            room--;
        }
    }

    // What to list, in order; a new conversation goes where its first message
    // will put it.
    const uint8_t *want[DM_TABS];
    int wantN = 0;
    if (s_dmHasOpened) want[wantN++] = s_dmOpened;
    for (int i = 0; i < n; i++) {
        if (take[i]) want[wantN++] = keys[i].pub_prefix;
    }

    bool changed = wantN != s_dmTabCount;
    for (int t = 0; t < DM_TABS; t++) {
        if (!s_dmTabs[t].used) continue;
        bool keep = false;
        for (int i = 0; i < wantN && !keep; i++) keep = memcmp(want[i], s_dmTabs[t].prefix, 6) == 0;
        if (keep) continue;
        const int tab = CHAN_DM_FIRST + t;
        s_dmTabs[t].used = false;
        s_channelNeedsAttention[tab] = false;
        lvObjDeleteSafe(s_channelBtns[tab]);
        s_channelBtns[tab] = nullptr;
        s_channelLabels[tab] = nullptr;
        changed = true;
    }
    for (int i = 0; i < wantN; i++) {
        int tab = dmTabOf(want[i]);
        for (int t = 0; tab < 0 && t < DM_TABS; t++) {
            if (s_dmTabs[t].used) continue;
            s_dmTabs[t].used = true;
            memcpy(s_dmTabs[t].prefix, want[i], 6);
            s_dmTabs[t].name[0] = '\0';
            tab = CHAN_DM_FIRST + t;
        }
        // The contact's name, or its key in hex once it is no longer one.
        DmTab &dm = s_dmTabs[tab - CHAN_DM_FIRST];
        char name[sizeof(dm.name)];
        if (the_mesh.contactByPrefix(dm.prefix, ci)) {
            snprintf(name, sizeof(name), "%s", ci.name[0] ? ci.name : "?");
        } else {
            contactPrefixHex(dm.prefix, name, sizeof(name));
        }
        if (strcmp(name, dm.name) != 0) {
            snprintf(dm.name, sizeof(dm.name), "%s", name);
            changed = true;
        }
        if (s_dmTabOrder[i] != tab) changed = true;
        s_dmTabOrder[i] = tab;
    }
    s_dmTabCount = wantN;
    for (int i = 0; i < wantN; i++) mcNoteChannelActivity(s_dmTabOrder[i]);
    if (!changed) return;

    for (int i = 0; i < wantN && s_channelList; i++) {
        const int tab = s_dmTabOrder[i];
        if (!s_channelBtns[tab]) createChatTabButton(tab);
        lv_obj_move_foreground(s_channelBtns[tab]);   // to the end, so in this order
    }
    if (!isChatTab(s_activeChannel)) {
        // The conversation being read went, with its contact.
        if (isChatTab(firstChatTab())) {
            setActiveChannel(firstChatTab());
        } else {
            s_activeChannel = 0;
            refreshChatView(true);
        }
    }
    s_channelSelectorFixedBtnW = 0;   // measured again, for the new names
    refreshChannelSelectorLabel();
    applyChannelButtonTheme();
    refreshChannelGlow(true);
    fitChannelDropdownToButtonContent();
}

static bool prepareGlobalNavigation();

// One contact's conversation in the chat view, ready to read or write.
static void openDmChatFor(const uint8_t prefix[6]) {
    memcpy(s_dmOpened, prefix, 6);
    s_dmHasOpened = true;
    s_dmDirty = true;
    refreshDmTabs();
    const int tab = dmTabOf(prefix);
    if (tab < 0) return;
    prepareGlobalNavigation();
    setActiveChannel(tab);
}

// ── Mesh events ──────────────────────────────────────────────────────────────
// Contact and DM events mark the tabs and Contacts stale; the UI tick redraws.
static void mcHandleContactEvent(const McEvent &ev) {
    switch (ev.type) {
        case McEvt::MsgAdded:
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

// From the UI tick: redraw whichever of these screens is up, if stale.
static void refreshContactScreens() {
    if (s_nodesModal) refreshNodesModal(false);
    refreshServerScreens();
    toolsSampleTick();
    refreshToolsScreens();
}
