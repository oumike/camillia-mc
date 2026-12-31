// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: keyboard and navigation input handling.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// The compose box's own keys: send, close, the emoji tray, delete, and plain
// characters typed into it.
static void handleComposeKey(char k) {
    switch (k) {
        case KEY_ENTER:
            sendComposeMessage();
            break;
        case KEY_ESCAPE:
            closeComposePrompt();
            break;
        case KEY_SYMBOL:
            openEmojiPicker(/*sendMode=*/false, /*symbolTray=*/true);
            break;
        case KEY_EMOJI_PICKER:
            // Insert mode: the glyph lands in the message being typed.
            if (!composeIsCommand()) openEmojiPicker(/*sendMode=*/false);
            break;
        case KEY_BACKSPACE:
        case KEY_BACKSPACE_HOLD:
            if (s_composeInput) {
                const char *cur = lv_textarea_get_text(s_composeInput);
                if (!cur || !cur[0]) {
                    closeComposePrompt();
                } else if (k == KEY_BACKSPACE) {
                    lv_textarea_delete_char(s_composeInput);
                }
            }
            break;
        case KEY_BACK_BTN:
            if (s_composeInput) {
                lv_textarea_set_text(s_composeInput, "");
                closeComposePrompt();
            }
            break;
        default:
            if (k >= 0x20 && k < 0x7F && s_composeInput) {
                char one[2] = {k, '\0'};
                lv_textarea_add_text(s_composeInput, one);
            }
            break;
    }
}

// Channel settings, innermost first: text entry sits on top of the editor,
// which sits on top of the slot picker. True when one of them took the key.
static bool handleChanCfgKey(char k) {
    if (s_chanTextModal) {
        if (k == KEY_ENTER) {
            commitChanTextModal();
        } else if (isBackspaceKey(k)) {
            if (s_chanTextInput && k == KEY_BACKSPACE) {
                const char *cur = lv_textarea_get_text(s_chanTextInput);
                // Backspace on an empty field backs out; a cleared field is
                // committed with Enter.
                if (!cur || !cur[0]) closeChanTextModal();
                else                 lv_textarea_delete_char(s_chanTextInput);
            } else {
                closeChanTextModal();
            }
        } else if (isModalCloseKey(k)) {
            closeChanTextModal();
        } else if (k == KEY_PREV_CHAN && s_chanTextInput) {
            lv_textarea_cursor_left(s_chanTextInput);
        } else if (k == KEY_NEXT_CHAN && s_chanTextInput) {
            lv_textarea_cursor_right(s_chanTextInput);
        } else if (k >= 0x20 && k < 0x7F && s_chanTextInput) {
            char one[2] = {k, '\0'};
            lv_textarea_add_text(s_chanTextInput, one);
        }
        return true;
    }

    if (s_chanEditModal) {
        if (isModalCloseKey(k)) {
            closeChanEditModal();   // discards staged edits
            return true;
        }
        if (k == KEY_ENTER || k == KEY_ROLLER) {
            chanEditActivateRow(s_chanEditSelection);
            return true;
        }
        // Left/right on Type cycle it in place, as the encryption row did.
        if (s_chanEditSelection == CHAN_EDIT_TYPE
            && (k == KEY_PREV_CHAN || k == KEY_NEXT_CHAN)) {
            chanEditCycleKind();
            return true;
        }
        int delta = 0;
        if (k == KEY_SCROLL_UP)       delta = -1;
        else if (k == KEY_SCROLL_DN)  delta = 1;
        else if (k == KEY_PREV_CHAN || k == KEY_PAGE_UP) delta = -kChanEditRowsPerCol;
        else if (k == KEY_NEXT_CHAN || k == KEY_PAGE_DN) delta = kChanEditRowsPerCol;
        if (delta != 0) {
            int next = s_chanEditSelection + delta;
            if (next < 0) next = 0;
            if (next >= CHAN_EDIT_ROW_COUNT) next = CHAN_EDIT_ROW_COUNT - 1;
            if (next != s_chanEditSelection) {
                s_chanEditSelection = next;
                refreshChanEditRows();
            }
        }
        return true;
    }

    if (s_chanCfgModal) {
        if (isModalCloseKey(k)) {
            closeChanCfgModal();
            return true;
        }
        if (k == KEY_ENTER || k == KEY_ROLLER) {
            openChanEditModal(s_chanCfgSelection);
            return true;
        }
        int delta = 0;
        if (k == KEY_SCROLL_UP)       delta = -1;
        else if (k == KEY_SCROLL_DN)  delta = 1;
        else if (k == KEY_PREV_CHAN || k == KEY_PAGE_UP) delta = -kChanModalRowsPerCol;
        else if (k == KEY_NEXT_CHAN || k == KEY_PAGE_DN) delta = kChanModalRowsPerCol;
        if (delta != 0) {
            int next = s_chanCfgSelection + delta;
            if (next < 0) next = 0;
            if (next >= MESH_CHANNELS) next = MESH_CHANNELS - 1;
            if (next != s_chanCfgSelection) {
                s_chanCfgSelection = next;
                refreshChanCfgSelection();
            }
        }
        return true;
    }
    return false;
}

