// SPDX-License-Identifier: GPL-3.0-or-later
// Fragment of main_lvgl.cpp: setup on the first start after an erase or a
// factory reset. Restore the latest backup, or give a node name and pick the
// radio settings. Built from the pick menu and the text box, over a plain
// backdrop. Every menu can skip the lot; backing out of a step goes back one.

enum OnbStep : uint8_t { ONB_OFF, ONB_WELCOME, ONB_NAME, ONB_RADIO, ONB_MODULE, ONB_REVIEW };
static OnbStep s_onbStep = ONB_OFF;
static bool s_onbShown = false;       // the step's box has been opened
static bool s_onbReviewing = false;   // changing one answer, then back to the review
static lv_obj_t *s_onbBackdrop = nullptr;
static SetImportFile s_onbBackup;     // the latest backup that reads back
static int s_onbBackupCount = 0;      // settings files on the card
static uint8_t s_onbActs[4];

static constexpr const char *kOnbKey = "onboard";   // present until setup is done or skipped

static void onboardingGo(OnbStep step) {
    s_onbStep = step;
    s_onbShown = false;
}

// Also called by applyImport(): a restore restarts the device.
static void onboardingMarkDone() {
    Preferences p;
    if (p.begin(kCmcNvsNs, false)) {
        if (p.isKey(kOnbKey)) p.remove(kOnbKey);
        p.end();
    }
}

static void onboardingFinish() {
    onboardingMarkDone();
    onboardingGo(ONB_OFF);
    lvObjDeleteSafe(s_onbBackdrop);
    s_onbBackdrop = nullptr;
    markConfigDirty();   // stored settings are what tells the next start from a first one
    flushPersistentState();
    refreshHomeDashboard(true);
}

// ── Restore ──────────────────────────────────────────────────────────────────
// The newest file that parses: a card may hold other .json files.
static void onboardingFindBackup() {
    s_onbBackupCount = 0;
    s_onbBackup.path[0] = '\0';
    if (setCollectImportFiles()) return;
    s_onbBackupCount = s_setImportFileCount;
    for (int i = 0; i < s_setImportFileCount && !s_onbBackup.path[0]; i++) {
        if (!setLoadImport(s_setImportFiles[i])) s_onbBackup = s_setImportFiles[i];
        setDropImport();
    }
    setFreeImportFiles();
}

enum : uint8_t { kOnbRestore, kOnbOther, kOnbSetUp, kOnbSkip };

static void onWelcomePicked(int idx) {
    const uint8_t act = (idx >= 0 && idx < 4) ? s_onbActs[idx] : kOnbSetUp;
    onboardingGo(ONB_WELCOME);   // where a cancelled or failed restore comes back to
    s_onbShown = true;
    if (act == kOnbRestore) {
        const char *err = setLoadImport(s_onbBackup);
        if (err)                                                      openCfgActionMessageModal(err, TR("Import settings"));
        else if (s_setBackup && (s_setImport->has & MC_CFG_IDENTITY)) importSettingsFrom(s_onbBackup);   // asks about the key
        else                                                          importAfterAntenna();
    } else if (act == kOnbOther) {
        importSettings();
    } else if (act == kOnbSkip) {
        onboardingFinish();
    } else {
        onboardingGo(ONB_NAME);
    }
}

static void onboardingShowWelcome() {
    static const char *labels[4];
    char title[200];
    int count = 0;
    if (s_onbBackup.path[0]) {
        char when[32];
        setImportDateText(s_onbBackup, when, sizeof when);
        snprintf(title, sizeof title, "%s\n%s\n%s", TR("Restore your latest backup?"), s_onbBackup.label, when);
        s_onbActs[count] = kOnbRestore;
        labels[count++] = TR("Restore (restarts)");
    } else {
        snprintf(title, sizeof title, "%s", TR("Let's set up this device."));
    }
    if (s_onbBackupCount > (s_onbBackup.path[0] ? 1 : 0)) {
        s_onbActs[count] = kOnbOther;
        labels[count++] = TR("Choose another file");
    }
    s_onbActs[count] = kOnbSetUp;
    labels[count++] = s_onbBackup.path[0] ? TR("No, set up as new") : TR("Start");
    s_onbActs[count] = kOnbSkip;
    labels[count++] = TR("Skip setup");
    openPickMenu(title, labels, count, "", onWelcomePicked, 0);
}

// ── Name ─────────────────────────────────────────────────────────────────────
static bool onboardingCommitName(const char *text, char *err, size_t errCap) {
    if (text[strspn(text, " ")] && !commitNodeName(text, err, errCap)) return false;   // blank keeps the one it has
    onboardingGo(s_onbReviewing ? ONB_REVIEW : ONB_RADIO);
    return true;
}

static void onboardingShowName() {
    static char now[32];
    the_mesh.nodeName(now, sizeof now);
    openSetTextModal(TR("Name this device"), the_mesh.nodeNameIsDefault() ? "" : now, 31, false, now,
                     onboardingCommitName);
}

// ── Radio ────────────────────────────────────────────────────────────────────
static void onboardingAfterRadio() {
#if defined(DEVICE_MESH_DECK)
    if (meshDeckPagerPresent()) {
        onboardingGo(ONB_MODULE);
        return;
    }
#endif
    onboardingGo(ONB_REVIEW);
}

