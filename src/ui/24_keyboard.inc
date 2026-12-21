// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: keyboard and navigation input handling.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

static void pumpKeyboardInput() {
    for (int i = 0; i < 8; i++) {
        // Prioritize keyboard keys (especially Enter) before trackball deltas
        // to avoid one-off selection shifts during activation.
        char k = KEY_NONE;
        bool fromVnc = false;
        if (!fromVnc) k = s_keyboard.readKey();
        bool fromTrackball = false;
        const char *src = fromVnc ? "vnc" : "key";
        if (k == KEY_NONE) {
            k = s_keyboard.readTrackball();
            src = "track";
            fromTrackball = true;
            // Swapped here, at the one point trackball scroll enters the
            // pipeline, rather than in the twenty downstream branches that read
            // KEY_SCROLL_UP/DN. Everything past this — chat, lists, the
            // dropdown, the sliders — sees a single consistent direction, and
            // j/k are untouched because they never come through this call.
            if (s_cfg.invertScroll) {
                if (k == KEY_SCROLL_UP)      k = KEY_SCROLL_DN;
                else if (k == KEY_SCROLL_DN) k = KEY_SCROLL_UP;
            }
        }
        if (k == KEY_NONE) {
            break;
        }

#if defined(DEVICE_TDECK) && HAS_TRACKBALL && (TBALL_CLICK >= 0)
        if (k == KEY_ROLLER && s_tdeckSuppressRollerClick) {
            continue;
        }
#endif

        if (s_lockScreenActive) {
            bool mayWake = fromVnc;
            if (fromTrackball) {
                // Match the dark-screen path below: motion is ignored and only
                // the wheel/trackball click is a deliberate wake gesture.
                mayWake = (k == KEY_ROLLER);
            } else if (!fromVnc) {
#if SCREEN_WAKE_FROM_KEYBOARD
                mayWake = true;
#else
                mayWake = false;
#endif
            }
            (void)tryExitLockScreenFromInput(millis(), mayWake);
            return;   // the wake gesture never also acts on the hidden UI
        }

        if (s_screenAsleep) {
            // Rolling the trackball should not wake the display.
            if (fromTrackball && k != KEY_ROLLER) {
                continue;
            }
#if !SCREEN_WAKE_FROM_KEYBOARD
            // Keyboard is not a wake gesture on this board (see
            // SCREEN_WAKE_FROM_KEYBOARD). Keys are still drained here so the
            // controller's buffer cannot back up while the screen is off; they
            // just don't wake it. KEY_ROLLER is the trackball click and arrives
            // via readTrackball(), so it is unaffected by this.
            if (!fromTrackball && !fromVnc) {
                continue;
            }
#endif
            if (!tryWakeScreenFromInput(millis())) {
                continue;
            }
            // The press that wakes the screen does nothing else — it is consumed
            // here. On the M9 this used to also run the global-navigation keys,
            // so a pocket press of Messages both woke the device and opened DMs,
            // which is the front half of the accident described above.
            return;
        }
        s_lastActivityMs = millis();



        // The Cardputer belongs on this list and was missing from it, which made
        // Alt+H a dead key on that board alone: altNavShortcut() raised
        // KEY_OPEN_HOME, nothing here caught it, and handleGlobalNavigationKey()
        // could not either -- its KEY_OPEN_HOME branch sits inside
        // #if HAS_HOME_DASHBOARD, and the Cardputer is the one board without a
        // dashboard. The !HAS_HOME_DASHBOARD half of openKeyboardHomeShortcut()
        // was written for exactly this board and had never been reachable.
        if (k == KEY_OPEN_HOME) {
            openKeyboardHomeShortcut();
            continue;
        }

        // Ahead of every modal's own key handling, which is what makes these
        // work from anywhere: a filter that swallows letters, a picker, or a
        // text field would otherwise consume the letter half of the chord. The
        // driver has already resolved Alt, so what arrives here is a
        // destination, never something that could be typed.
#if HAS_GLOBAL_NAV_SHORTCUTS
        if (handleGlobalNavigationKey(k)) continue;
#endif


        // Every modal that feeds keys into a textarea belongs here. Anything
        // left out has its j and k folded into KEY_SCROLL_UP/DN below and then
        // dropped by the printable-character branch, so those two letters
        // silently cannot be typed — which is exactly what happened to the WiFi
        // password and channel name/PSK fields.
        // No text field is reachable yet: compose, DMs and the settings
        // fields return with Tasks 6, 7 and 9, and add themselves here.
        const bool typingContext = false;
        // The glance carousel, on every board at once. KEY_PREV_CHAN and
        // KEY_NEXT_CHAN are what the T-Deck trackball's horizontal, the M9 and
        // Mesh Deck d-pads and the Cardputer's arrows already arrive as, so one
        // branch here is the whole non-touch story rather than four per-board
        // bindings.
        //
        // The vertical pair too, because the Pager has no horizontal control to
        // offer: its rotary wheel is the whole of its navigation and emits
        // KEY_SCROLL_UP/DN, and the block in keyboard.cpp that turns arrows into
        // KEY_PREV_CHAN/NEXT_CHAN is compiled out on that board
        // (`#if !defined(DEVICE_TLORA_PAGER_TFT)`). Free to take: nothing on
        // this surface scrolls, so the scroll keys had no other job here — and
        // until this existed the wheel was quietly scrolling the chat screen
        // still built underneath.
        //
        // j and k are matched as letters rather than left to remapJkUiKey()
        // below, which has not run yet at this point in the pipeline. Direction
        // follows this firmware's own convention, NOT vim's: j is up and so goes
        // back, k is down and so goes forward — the same way j/k fold onto
        // KEY_SCROLL_UP/DN everywhere else (see remapJkUiKey).
        //
        // Deliberately still ahead of the M9 fold below, which collapses
        // PREV/NEXT into KEY_SCROLL_UP/DN on any surface it does not consider
        // two-dimensional. The band is exactly that, and taking the keys here
        // leaves that list alone.
        //
        // Safe to take before the chat screen sees them: chat is not foreground
        // while the dashboard is up (see chatScreenIsForeground()), so the
        // channel these would otherwise switch is not one anyone is reading.
        //
        // Foreground, not merely alive. Only the chat screen underneath was
        // considered when this branch was written, and nothing accounted for a
        // full-screen view opened on *top* of a live dashboard — which is what
        // N and F do, since they reach their openers without passing through
        // prepareGlobalNavigation(). Guarded on existence alone, this took all
        // six navigation tokens away from Nodes and Config before either
        // handler could see one, and on the M9 those letters are the only route
        // in: neither screen has a button there, the board has no touch, and the
        // device boots onto the dashboard. Both screens simply would not scroll.
        if (homeDashboardIsForeground() && !typingContext) {
            // The cursor goes first: Up and Down put it on the weather or the
            // charts rather than turning the band, and Enter under it opens
            // what it is on instead of being the swallowed activation below.
            // See homeDashCursorKey().
            if (homeDashCursorKey(k)) continue;
            if (k == KEY_NEXT_CHAN || k == KEY_SCROLL_DN
                || k == 'k' || k == 'K') { homeDashCarouselGo(+1); continue; }
            if (k == KEY_PREV_CHAN || k == KEY_SCROLL_UP
                || k == 'j' || k == 'J') { homeDashCarouselGo(-1); continue; }
            // Activation does nothing here, and that is the whole behaviour.
            // The dashboard is a glance surface: no message is in front of you,
            // and the things on it that open -- the weather and the charts --
            // have already taken their Enter above, when the cursor was up.
            //
            // Swallowed rather than left to fall through, which is the bug.
            // Down in the chat fall-through these three drive the chat cursor
            // and the composer against the chat screen that is still built
            // underneath — so from the dashboard a press put a message box, or
            // Message Actions, over a conversation nobody was reading. Reported
            // on the M9, where the d-pad centre and Enter are the same byte on
            // the wire (0x0D) and the centre is the obvious thing to press; the
            // Pager's wheel click and Tab reach the same code the same way.
            //
            // This is Space's fix arriving through a different key — see the
            // Space branch in the chat fall-through, which says the same thing
            // at more length. Compose belongs to the chat screen.
            if (k == KEY_ENTER || k == KEY_ROLLER || k == KEY_TAB) continue;
        }

        bool navFromJk = false;
        // True only when the key really was j or k, for the few places that must
        // treat them differently from wheel/arrow input. navFromJk cannot be used
        // for this: the Cardputer parity rule below also raises it for the
        // physical arrows, and those must keep their own direction.
        bool jkDirectionInvert = false;


        char rawKey = k;


        navFromJk = (k == 'j' || k == 'J' || k == 'k' || k == 'K');
        jkDirectionInvert = navFromJk;
        // Enable vim-style j/k navigation for all keyboard-capable builds.
        k = remapJkUiKey(k, !typingContext);




        // ── Hidden system-stats easter egg ───────────────────────────────────
        // Five (I) presses in a row while the Config screen is up reveal a live
        // CPU/memory readout. Detected here, above the CFG/info dispatch, so it
        // works regardless of what (I) does per-build (focus info vs. popup).
        {
            const bool cfgContext = s_cfgModal
                                    || s_nodeInfoModal
                                    ;
            if (cfgContext && !s_sysStatsModal) {
                if (k == 'i' || k == 'I') {
                    uint32_t nowI = millis();
                    if ((uint32_t)(nowI - s_cfgInfoKeyLastMs) > 1500UL) {
                        s_cfgInfoKeyStreak = 0;
                    }
                    s_cfgInfoKeyLastMs = nowI;
                    if (++s_cfgInfoKeyStreak >= 5) {
                        s_cfgInfoKeyStreak = 0;
                        openSysStatsModal();
                        continue;
                    }
                } else {
                    s_cfgInfoKeyStreak = 0;
                }
            }
        }

        // The hidden stats screen is modal: any key dismisses it (after a brief
        // guard so the key-repeat from the 5th (I) doesn't close it instantly).

        if (s_sysStatsModal) {
            if ((uint32_t)(millis() - s_sysStatsOpenedMs) >= 300UL) {
                closeSysStatsModal();
            }
            continue;
        }

        // A Task 6-11 stand-in panel is up: it only closes.
        if (mcPendingAnyOpen()) {
            if (isModalCloseKey(k) || k == KEY_ENTER || k == KEY_ROLLER
                || k == 'h' || k == 'H') {
                mcPendingCloseAll();
            }
            continue;
        }

        // C is chat and F is config, matching the buttons; H is Home (the
        // dashboard). Compose, the chat cursor and the channel list return with
        // Task 6.
        if (k == 'l' || k == 'L') {
            openLiveToolsModal();
        } else if (k == 'a' || k == 'A') {
            openChannelActionsModal();
        } else if (k == 'd' || k == 'D') {
            openDmModal();
        } else if (k == 'c' || k == 'C') {
            openNavChatShortcut(/*allowChannelList=*/true, /*resetChannel=*/false);
        } else if (k == 'f' || k == 'F') {
            openCfgModal();
        } else if (k == 'n' || k == 'N') {
            openNodesModal();
        } else if (k == 'p' || k == 'P') {
            openLegendModal();
        } else if (k == 'h' || k == 'H') {
            openNavHomeDashboardShortcut();
        } else if ((k == ' ' || k == KEY_ENTER) && isChatTab(s_activeChannel)
                   && !homeDashboardIsForeground()) {
            openComposePrompt(0, nullptr);
        }
        (void)rawKey;
        (void)jkDirectionInvert;
    }
}