// The emoji tray sits on top of the chat, so it takes every key while it is
// up. Up/down move a row, left/right (and j/k) a cell; Enter picks.
// `fromJkLetter` is true only for the letters j and k, which step sideways here.
// Not navFromJk: that is also raised for the D-pads' Up/Down, which must move a
// whole row.
static void handleEmojiPickerKey(char k, bool fromJkLetter) {
    if (isModalCloseKey(k) || k == KEY_EMOJI_PICKER) {
        closeEmojiPicker();
        return;
    }
    if (k == KEY_SYMBOL) {
        // Cycles: symbols, then emoji, then closed.
        if (s_pickerTray == kSymbolTray) {
            closeEmojiPicker();
            openEmojiPicker(/*sendMode=*/false, /*symbolTray=*/false);
        } else {
            closeEmojiPicker();
        }
        return;
    }
    if (k == KEY_ENTER || k == KEY_ROLLER) {
        emojiPickerActivate(s_emojiPickerSelection);
        return;
    }
    int delta = 0;
#if defined(DEVICE_TLORA_PAGER_TFT)
    // The wheel is one axis, so the grid reads to it as one long line.
    if (k == KEY_SCROLL_UP)       delta = -1;
    else if (k == KEY_SCROLL_DN)  delta = 1;
#else
    if (fromJkLetter && k == KEY_SCROLL_UP)       delta = -1;
    else if (fromJkLetter && k == KEY_SCROLL_DN)  delta = 1;
    else if (k == KEY_SCROLL_UP)               delta = -s_emojiPickerCols;
    else if (k == KEY_SCROLL_DN)               delta = s_emojiPickerCols;
#endif
    else if (k == KEY_PREV_CHAN)               delta = -1;
    else if (k == KEY_NEXT_CHAN)               delta = 1;
    if (delta != 0) {
        emojiPickerStep(delta);
        s_emojiPickerRepeatDelta  = delta;
        s_emojiPickerRepeatLastMs = millis();
    }
}

#if HAS_CHANNEL_PANEL_LOCK
// The channel panel from the arrow keys, as on camillia-mt. True when the key
// was taken; `k` may be changed for the drawer's own handler below.
//
// Docked: Left (or C) steps into the column, where Up/Down move, Enter switches
// to the row, and Right or Back return to the chat. Right from the chat undocks
// it. Undocked: Left opens the drawer, Left again docks it with the cursor on
// its row, and Enter or Right picks the row. Any other key drops the column's
// cursor and carries on, so shortcuts still work.
static bool handleChannelPanelKey(char &k) {
    if (!chatScreenIsForeground()) return false;
    if (channelColumnFocused()) {
        if (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN) {
            int next = s_cardputerDropdownSelection;
            if (!isChatTab(next)) next = s_activeChannel;
            next = stepChatTab(next, (k == KEY_SCROLL_UP) ? -1 : 1);
            s_cardputerDropdownSelection = next;
            if (s_channelBtns[next]) lv_obj_scroll_to_view(s_channelBtns[next], LV_ANIM_OFF);
            refreshChannelGlow(true);
            return true;
        }
        if (k == KEY_PREV_CHAN) return true;   // already at the left edge
        const int chosen = s_cardputerDropdownSelection;
        setChannelColumnFocus(false);
        if (k == KEY_ENTER) {
            if (isChatTab(chosen)) setActiveChannel(chosen);
            s_cardputerDropdownSelection = -1;
            return true;
        }
        return k == KEY_NEXT_CHAN || isModalCloseKey(k) || isBackspaceKey(k);
    }
    if (channelColumnDocked()) {
        if (k == KEY_PREV_CHAN) setChannelColumnFocus(true);
        else if (k == KEY_NEXT_CHAN) setChannelPanelDockedFromKeys(false);
        else return false;
        return true;
    }
    if (isChannelDropdownVisible()) {
        if (k == KEY_PREV_CHAN) {
            setChannelPanelDockedFromKeys(true, s_cardputerDropdownSelection);
            return true;
        }
        if (k == KEY_NEXT_CHAN) k = KEY_ENTER;   // picks the row
        return false;
    }
    if (k != KEY_PREV_CHAN) return false;
    setChannelDropdownVisible(true);
    refreshChannelGlow(true);
    return true;
}
#endif

