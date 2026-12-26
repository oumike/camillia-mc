// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: global navigation shortcuts.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// Boards with a global-navigation gesture: the M9's dedicated buttons, and the
// Alt+letter chords on every keyboard that exposes Alt as a modifier of its own
// (see altNavShortcut() in keyboard.cpp). Boards outside this set have no way to
// raise one, so the whole mechanism compiles out.
#define HAS_GLOBAL_NAV_SHORTCUTS 1

#if HAS_GLOBAL_NAV_SHORTCUTS
static bool prepareGlobalNavigation() {
    // Closed here rather than in each shortcut: every one of them is going
    // somewhere else, and a dashboard left behind would sit under the screen
    // they opened and reappear when it closed.
    closeHomeDashboard();
#if HAS_CHANNEL_PANEL_LOCK
    if (s_channelColumnFocus) setChannelColumnFocus(false);
#endif
    closeSysStatsModal();
    mcScreensCloseAll();
    setChannelDropdownVisible(false);
    return true;
}
#endif

#if HAS_GLOBAL_NAV_SHORTCUTS
// ── Global navigation shortcuts ──────────────────────────────────────────────
// One destination each, reachable from anywhere: prepareGlobalNavigation()
// above tears down every modal, picker, filter and staged preview first, so
// these do not care what was on screen when the key arrived.
//
// Shared by the M9's dedicated buttons and the Alt+letter chords on the
// keyboard boards. Same destinations either way — a shortcut that behaved
// differently depending on which hardware raised it would be two features.
static void openNavDirectMessagesShortcut() {
    if (!prepareGlobalNavigation()) return;
    openDmModal();
}

static void openNavToolsShortcut() {
    if (!prepareGlobalNavigation()) return;
    closeDmModal();
    openToolsModal();
}

static void openNavNodesShortcut() {
    if (!prepareGlobalNavigation()) return;
    closeDmModal();
    openNodesModal();
}

static void openNavConfigShortcut() {
    if (!prepareGlobalNavigation()) return;
    closeDmModal();
    // prepareGlobalNavigation() closes Config on its way through, so this
    // reopens it clean. That also makes Alt+C from inside a Config sub-picker
    // a way back to the top of Config rather than a no-op.
    openCfgModal();
}

static void openNavHelpShortcut() {
    if (!prepareGlobalNavigation()) return;
    closeDmModal();
    // Same reopen-clean shape as Config above, and for the same reason:
    // prepareGlobalNavigation() closes Help on its way through, so the chord is
    // a way back to Help rather than a no-op when Help is already what is up.
    openLegendModal();
}

// Chat has one job — get back to the messages — and on the chat screen that job
// is already done. So there it does the next thing you wanted: opens the channel
// list, which on these boards is a dropdown that has to be asked for.
//
// Only the *deliberate* ways of asking get this. The M9's Messages button and a
// plain C on the chat screen do; the Alt+C/Sym+C chord does not, and gets the
// plain "close everything and go to chat" instead — see the note on
// openKeyboardHomeShortcut() for what binding the reflexive escape gesture to
// the expensive surface cost the Mesh Deck's keyboard.
//
// Asked before prepareGlobalNavigation() runs, because that closes everything
// this looks at. A dropdown that is already open counts as "not plain chat":
// Home closes it and stops there, so the gesture stays a way out of things
// rather than a toggle that can leave you where you started.
static bool homeShouldOpenChannelList() {
    // Anchored beside the chat already: nothing to open -- except on a locked
    // keyboard-only panel, where this asks for the column's cursor instead.
#if HAS_CHANNEL_PANEL_LOCK
    if (!channelListIsDropdown() && !channelColumnDocked()) return false;
#else
    if (!channelListIsDropdown()) return false;
#endif
    if (!chatScreenIsForeground()) return false;
    if (isChannelDropdownVisible()) return false;
    return true;
}

// The chat screen as a destination of its own, which it has to be once Home
// means the dashboard. Reached by the M9's Messages button, by C on a keyboard,
// and by the Alt+C/Sym+C chord.
//
// Two flags rather than one behaviour, because the callers genuinely differ:
//
//  - allowChannelList: whether a press that lands on chat when chat is already
//    there should go on to open the channel list. Deliberate presses yes, the
//    reflexive chord no (see homeShouldOpenChannelList above).
//  - resetChannel: the M9's button has always returned to the first channel,
//    and people have that in their fingers. The keyboard boards' equivalent has
//    always kept the channel you were reading. Neither should change now.
static void openNavChatShortcut(bool allowChannelList, bool resetChannel) {
    // Asked before prepareGlobalNavigation() runs, because that closes
    // everything the predicate looks at.
    const bool pickChannel = allowChannelList && homeShouldOpenChannelList();
    if (!prepareGlobalNavigation()) return;
    closeDmModal();
    if (pickChannel) {
#if HAS_CHANNEL_PANEL_LOCK
        if (channelColumnDocked()) {
            setChannelColumnFocus(true);
            return;
        }
#endif
        setChannelDropdownVisible(true);
        refreshChannelGlow(true);
        return;
    }
    if (resetChannel) setActiveChannel(0);
}