static void onOnbRadioPicked(int idx) {
    if (idx == kMcRadioPresetCount + 1) {
        onboardingFinish();
        return;
    }
    if (idx < kMcRadioPresetCount) {
        McRadioParams rp;
        the_mesh.radioParams(rp);
        mcRadioApplyPreset(idx, rp);
        if (!the_mesh.setRadio(rp)) {
            openCfgActionMessageModal(TR("Radio setting not accepted."), TR("Radio"));
            onboardingGo(ONB_RADIO);
            return;
        }
    }
    onboardingAfterRadio();
}

static void onboardingShowRadio() {
    static_assert(kPickMenuMaxRows >= 24, "room for the presets and two more rows");
    static const char *labels[kPickMenuMaxRows];
    int count = 0;
    for (; count < kMcRadioPresetCount && count < kPickMenuMaxRows - 2; count++) labels[count] = kMcRadioPresets[count].label;
    labels[count++] = TR("Other: set it in Settings");
    labels[count++] = TR("Skip setup");
    McRadioParams rp;
    the_mesh.radioParams(rp);
    const int cur = mcRadioPresetMatch(rp);
    openPickMenu(TR("Radio settings: pick your region.\nThey must match your mesh."), labels, count, "",
                 onOnbRadioPicked, cur >= 0 ? cur : 0);
}

#if defined(DEVICE_MESH_DECK)
// The 1W's amplifier follows the radio chip, so taking one for the other
// transmits far more than the screen says.
static void onOnbModulePicked(int idx) {
    if (idx == 2) {
        onboardingFinish();
        return;
    }
    the_mesh.setPager(idx == 1, the_mesh.pagerHighPower());
    onboardingGo(ONB_REVIEW);
}

static void onboardingShowModule() {
    static const char *labels[3];
    labels[0] = "LoRa Pager";
    labels[1] = "LoRa Pager 1W";
    labels[2] = TR("Skip setup");
    openPickMenu(TR("Which LoRa module is fitted?"), labels, 3, "", onOnbModulePicked, the_mesh.pager1w() ? 1 : 0);
}
#endif

// ── Review ───────────────────────────────────────────────────────────────────
static void onOnbReviewPicked(int idx) {
    if (idx == 0) {
        onboardingFinish();
        return;
    }
    s_onbReviewing = true;
    onboardingGo(idx == 1 ? ONB_NAME : ONB_RADIO);
}

static void onboardingShowReview() {
    static const char *labels[3];
    char name[32], title[160];
    the_mesh.nodeName(name, sizeof name);
    McRadioParams rp;
    the_mesh.radioParams(rp);
    const int cur = mcRadioPresetMatch(rp);
    snprintf(title, sizeof title, "%s\n%s\n%s, %.3f MHz", TR("Ready to go"), name,
             cur >= 0 ? kMcRadioPresets[cur].label : TR("Custom"), (double)rp.freq);
    labels[0] = TR("Start using Camillia");
    labels[1] = TR("Change the name");
    labels[2] = TR("Change the radio settings");
    openPickMenu(title, labels, 3, "", onOnbReviewPicked, 0);
}

// ── Running it ───────────────────────────────────────────────────────────────
// Once, at the end of setup(). Power lost half way through asks again.
static void onboardingBegin() {
    if (!s_radioReady || !s_rootScreen) return;   // nowhere to save a name; next start asks
    Preferences p;
    if (!p.begin(kCmcNvsNs, false)) return;
    bool pending = p.isKey(kOnbKey);
    if (!pending && s_firstBoot && the_mesh.nodeNameIsDefault()) pending = p.putBool(kOnbKey, true) == 1;
    p.end();
    if (!pending) return;

    s_onbBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_remove_style_all(s_onbBackdrop);
    lv_obj_set_size(s_onbBackdrop, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_set_style_bg_color(s_onbBackdrop, lv_color_hex(0x0A1730), 0);
    lv_obj_set_style_bg_opa(s_onbBackdrop, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_onbBackdrop, LV_OBJ_FLAG_CLICKABLE);   // nothing under it takes a tap
    lv_obj_clear_flag(s_onbBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *lbl = lv_label_create(s_onbBackdrop);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xA3DAFF), 0);
    lv_label_set_text(lbl, "Camillia for MeshCore");
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, 6);

    onboardingFindBackup();
    s_onbReviewing = false;
    onboardingGo(ONB_WELCOME);
}

// From loop(): opens the step's box once nothing else is up. A box that closed
// with no answer was backed out of.
static void serviceOnboarding() {
    if (s_onbStep == ONB_OFF || s_screenAsleep || s_lockScreenActive) return;
    if (s_pickMenuModal || s_setTextBackdrop || s_cfgActionMsgModal) return;
    if (s_onbShown) {
        s_onbShown = false;
        if (s_onbReviewing)                 s_onbStep = ONB_REVIEW;
        else if (s_onbStep == ONB_NAME)     s_onbStep = ONB_WELCOME;
        else if (s_onbStep == ONB_RADIO)    s_onbStep = ONB_NAME;
        else if (s_onbStep == ONB_MODULE)   s_onbStep = ONB_RADIO;
    }
    if (s_onbStep == ONB_REVIEW) s_onbReviewing = false;
    s_onbShown = true;
    switch (s_onbStep) {
        case ONB_WELCOME: onboardingShowWelcome(); break;
        case ONB_NAME:    onboardingShowName(); break;
        case ONB_RADIO:   onboardingShowRadio(); break;
#if defined(DEVICE_MESH_DECK)
        case ONB_MODULE:  onboardingShowModule(); break;
#endif
        default:          onboardingShowReview(); break;
    }
}