// The open channel list: step the highlight, Enter switches. True when the
// key was taken.
static bool handleChannelDropdownKey(char k, bool navFromJk) {
    if (!isChannelDropdownVisible()) return false;
    if (k == KEY_NEXT_CHAN || k == KEY_PREV_CHAN
        || k == KEY_SCROLL_UP || k == KEY_SCROLL_DN) {
        int next = s_cardputerDropdownSelection;
        if (!isChatTab(next)) next = s_activeChannel;
        int stepDelta;
        if (k == KEY_NEXT_CHAN)      stepDelta = 1;
        else if (k == KEY_PREV_CHAN) stepDelta = -1;
        else if (navFromJk)          stepDelta = (k == KEY_SCROLL_UP) ? -1 : 1;
        else                         stepDelta = (k == KEY_SCROLL_UP) ? 1 : -1;
        next = stepChatTab(next, stepDelta);
        s_cardputerDropdownSelection = next;
        if (s_channelBtns[next]) lv_obj_scroll_to_view(s_channelBtns[next], LV_ANIM_OFF);
        refreshChannelSelectorLabel();
        refreshChannelGlow(true);
        return true;
    }
    if (k == KEY_ENTER || k == KEY_ROLLER) {
        int chosen = s_cardputerDropdownSelection;
        if (!isChatTab(chosen)) chosen = s_activeChannel;
        setActiveChannel(chosen);
        setChannelDropdownVisible(false);
        refreshChannelGlow(true);
        return true;
    }
    if (isModalCloseKey(k)) {
        setChannelDropdownVisible(false);
        refreshChannelGlow(true);
        return true;
    }
    return false;
}

#if defined(DEVICE_TDECK_PRO)
// Settles a pending Space press (s_spaceHoldPending). Returns ' ' when the press
// was a tap that should now act as an ordinary Space, KEY_NONE otherwise.
// Held Space is the Pro's screen-off/wake gesture, as BOOT is (camillia-mt).
static char serviceTdeckProSpaceHold() {
    if (!s_spaceHoldPending) return KEY_NONE;
    // Nothing is popped while the press is pending, so keys typed behind it
    // keep their order; the controller is still drained so the release lands.
    keyboardServiceDuringBlockingWork();
    if (keyboardHeldKey() != ' ') {
        s_spaceHoldPending = false;
        // A tap on the sleep screen does nothing, as a tap of any key there.
        return s_spaceHoldAsleep ? KEY_NONE : ' ';
    }
    if (keyboardHeldMs() < kScreenSleepHoldMs) return KEY_NONE;
    const uint32_t nowMs = millis();
    if (s_spaceHoldAsleep) {
        // Refused inside the post-sleep guard; kept pending so a Space still
        // held takes effect when the guard ends, as BOOT's hold does.
        if (!tryWakeScreenFromInput(nowMs)) return KEY_NONE;
        Serial.println("[screen] Space hold, woke panel");
    } else {
        s_lastActivityMs = nowMs;
        requestScreenOff("Space hold");
    }
    s_spaceHoldPending = false;
    return KEY_NONE;
}
#endif