static void openNavHomeDashboardShortcut() {
    // prepareGlobalNavigation() closes the dashboard on its way through, so
    // Home pressed while already there rebuilds it rather than doing nothing.
    // That is the same "tear down whatever is up and go" contract every other
    // shortcut has, and it costs a dozen LVGL objects.
    if (!prepareGlobalNavigation()) return;
    closeDmModal();
    openHomeDashboard();
}

// Whether KEY_OPEN_CHAT arrives from a labelled button or from a modifier
// chord. The M9's controller resolves Alt itself and reports no chords at all,
// so on that board the code can only have come from the Messages button; on
// every other board it can only have come from Alt+C/Sym+C.
#if defined(DEVICE_M9)
static constexpr bool kNavChatKeyIsDeliberate = true;
#else
static constexpr bool kNavChatKeyIsDeliberate = false;
#endif


// Returns true when the key was a navigation shortcut and has been acted on.
static bool handleGlobalNavigationKey(char key) {
#if defined(DEVICE_M9)
    // The controller reports a held d-pad centre as KEY_SLEEP_SCREEN.
    if (key == KEY_SLEEP_SCREEN) {
        requestScreenOff("M9 d-pad centre hold");
        return true;
    }
#endif
    // Home is the dashboard on every board that has one; chat is its own
    // destination beside it. Outside the M9 block above because the boards
    // without hardware buttons reach both of these by chord.
    if (key == KEY_OPEN_HOME) {
        openNavHomeDashboardShortcut();
        return true;
    }
    if (key == KEY_OPEN_CHAT) {
        // The M9 raises this from the Messages button, a deliberate press that
        // has always reset to the first channel. Everywhere else it is the
        // Alt+C/Sym+C chord — the reflexive escape hatch, which keeps both the
        // channel you were on and the channel list closed.
        openNavChatShortcut(/*allowChannelList=*/kNavChatKeyIsDeliberate,
                            /*resetChannel=*/kNavChatKeyIsDeliberate);
        return true;
    }
    if (key == KEY_OPEN_CHAT_BTN) {
        // The P4's F2: a labelled key, so as deliberate as the M9's button and
        // pressed on chat it opens the channel list. It keeps the channel you
        // were on, as every keyboard board's chat shortcut always has.
        openNavChatShortcut(/*allowChannelList=*/true, /*resetChannel=*/false);
        return true;
    }
    if (key == KEY_OPEN_DMS) {
        openNavDirectMessagesShortcut();
        return true;
    }
    if (key == KEY_OPEN_TOOLS) {
        openNavToolsShortcut();
        return true;
    }
    if (key == KEY_OPEN_NODES) {
        openNavNodesShortcut();
        return true;
    }
    if (key == KEY_OPEN_CONFIG) {
        openNavConfigShortcut();
        return true;
    }
    if (key == KEY_OPEN_HELP) {
        openNavHelpShortcut();
        return true;
    }
    return false;
}
#endif  // HAS_GLOBAL_NAV_SHORTCUTS

// Alt+H is "close everything and get back to chat", and it deliberately does
// NOT open the channel list the way the M9's dedicated Home button does.
//
// It did briefly, for symmetry with that button. On the Mesh Deck that turned
// out to cost keystrokes: readKey() is called once per loop() pass, so the
// matrix scan interval is the loop period, and that is ~18 ms with the channel
// list closed against 50-166 ms with it open (see the note in readKey(),
// keyboard.cpp) — lv_timer_handler() renders and flushes over blocking SPI on
// the same thread, and the matrix is simply not scanned while it does. Making
// the escape-hatch gesture *open* the expensive surface meant a reflexive
// Alt+H left the board dropping keys, and these boards already have a one-key
// way to open the list: H on its own.
static void openKeyboardHomeShortcut() {
    // Home means the dashboard now, chord included. The reason the chord stayed
    // cheap still holds: the dashboard is a static surface that repaints only
    // when a chart's sequence moves, not a live-filtered list.
    openNavHomeDashboardShortcut();
}