static void pumpKeyboardInput() {
#if defined(DEVICE_TDECK_PRO)
    char spaceReplay = serviceTdeckProSpaceHold();
    if (s_spaceHoldPending) return;
#endif
    for (int i = 0; i < 8; i++) {
        // Prioritize keyboard keys (especially Enter) before trackball deltas
        // to avoid one-off selection shifts during activation.
        char k = KEY_NONE;
        bool fromVnc = false;
#if defined(DEVICE_TDECK_PRO)
        bool spaceReplayed = false;
        if (!fromVnc && spaceReplay != KEY_NONE) {
            k = spaceReplay;
            spaceReplay = KEY_NONE;
            spaceReplayed = true;
        } else
#endif
        if (!fromVnc) k = s_keyboard.readKey();
        bool fromTrackball = false;
        const char *src = fromVnc ? "vnc" : "key";
#if defined(DEVICE_MESH_DECK)
        // D-pad presses arrive here as ordinary keys, so screen wake, the j/k
        // remap and every per-screen handler treat them identically.
        if (k == KEY_NONE) k = meshDeckReadDpadKey();
#endif
        if (k == KEY_NONE) {
            k = s_keyboard.readTrackball();
            src = "track";
            fromTrackball = true;
            // Swapped here, at the one point trackball scroll enters the
            // pipeline, rather than in the twenty downstream branches that read
            // KEY_SCROLL_UP/DN. Everything past this — chat, lists, the
            // dropdown, the sliders — sees a single consistent direction, and
            // j/k are untouched because they never come through this call.
            // The Pager's driver reports a forward turn as KEY_SCROLL_UP, and
            // forward is the next row, as on camillia-mt.
            if (s_cfg.invertScroll != kPagerWheelChatNav) {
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
#if defined(DEVICE_M9)
                // The d-pad centre, and only held. The controller reports a
                // held centre as KEY_SLEEP_SCREEN on its own (0xA3) and a tap as
                // KEY_ENTER, so the two gestures arrive as two different keys.
                // A tap is swallowed like any other input the lock screen eats.
                mayWake = (k == KEY_SLEEP_SCREEN);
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
#if defined(DEVICE_TDECK_PRO)
                // Space is the one key that can wake, and only held.
                if (k == ' ' && keyboardHeldKey() == ' ') {
                    s_spaceHoldPending = true;
                    s_spaceHoldAsleep = true;
                    return;
                }
#endif
                continue;
            }
#endif
#if defined(DEVICE_M9)
            // Pocket guard. This board rides in a pocket with a bare keyboard
            // and six dedicated buttons facing outward, and with any key able
            // to wake it the first press woke the screen and everything after
            // it landed as real input. Only the d-pad centre wakes it (and
            // Enter, the same byte on the wire). Keys are still drained rather
            // than left to back up in the controller. VNC is exempt: a remote
            // key was typed deliberately by someone looking at the screen.
            if (!fromVnc && k != KEY_ENTER && k != KEY_SLEEP_SCREEN) {
                continue;
            }
#if FEATURE_LOCK_SCREEN
            // Tap versus hold, as on the wake buttons: a tap is worth the lock
            // screen and no more, and only a held centre (KEY_SLEEP_SCREEN)
            // goes through to the UI. With the lock screen switched off a tap
            // does nothing at all and the hold is the only way back.
            if (!fromVnc && k == KEY_ENTER) {
                if (s_cfg.lockScreenEnabled
                    && (int32_t)(millis() - s_screenWakeBlockedUntilMs) >= 0) {
                    wakeToLockScreen("M9 d-pad centre");
                    return;
                }
                continue;
            }
#endif
#endif
            if (!tryWakeScreenFromInput(millis())) {
                continue;
            }
            // The press that wakes the screen does nothing else — it is consumed
            // here. On the M9 this used to also run the global-navigation keys,
            // so a pocket press of Messages both woke the device and opened chat,
            // which is the front half of the accident described above.
            return;
        }
        s_lastActivityMs = millis();

#if defined(DEVICE_TDISPLAY_P4)
        if (kbLandscapePromptHandleKey(k)) continue;
#endif

#if defined(DEVICE_CARDPUTER_ZERO)
        // Esc twice in quick succession goes Home (from camillia-mt). The first
        // press still does its ordinary back/close. Held, Esc quits to the
        // launcher (linux/app/keys_linux.cpp).
        if (k == KEY_ESCAPE) {
            static constexpr uint32_t kZeroEscDoubleTapMs = 400;
            static uint32_t s_lastEscMs = 0;
            const uint32_t nowMs = millis();
            if (s_lastEscMs && (uint32_t)(nowMs - s_lastEscMs) <= kZeroEscDoubleTapMs) {
                s_lastEscMs = 0;
                k = KEY_OPEN_HOME;
            } else {
                s_lastEscMs = nowMs;
            }
        }
#endif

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
#if defined(DEVICE_TDECK_PRO)
        if (k == KEY_TOGGLE_KB_BACKLIGHT) {   // Alt+B
            toggleTdeckProKeyboardBacklight();
            continue;
        }
#elif defined(DEVICE_TDISPLAY_P4)
        if (k == KEY_TOGGLE_KB_BACKLIGHT) {
            // Saved on the toggle, as on the T-Deck Pro: there may be no clean
            // shutdown to save it at.
            s_cfg.kbBacklightEnabled = !s_cfg.kbBacklightEnabled;
            markConfigDirty();
            setPagerKeyboardBacklight(!s_screenAsleep);
            Serial.printf("[kb-bl] T-Display P4 keyboard light %s\n",
                          s_cfg.kbBacklightEnabled ? "on" : "off");
            continue;
        }
        if (k == KEY_KB_BACKLIGHT_STEP) {
            // To the next stop after the one it is at, wrapping: Low, Medium,
            // High, Off, Low... A level between stops (a hand-edited YAML)
            // steps to the first. Switches the light on if F7 had it off, since
            // stepping a light you cannot see would look like nothing happened.
            int at = -1;
            for (int i = 0; i < kKbBacklightLevelCount; i++) {
                if (kKbBacklightLevels[i].level == s_cfg.kbBacklightLevel) { at = i; break; }
            }
            const int next = (at + 1) % kKbBacklightLevelCount;
            s_cfg.kbBacklightLevel = kKbBacklightLevels[next].level;
            s_cfg.kbBacklightEnabled = true;
            markConfigDirty();
            setPagerKeyboardBacklight(!s_screenAsleep);
            Serial.printf("[kb-bl] T-Display P4 keyboard light level %u (%s)\n",
                          (unsigned)s_cfg.kbBacklightLevel,
                          kbBacklightLevelName(s_cfg.kbBacklightLevel));
            continue;
        }
#endif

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
        // The DM composer is s_composeModal too; Settings' text box (node name,
        // frequency, Wi-Fi password) is s_setTextBackdrop.
        // Quick settings covers what is being typed in, and has the keys.
        const bool typingContext = !isQuickSettingsOpen()
                                   && ((s_composeModal && !s_emojiPickerModal) || s_chanTextModal
                                       || s_setTextBackdrop);
#if defined(DEVICE_CARDPUTER_ZERO)
        // Outside text entry the number row is a function row in the nav bar's
        // order: 1 Home, 2 Chat, 3 Nodes, 4 Tools, 5 Settings, 0 Help; 6 is Quick settings.
        if (!typingContext && k >= '0' && k <= '9') {
            static const char kNumberRow[10] = {KEY_OPEN_HELP, KEY_OPEN_HOME, KEY_OPEN_CHAT_BTN,
                                                KEY_OPEN_NODES, KEY_OPEN_TOOLS, KEY_OPEN_CONFIG,
                                                KEY_OPEN_QUICK, KEY_NONE, KEY_NONE, KEY_NONE};
            const char dest = kNumberRow[k - '0'];
            if (dest != KEY_NONE && handleGlobalNavigationKey(dest)) continue;
        }
#endif
#if defined(DEVICE_TDECK_PRO)
        // Held Space puts the panel to sleep (serviceTdeckProSpaceHold). Outside
        // text entry the press waits for tap or hold before doing anything; a
        // key already released by now is a tap and goes straight through.
        if (k == ' ' && !typingContext && !fromVnc && !spaceReplayed
            && keyboardHeldKey() == ' ') {
            s_spaceHoldPending = true;
            s_spaceHoldAsleep = false;
            return;
        }
#endif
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

#if defined(DEVICE_M9)
        // From camillia-mt: keep the d-pad's Left/Right distinct only where the
        // visible surface is genuinely multi-column, or drives a caret or a map.
        // Everywhere else the pad is paired vertical nav: Up/Left move up,
        // Down/Right move down. Done before rawKey is taken, so nothing
        // downstream can tell Left from Up once it has run.
        const bool m9FourWay = s_emojiPickerModal
                               || s_cfgColorModal
                               || s_fontSizeModal
                               || s_alertSoundModal
                               || (s_chanCfgModal && !s_chanEditModal)
                               || (s_chanEditModal && !s_chanTextModal)
                               || s_cfgSliderModal
                               || s_cfgBrightModal
                               || s_cfgModal
                               || s_srvAdminModal
                               || (s_composeModal && !s_emojiPickerModal)
                               || s_nodeLocateModal;
        if (!m9FourWay) {
            if (k == KEY_PREV_CHAN)      k = KEY_SCROLL_UP;
            else if (k == KEY_NEXT_CHAN) k = KEY_SCROLL_DN;
        }
#endif

        char rawKey = k;


        navFromJk = (k == 'j' || k == 'J' || k == 'k' || k == 'K');
        jkDirectionInvert = navFromJk;
        // Enable vim-style j/k navigation for all keyboard-capable builds.
        k = remapJkUiKey(k, !typingContext);

#if defined(DEVICE_M9) || defined(DEVICE_MESH_DECK) || defined(DEVICE_TANMATSU) \
    || defined(DEVICE_TLORA_PAGER_TFT) || defined(DEVICE_CARDPUTER_ZERO) || defined(DEVICE_TDISPLAY_P4)
        // The physical D-pads (and the Tanmatsu's and CardputerZero's arrow keys, and the Pager's
        // wheel, turned the right way round above) arrive as scroll
        // keys in one-dimensional contexts and must keep j/k direction
        // (camillia-mt's parity rule).
        if (!typingContext && (rawKey == KEY_SCROLL_UP || rawKey == KEY_SCROLL_DN)) {
            navFromJk = true;
        }
#endif




        // Over every screen, so ahead of all of them.
        if (quickSettingsHandleKey(k, rawKey)) continue;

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

        // A notice raised from inside a channel screen or the composer sits
        // on top of it: it alone closes, leaving the screen under it intact.
        if (lvObjValid(s_cfgActionMsgModal)) {
            if (isModalCloseKey(k) || k == KEY_ENTER || k == KEY_ROLLER) {
                closeCfgActionMessageModal();
            }
            continue;
        }

        // A one-line text box (a Settings value, a server password) over
        // whatever screen raised it.
        if (handleSetTextKey(k)) continue;

        if (handleChanCfgKey(k)) continue;

        if (s_emojiPickerModal) {
            handleEmojiPickerKey(k, jkDirectionInvert);
            continue;
        }

        if (s_composeModal && s_composeInput) {
#if defined(DEVICE_M9)
            // Control opens the emoji tray (open-only, never a toggle); the
            // key has no other meaning on this board.
            if (k == KEY_M9_CTRL) {
                openEmojiPicker(/*sendMode=*/false);
                continue;
            }
#endif
#if defined(DEVICE_TLORA_PAGER_TFT)
            // One axis: the wheel steps the caret a character at a time, and past
            // the end of the text onto the emoji button (camillia-mt). Any other
            // key goes back to the message and still does its own job.
            if (s_composeEmojiFocused && k != KEY_SCROLL_DN) {
                setComposeEmojiFocus(false);
                if (k == KEY_ENTER || k == KEY_ROLLER) {
                    openEmojiPicker(/*sendMode=*/false);
                    continue;
                }
                if (k == KEY_SCROLL_UP) continue;
            }
            if (k == KEY_SCROLL_UP) { lv_textarea_cursor_left(s_composeInput); continue; }
            if (k == KEY_SCROLL_DN) {
                const uint32_t before = lv_textarea_get_cursor_pos(s_composeInput);
                lv_textarea_cursor_right(s_composeInput);
                if (lv_textarea_get_cursor_pos(s_composeInput) == before) setComposeEmojiFocus(true);
                continue;
            }
#endif
            // The trackball rolls the caret the way the ball moves, so the
            // list-scroll invert applied where it enters the pipeline is undone.
            if (fromTrackball && s_cfg.invertScroll) {
                if (k == KEY_SCROLL_UP)      k = KEY_SCROLL_DN;
                else if (k == KEY_SCROLL_DN) k = KEY_SCROLL_UP;
            }
            if (k == KEY_PREV_CHAN) { lv_textarea_cursor_left(s_composeInput);  continue; }
            if (k == KEY_NEXT_CHAN) { lv_textarea_cursor_right(s_composeInput); continue; }
            if (k == KEY_SCROLL_UP) { lv_textarea_cursor_up(s_composeInput);    continue; }
            if (k == KEY_SCROLL_DN) { lv_textarea_cursor_down(s_composeInput);  continue; }
            handleComposeKey(k);
            continue;
        }

        // The pick menu sits over whichever screen raised it.
        if (handlePickMenuKey(k)) continue;
        // The map sits over Contacts, and its Location menu over the map.
        if (handleNodeLocateKey(k, rawKey)) continue;
        if (handleChannelActionsKey(k)) continue;
        // The repeater screen can sit over Contacts, so it goes first.
        // Contacts opened from Discovery sits over Tools.
        if (s_srvAdminModal && handleServerScreensKey(k)) continue;
        if (handleNodesKey(k)) continue;
        if (handleCfgKey(k)) continue;
        if (handleLegendKey(k)) continue;
        if (handleServerScreensKey(k)) continue;
        if (handleToolsKey(k)) continue;

#if HAS_CHANNEL_PANEL_LOCK
        if (handleChannelPanelKey(k)) continue;
#endif
        if (handleChannelDropdownKey(k, navFromJk)) continue;

        // The chat screen proper. j/k and the trackball's vertical put a cursor
        // on the messages and move it; Enter does the same, then replies to the
        // highlighted message; Backspace drops the cursor.
        const bool chatUp = chatScreenIsForeground() && isChatTab(s_activeChannel);
#if defined(DEVICE_TLORA_PAGER_TFT)
        // As on camillia-mt: the wheel switches channels, and its click goes in
        // and out of the messages. Out, not reply: it is easy to press by
        // accident while turning. Enter and Space reply.
        if (chatUp && !s_pagerChatCursorMode && (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN)) {
            setActiveChannel(stepChatTab(s_activeChannel, k == KEY_SCROLL_DN ? 1 : -1));
            continue;
        }
        if (chatUp && s_pagerChatCursorMode && k == KEY_ROLLER) {
            pagerExitChatCursorMode(true);
            refreshChatView(true);
            continue;
        }
#endif
        if (chatUp && (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN)) {
            if (!s_pagerChatCursorMode) {
                s_pagerChatCursorMode = true;
                if (!pagerSelectChatCursorIndex(-1)) s_pagerChatCursorMode = false;
            } else {
                int navDelta;
                if (navFromJk) navDelta = (k == KEY_SCROLL_UP) ? -1 : 1;
                else           navDelta = (k == KEY_SCROLL_UP) ? 1 : -1;
                pagerSelectChatCursorIndex(s_pagerChatCursorDisplayIndex + navDelta);
            }
            continue;
        }
        if (chatUp && (k == KEY_ENTER || k == KEY_ROLLER)) {
            if (!s_pagerChatCursorMode) {
                s_pagerChatCursorMode = true;
                if (!pagerSelectChatCursorIndex(-1)) s_pagerChatCursorMode = false;
            } else if (s_selectedMsgSenderNodeId != 0 && s_selectedMsgText[0]) {
                openComposePrompt(s_selectedMsgReplyPacketId, s_selectedMsgText);
            } else {
                openSelectedRepeatersModal();
            }
            continue;
        }
        if (chatUp && isBackspaceKey(k)) {
            if (s_pagerChatCursorMode) {
                pagerExitChatCursorMode(true);
                refreshChatView(true);
            } else if (s_selectedMsgReplyPacketId != 0 || s_selectedMsgText[0]) {
                clearSelectedMsgContext();
                refreshChatView(true);
            }
            continue;
        }

        // C is chat and F is config, matching the buttons; H is Home (the
        // dashboard); A is Channel Actions; E sends an emoji.
        if (k == 'l' || k == 'L') {
            openToolsModal();
        } else if (k == 'a' || k == 'A') {
            openChannelActionsModal();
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
        } else if ((k == 'e' || k == 'E') && chatUp) {
            openEmojiPicker(true);
        } else if (k == ' ' && chatUp) {
            // Space replies when a message is highlighted, else starts a new one.
            if (s_selectedMsgSenderNodeId != 0 && s_selectedMsgText[0]) {
                openComposePrompt(s_selectedMsgReplyPacketId, s_selectedMsgText);
            } else {
                openComposePrompt(0, nullptr);
            }
        }
        (void)rawKey;
    }
}
