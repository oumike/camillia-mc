// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt src/main_lvgl.cpp (same author, GPL-3.0): the
// Camillia LVGL shell, now running the MeshCore network through src/mc/.
#include <Arduino.h>
#include <algorithm>
#include <esp_system.h>   // esp_reset_reason() for the boot marker below
#include <stdarg.h>
#include <stddef.h>
#include <Wire.h>
#include "config.h"
#include "driver/gpio.h"
#include "soc/gpio_struct.h"  // ::GPIO.pin[n].int_type, saved across light sleep
#include "config_io.h"
#include "config_store.h"
#if HAS_SYSTEM_SETTINGS
#include "app/czero_system.h"
#include <vector>
#endif
#include "web_config.h"
#include "ota_update.h"
#include "about_qr.h"
#include "tz_options.h"
#include "settings_files.h"
#include "mc/mc_backup_json.h"
#include "mc/mc_cfg_text.h"
#include "mc/mc_radio.h"
#include "hal/display.h"
#if defined(DEVICE_WIO_TRACKER_L2)
#include "hal/wio_tracker_l2_io.h"
#endif
#if defined(DEVICE_TDISPLAY_P4)
#include "hal/tdisplay_p4_io.h"
#include "hal/tdisplay_p4_haptic.h"
#endif
#if defined(DEVICE_TANMATSU)
#include "hal/tanmatsu_lora.h"
#include "hal/tanmatsu_coproc.h"
#endif
#include "hal/mesh_deck_pager.h"   // boardAudioPresent(), boardHapticPresent()
#include "i18n.h"   // TR(): UI translations (issue #99)
#include "battery_util.h"
#include "power_mgr.h"
#include "cjk_font.h"
#include "emoji_font.h"
// Bold face for the sleep-overlay message rows.
LV_FONT_DECLARE(lv_font_montserrat_bold_12);
#include "keyboard.h"
#if defined(DEVICE_MESH_DECK)
#include "aw9523.h"   // FT6636 reset sits on an expander, released at boot
#endif
#if HAS_HAPTIC
// One vibration interface over the two boards' motors.
#if defined(DEVICE_MESH_DECK)
static bool meshDeckMotorWrite(bool on);                       // ui/05_sleep_lock.inc
static void meshDeckHapticPlay(uint8_t style, uint8_t beats);
static void meshDeckHapticService();
static inline void hapticPlay(uint8_t style, uint8_t beats) { meshDeckHapticPlay(style, beats); }
static inline void hapticService() { meshDeckHapticService(); }
#else
static inline void hapticPlay(uint8_t style, uint8_t beats) { tdisplayP4HapticPlay(style, beats); }
static inline void hapticService() { tdisplayP4HapticService(); }
#endif
#endif
#include "release_notes.h"   // generated from RELEASE_NOTES.md at build time
#include "utf8_utils.h"
#include "live_util.h"
#include "png_rgb.h"
#include "fonts/roboto_splash_fonts.h"
#include "global/gc_chat.h"
#include <WiFi.h>
#include <Preferences.h>
#include <lvgl.h>
// lv_image_cache_drop(): Locate drops its tile from the image cache when
// it rewrites the file.
#include <src/misc/cache/instance/lv_image_cache.h>
#include <time.h>
#include <sys/time.h>   // settimeofday() for the manual clock path
#include <math.h>
#include <ctype.h>
#include <esp_mac.h>
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <esp_idf_version.h>
#include <soc/soc_caps.h>
#if SOC_USB_SERIAL_JTAG_SUPPORTED && ARDUINO_USB_MODE
#include "hal/usb_serial_jtag_ll.h"   // serviceSerialCommands() re-arms its TX
#endif
#include <esp_chip_info.h>
#include <nvs_flash.h>
#include <nvs.h>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#include "storage.h"
#include "gps.h"
#include "map_tiles.h"
#include "map_math.h"
#include <HTTPClient.h>
#include <driver/i2s.h>
#if defined(DEVICE_WIO_TRACKER_L2)
#include <AudioBoard.h>
#endif
#if defined(DEVICE_TLORA_PAGER_TFT)
#include <AudioBoard.h>
#include "hal/xl9555.h"
#endif
#if defined(DEVICE_TDISPLAY_P4)
#include <AudioBoard.h>
#endif
#include <esp_sleep.h>
#include <driver/gpio.h>
// The MeshCore side. mc_target.h is only for the bring-up in setup(); the UI
// talks to the mesh through mc_mesh.h and mc_events.h.
#include "mc/mc_target.h"
#include "mc/mc_mesh.h"
#include "mc/mc_companion.h"
#include "mc/mc_events.h"
#include "mc/mc_channel_util.h"

#ifndef APP_VERSION
#define APP_VERSION "unknown"
#endif

#include "hal/crowpanel_50_fonts.h"   // last: renames fonts for the rest of this file
#include "hal/ui_coord_shim.h"        // after it: doubles coordinates and fonts (UI_COORD_SCALE)

// The UI is split into src/ui/*.inc, which are pasted in here in order and
// compile as this one file: each sees everything declared in the ones above.
// New code goes in the fragment for its screen, or a new one listed here.
#include "ui/00_paper.inc"
#include "ui/01_core.inc"
#include "ui/02_theme_alerts.inc"
#include "ui/03_wifi.inc"
#include "ui/04_power_header.inc"
#include "ui/05_sleep_lock.inc"
#include "ui/06_persistence.inc"
#include "ui/07_compose.inc"
#include "ui/10_cfg_channels.inc"
#include "ui/29_chat_view.inc"
#include "ui/13_sysstats_nav.inc"
#include "ui/19_home.inc"
#include "ui/16_map.inc"
#include "ui/15_contacts.inc"
#include "ui/21_dm.inc"
#include "ui/22_settings.inc"
#include "ui/23_nav.inc"
#include "ui/24_keyboard.inc"
#include "ui/25_time_touch.inc"
#include "ui/26_header_channels.inc"
#include "ui/31_repeater_room.inc"
#include "ui/32_tools.inc"
#include "ui/33_onboarding.inc"
#include "ui/28_quick_settings.inc"
#include "ui/34_p4_keyboard.inc"
#include "ui/30_build_ui.inc"

// True when nothing full-screen sits in front of the chat panel. Every modal
// is a child of the root screen built after the panel, so the z-order says it
// without a list of modals to keep current. From camillia-mt.
static bool chatPanelInFront() {
    if (!lvObjAlive(s_chatPanel)) return false;
    lv_obj_t *parent = lv_obj_get_parent(s_chatPanel);
    const int32_t from = lv_obj_get_index(s_chatPanel);
    if (!parent || from < 0) return false;
    const int32_t dispW = lv_disp_get_hor_res(NULL);
    const int32_t dispH = lv_disp_get_ver_res(NULL);
    const uint32_t n = lv_obj_get_child_count(parent);
    for (uint32_t i = (uint32_t)from + 1; i < n; i++) {
        lv_obj_t *o = lv_obj_get_child(parent, (int32_t)i);
        if (!o || o == s_channelList || o == s_channelDrawerScrim) continue;
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) continue;
        if (lv_obj_get_width(o) >= dispW * 3 / 4 && lv_obj_get_height(o) >= dispH / 2) return false;
    }
    return true;
}

void setup() {
#if defined(DEVICE_TDISPLAY_P4)
    // Before anything else registers a shutdown handler; see the function.
    tdisplayP4InstallFullRestart();
#endif
#if defined(DEVICE_TANMATSU) || defined(DEVICE_TDISPLAY_P4)
    // The Arduino 3 core's USB serial waits up to 2 s per print (20 tries of
    // the 100 ms timeout) when a computer is plugged in but nothing reads the
    // port, and the loop latency report alone makes a dozen prints: the whole
    // UI froze for ~30 s at a time. Drop unread output instead; the larger
    // buffer keeps bursts whole while a monitor is attached.
    Serial.setTxBufferSize(4096);
    Serial.setTxTimeoutMs(0);
#endif
    Serial.begin(115200);
#if CLI_ON_NATIVE_USB
    USBSerial.begin();
#endif
    delay(120);
    // First thing out of the door, before any peripheral is touched. If this
    // line is missing while the panel shows something, the hang is below the
    // application entirely — bootloader or early init — and no amount of
    // driver-level work will move it. If it prints and the boot then stops,
    // the next line to appear says where.
    Serial.printf("\n[boot] setup() entered, reset reason=%d\n",
                  (int)esp_reset_reason());

    // esp_restart() keeps the GPIO matrix, so a line left level-triggered by a
    // light-sleep nap (or anything else) survives a software reboot and can
    // fire before its handler exists, looping the watchdog. Start every line
    // with its interrupt off; attachInterrupt() sets the type each one needs
    // (Meshtastic 2.8.3, #12508).
    for (int pin = 0; pin < GPIO_NUM_MAX; pin++) {
        if (!GPIO_IS_VALID_GPIO(pin)) continue;
        gpio_intr_disable((gpio_num_t)pin);
        gpio_set_intr_type((gpio_num_t)pin, GPIO_INTR_DISABLE);
    }

    // Which silicon this actually is, printed before anything can fail.
    //
    // Board headers assume a specific part, and those assumptions decide pin
    // maps. The M9's SD chip select is GPIO48 on the stated grounds that a plain
    // ESP32-S3R8 leaves that pin free -- on an R8V/R16V it is SPICLK_N, wired to
    // a 1.8 V differential flash clock, and an SD card selected by it would never
    // answer. That is indistinguishable in a log from an empty slot or a dead
    // card, which is exactly the sort of report that arrives from someone else's
    // device with no way to tell the cases apart.
    //
    // So the variant goes in every log, whether or not anything is wrong. It
    // costs one line at boot and turns "it works on mine" into a comparison.
    {
        esp_chip_info_t chip = {};
        esp_chip_info(&chip);
        Serial.printf("[boot] chip: %s rev%d cores=%d flash=%uMB%s psram=%uKB\n",
                      ESP.getChipModel(),
                      (int)chip.revision,
                      (int)chip.cores,
                      (unsigned)(ESP.getFlashChipSize() / (1024UL * 1024UL)),
                      (chip.features & CHIP_FEATURE_EMB_FLASH) ? " (embedded)" : "",
                      (unsigned)(ESP.getPsramSize() / 1024UL));
    }

    // Match baseline firmware board-power bring-up so keyboard/touch I2C devices are powered.
#if (BOARD_POWERON >= 0)
    pinMode(BOARD_POWERON, OUTPUT);
    digitalWrite(BOARD_POWERON, HIGH);
#endif
#if (BOARD_VEXT_ENABLE >= 0)
    pinMode(BOARD_VEXT_ENABLE, OUTPUT);
#if defined(BOARD_VEXT_RAIL_ON_AT_DISPLAY) && BOARD_VEXT_RAIL_ON_AT_DISPLAY
    // Rail parked OFF here and raised with the display below, mirroring the
    // wadamesh MeshCore port on this board:
    //
    //   RefCountedDigitalPin::begin()  -> digitalWrite(pin, !active)   // off
    //   LGFXDisplay::begin()           -> claim() -> digitalWrite(pin, active)
    //                                  -> _lcd.init()
    //
    // Driving it active this early is what broke the touch controller: it holds
    // the rail up through the whole pre-display bring-up, a window that port
    // deliberately keeps powered down.
    digitalWrite(BOARD_VEXT_ENABLE, !BOARD_VEXT_ON_LEVEL);
#else
    digitalWrite(BOARD_VEXT_ENABLE, BOARD_VEXT_ON_LEVEL);
#endif
    delay(20);
#endif
#if defined(USER_BUTTON_PIN) && (USER_BUTTON_PIN >= 0)
    pinMode(USER_BUTTON_PIN,
            (USER_BUTTON_ACTIVE_LEVEL == LOW) ? INPUT_PULLUP : INPUT_PULLDOWN);
#endif
#if defined(DISPLAY_TOGGLE_BUTTON_PIN) && (DISPLAY_TOGGLE_BUTTON_PIN >= 0)
    pinMode(DISPLAY_TOGGLE_BUTTON_PIN,
            (DISPLAY_TOGGLE_BUTTON_ACTIVE_LEVEL == LOW) ? INPUT_PULLUP : INPUT_PULLDOWN);
#endif

#if defined(DEVICE_TDISPLAY_P4)
    if (!tdisplayP4IoBegin()) {
        Serial.println("[tdisplay-p4-io] initialization failed");
    } else if (!tdisplayP4IoResetEsp32C6()) {
        Serial.println("[wifi-p4] initial ESP32-C6 reset failed");
    }
#elif defined(DEVICE_TANMATSU)
    // Coprocessor, then the C6 and the ESP-Hosted link: Wi-Fi and LoRa both
    // ride it, and its SDIO pins must be set before either starts.
    (void)tanmatsuHostedBegin();
#endif

    // Before the display, radio, Wi-Fi and GPS come up, because that current
    // step is exactly what drags a nearly-flat cell under the brownout detector
    // — the decision has to be made ahead of the load, not after it. Also
    // carries the brownout-loop backstop. Does not return if it trips.
    powerMgrBootGate();

#if defined(DEVICE_WIO_TRACKER_L2)
    // The expander gates the LCD, touch, SD, GNSS and audio rails, so it comes
    // up once, here, before the display and the radio. If it does not answer,
    // carry on: the radio and the mesh still run, and the log says why the
    // screen is dark.
    if (!wioTrackerL2IoBegin()) {
        Serial.println("[wio-l2-io] initialization failed; display may remain unavailable");
    }
#endif

#if defined(DEVICE_MESH_DECK)
    // The FT6636's reset is not a GPIO — it hangs off expander 0x59 P13 and
    // comes up asserted, so the controller is held in reset until this releases
    // it. I2C comes up here because nothing else has yet (s_keyboard.begin() is
    // below). The 300 ms is the controller's own start-up time.
    // Before the first transfer of the session: a warm reset may have left the
    // bus wedged, and everything below depends on it.
    meshDeckI2cBusRecover();
    Wire.begin(I2C_SDA, I2C_SCL, 100000UL);
    meshDeckReleaseTouchReset();
#endif
#if defined(DEVICE_TLORA_PAGER_TFT)
    mcPagerPowerOn();
#endif
    // Which way up. Has to precede lcd.init() and the setRotation() below it,
    // and it is only an NVS read, so it depends on nothing that is up yet.
    loadBootOrientation();
    orientationApplyOverlayGeometry();
#if defined(DEVICE_TDISPLAY_P4)
    // Portrait's taller nav bar (see kBottomNavHeight), before any UI is built.
    kBottomNavHeight = uiPortrait() ? 63 : 42;
#elif defined(DEVICE_CROWPANEL_35)
    kBottomNavHeight = uiPortrait() ? 56 : 28;
#endif

#if (BOARD_VEXT_ENABLE >= 0) && defined(BOARD_VEXT_RAIL_ON_AT_DISPLAY) && BOARD_VEXT_RAIL_ON_AT_DISPLAY
    // The claim() the display makes on the peripheral rail. Everything on it —
    // panel, touch controller, I2C sensors — powers up from here, so the settle
    // has to happen before lcd.init() probes the touch bus.
    digitalWrite(BOARD_VEXT_ENABLE, BOARD_VEXT_ON_LEVEL);
    delay(50);
#endif
    lcd.init();
    displayDev().setRotation(uiRotationValue());
#if HAS_SYSTEM_SETTINGS
    // At the system's level from the first frame, rather than a default that
    // the loaded config then moves away from.
    displayDev().setBrightness(cfgBrightnessDuty(cfgCoerceBrightness(czeroSystemBrightnessPct())));
#else
    displayDev().setBrightness(TFT_BRIGHTNESS_DEFAULT);
#endif
    displayDev().fillScreen(TFT_BLACK);
#if defined(DEVICE_MESH_DECK)
    if (s_mdButtonsReady) {
        uint8_t p0;
        (void)meshDeckReadButtons(p0);   // frees a stuck bus before the keyboard probe
    }
#endif
    s_keyboard.begin();
#if defined(DEVICE_TDECK_PRO)
    // Installed the moment both ends exist: from here on, every second the
    // panel spends refreshing is also a second the keyboard controller is being
    // emptied, instead of a second it spends overflowing.
    einkSetBusyHook(keyboardServiceDuringBlockingWork);
#endif
#if defined(DEVICE_TDECK) && HAS_TOUCH && !SCREEN_WAKE_FROM_TOUCH
    probeTouchController();   // one-shot: identify the touch controller at boot
#endif
    setPagerKeyboardBacklight(true);

    lv_init();
#if LV_USE_LOG
    // Must follow lv_init(): registering earlier is overwritten by it.
    lv_log_register_print_cb(lvglLogToSerial);
#endif
    // v9 dropped the LV_TICK_CUSTOM compile-time hook; the tick source is
    // installed here instead. Must happen before the first lv_timer_handler().
    lv_tick_set_cb((lv_tick_get_cb_t)millis);
#if I18N_ENABLED
    // Built wherever the generated fonts are, i.e. every I18N build.
    cjkFontInit();     // logs whether the Chinese fallback font is linked
#endif
    emojiFontInit();   // build emoji-fallback text faces before any UI
#if defined(DEVICE_TDECK_PRO)
    // I1 stores 8 pixels per byte and prefixes the pixel map with two 32-bit
    // palette entries. A complete frame is only 9,608 bytes, so render full-
    // screen: every e-paper commit receives one coherent native bitmap.
    constexpr size_t kI1PaletteBytes = 2u * sizeof(lv_color32_t);
    constexpr size_t kI1StrideBytes = ((size_t)LCD_W + 7u) / 8u;
    constexpr size_t kDrawBufBytes = kI1PaletteBytes + kI1StrideBytes * (size_t)LCD_H;
    size_t drawBufBytes = kDrawBufBytes;
    s_drawBufMem = (uint8_t *)heap_caps_malloc(drawBufBytes,
                                               MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_drawBufMem) {
        Serial.println("[lvgl] I1 draw buffer internal alloc failed; trying PSRAM");
        s_drawBufMem = (uint8_t *)heap_caps_malloc(drawBufBytes,
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (s_drawBufMem) {
        lv_color32_t *palette = (lv_color32_t *)s_drawBufMem;
        palette[0] = lv_color_to_32(lv_color_make(0, 0, 0), LV_OPA_COVER);
        palette[1] = lv_color_to_32(lv_color_make(255, 255, 255), LV_OPA_COVER);
        memset(s_drawBufMem + kI1PaletteBytes, 0xFF, drawBufBytes - kI1PaletteBytes);
    }
#else
    // Prefer internal RAM for the draw buffer (fast to render and flush); fall
    // back to PSRAM, then a minimal buffer, rather than crash.
    constexpr size_t kBytesPerPx = 2;   // LV_COLOR_FORMAT_RGB565
    const size_t kDrawBufPx = (size_t)kMaxHorRes * (size_t)kDrawBufLines;
    s_drawBufMem = (uint8_t *)heap_caps_malloc(kDrawBufPx * kBytesPerPx,
                                               MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    size_t drawBufPx = kDrawBufPx;
    if (!s_drawBufMem) {
        Serial.println("[lvgl] draw buffer internal alloc failed; trying PSRAM");
        s_drawBufMem = (uint8_t *)heap_caps_malloc(kDrawBufPx * kBytesPerPx,
                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_drawBufMem) {
        // Last resort: a small internal buffer keeps the UI alive (stripey but
        // functional) instead of a null-buffer crash.
        drawBufPx = (size_t)kMaxHorRes * 8u;
        s_drawBufMem = (uint8_t *)heap_caps_malloc(drawBufPx * kBytesPerPx,
                               MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        Serial.printf("[lvgl] FATAL-ish: fell back to %u-line draw buffer\n",
                      (unsigned)(drawBufPx / kMaxHorRes));
    }
    const size_t drawBufBytes = drawBufPx * kBytesPerPx;
#endif

    if (!s_drawBufMem) {
        Serial.println("[lvgl] FATAL: display draw buffer allocation failed");
        displayDev().fillScreen(TFT_WHITE);
        displayDev().setTextColor(TFT_BLACK, TFT_WHITE);
        displayDev().setFont(&fonts::DejaVu12);
        displayDev().drawString("Display memory error", 8, 16);
#if defined(DEVICE_TDECK_PRO)
        lcd.requestRefresh(true);
        lcd.serviceRefresh(true);
#endif
        while (true) delay(1000);
    }

    int32_t dispW = displayDev().width();
    int32_t dispH = displayDev().height();
    if (dispW <= 0 || dispH <= 0) {
        dispW = DEVICE_LCD_LANDSCAPE_W;
        dispH = DEVICE_LCD_LANDSCAPE_H;
        Serial.printf("[lvgl] WARNING: invalid lcd size, fallback to %ldx%ld\n",
                      (long)dispW, (long)dispH);
    }
#if UI_PIXEL_SCALE > 1
    // LVGL and every layout below work in scaled-down pixels; only lvglFlush()
    // and lvglTouchRead() see the panel's own (board.h).
    dispW /= UI_PIXEL_SCALE;
    dispH /= UI_PIXEL_SCALE;
#endif
#if UI_BOTTOM_SAFE_H > 0
    // Stop short of the rounded bottom corners (board.h). Nothing LVGL draws
    // reaches the strip below, so it is blacked once here and stays that way.
    dispH -= UI_BOTTOM_SAFE_H;
    displayDev().fillRect(0, dispH * UI_PIXEL_SCALE, displayDev().width(),
                          displayDev().height() - dispH * UI_PIXEL_SCALE, TFT_BLACK);
#endif
#if UI_PIXEL_SCALE > 1 || UI_BOTTOM_SAFE_H > 0
    Serial.printf("[lvgl] panel %ldx%ld: UI %ldx%ld at %dx, %d px strip below\n",
                  (long)displayDev().width(), (long)displayDev().height(),
                  (long)dispW, (long)dispH, UI_PIXEL_SCALE, UI_BOTTOM_SAFE_H);
#endif
    s_lvDisplay = lv_display_create(dispW, dispH);
#if UI_TANMATSU_LAYOUT
    if (s_lvDisplay) {
        lv_display_add_event_cb(s_lvDisplay, onRefrReadyReserveGutters,
                                LV_EVENT_REFR_READY, nullptr);
    }
#endif
#if defined(DEVICE_TDECK_PRO)
    if (s_lvDisplay) {
        lv_display_add_event_cb(s_lvDisplay, serviceScrollRail, LV_EVENT_REFR_READY, nullptr);
    }
#endif
    if (!s_lvDisplay) {
        Serial.println("[lvgl] FATAL: display allocation failed");
        displayDev().fillScreen(TFT_WHITE);
        displayDev().setTextColor(TFT_BLACK, TFT_WHITE);
        displayDev().setFont(&fonts::DejaVu12);
        displayDev().drawString("Display init error", 8, 16);
#if defined(DEVICE_TDECK_PRO)
        lcd.requestRefresh(true);
        lcd.serviceRefresh(true);
#endif
        while (true) delay(1000);
    }
#if defined(DEVICE_TDECK_PRO)
    lv_display_set_color_format(s_lvDisplay, LV_COLOR_FORMAT_I1);
    lv_display_set_flush_cb(s_lvDisplay, lvglFlush);
    lv_display_set_buffers(s_lvDisplay, s_drawBufMem, nullptr,
                           (uint32_t)drawBufBytes,
                           LV_DISPLAY_RENDER_MODE_FULL);
#else
#if UI_LARGE_PANEL_PROFILE
    // About 331 DPI: give the theme the real density and a readable base face
    // before any widgets exist (camillia-mt).
    lv_display_set_dpi(s_lvDisplay, 330);
    (void)lv_theme_default_init(s_lvDisplay, lv_palette_main(LV_PALETTE_BLUE),
                                lv_palette_main(LV_PALETTE_RED), LV_THEME_DEFAULT_DARK,
                                &lv_font_montserrat_24);
#endif
#if UI_COORD_SCALE > 1
    // The theme's own padding, scrollbars and base face, at the layout scale
    // the rest of the UI gets from hal/ui_coord_shim.h (camillia-mt).
    lv_display_set_dpi(s_lvDisplay, LV_DPI_DEF * UI_COORD_SCALE);
    (void)lv_theme_default_init(s_lvDisplay, lv_palette_main(LV_PALETTE_BLUE),
                                lv_palette_main(LV_PALETTE_RED), LV_THEME_DEFAULT_DARK,
                                &lv_font_montserrat_16);
#endif
    lv_display_set_color_format(s_lvDisplay, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(s_lvDisplay, lvglFlush);
    // Single buffer, partial render mode — same stripe-at-a-time flushing the
    // v8 lv_disp_draw_buf_t gave us. Note buf_size is in BYTES in v9.
    lv_display_set_buffers(s_lvDisplay, s_drawBufMem, nullptr,
                           (uint32_t)drawBufBytes,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
#endif
#if HAS_STATUS_STRIP
    // After the main display, so that one stays LVGL's default.
    statusStripInit(dispW, dispH);
#endif

    lv_indev_t *touchIndev = lv_indev_create();
    lv_indev_set_type(touchIndev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touchIndev, lvglTouchRead);
    lv_indev_set_display(touchIndev, s_lvDisplay);
#if TOUCH_POLL_ENABLED
    // Clicks only: a grip's press still selects and its drag still scrolls.
    lv_indev_add_event_cb(touchIndev, onTouchIndevEvent, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_indev_add_event_cb(touchIndev, onTouchIndevEvent, LV_EVENT_CLICKED, nullptr);
    lv_indev_add_event_cb(touchIndev, onTouchIndevEvent, LV_EVENT_LONG_PRESSED, nullptr);
#endif
    channelDrawerAttachTouch(touchIndev);
    quickSettingsAttachTouch(touchIndev);

#if defined(DEVICE_MESH_DECK)
    // Which LoRa module is fitted decides whether a buzzer, motor and card slot
    // exist, so it is settled before the splash plays a note. The expander keeps
    // its outputs through a CPU reset: stop a motor a restart left running.
    if (meshDeckProbePager()) (void)meshDeckMotorWrite(false);
#endif
    loadUiConfig();
#if defined(DEVICE_M9)
    // Mount the SD card before the splash, where camillia-mt's
    // loadConfigFromSd() does. The mount begins the shared SPI bus and parks
    // every chip select (radio, SD, panel); until something does, the panel
    // runs in a different state from the one it settles in once the radio
    // starts, so the splash and the interface came out differently.
    sdBegin();
#endif
    // The panel came up at the hardware default above, before any config
    // existed; now that it's loaded, honour the user's level.
    applyBrightness();
    // And the M9's keypad, which is a brightness rather than a switch. Written
    // at every boot rather than only when it changes, because it is the
    // controller that holds this value and the controller has just been power-
    // cycled along with everything else -- it comes up at its own default, not
    // at ours. That is also what makes Off survive a reboot as the user set it.
    applyKbBacklightSetting();
    drawBootSplash();   // sets the first status itself and holds, dots ticking
    playSplashStartupRiff();
    syncWifiCredsToPrefs();
    applyTimezoneFromConfig();
    bootSplashStatus("Syncing time");
#if defined(DEVICE_TDISPLAY_P4)
    p4WifiCapTxPowerInit();   // before anything starts Wi-Fi
#endif
    bootTimeNtpSync();
    // Before batteryInitAdc(), which takes the first sample: the trim has to be
    // in place for it, or boot's opening reading is the uncalibrated one.
    batterySetCalibrationTrim((int)s_cfg.battCalTrim);
    bootSplashStatus("Battery");
    batteryInitAdc();

    // The radio shares SPI with the panel, so it comes up after the display,
    // on this task, and is serviced from loop() on this task too.
    bootSplashStatus("Radio");
    s_radioReady = mcTargetInit();
    if (s_radioReady) {
        fast_rng.begin(radio_driver.getRngSeed());
        bootSplashStatus("Mesh");
        the_mesh.begin();
        gcBegin();
        mcCompanionBegin(the_mesh);
        Serial.println("MC: radio ok");
    } else {
        Serial.println("MC: radio FAILED");
    }
    // After the mesh: the GPS on/off pref is loaded by the_mesh.begin(). With no
    // radio there are no prefs, and the GPS still gives the clock and the map.
    gpsSetEnabled(s_radioReady ? the_mesh.gpsEnabled() : true);

    // Before anything can take a NodesMapFsGuard: with no mutex the guard fails,
    // and config export/import report that as "No SD card".
    if (!s_nodesMapFsMutex) s_nodesMapFsMutex = xSemaphoreCreateRecursiveMutex();

    bootSplashStatus("Starting interface");
    buildUi();
    // The UI owns the panel from here; a later progress call must not paint a
    // boot message over it.
    bootSplashStatusEnd();
    // Boot lands on the dashboard, not on chat. It is the screen that answers
    // "did this thing come up correctly" — clock, battery, conditions, and
    // whether the radio is hearing anything — which is what you want in front
    // of you the moment a device finishes starting. The Messages button is one
    // press away, and chat is built underneath either way.
    //
    // Here rather than at the end of buildUi(), so the UI rebuild (which calls
    // buildUi() too) keeps leaving you where you were instead of bouncing you
    // home every time the nav bar is toggled.
    openHomeDashboard();
#if defined(DEVICE_MESH_DECK)
    if (!s_radioReady && meshDeckRadioBusBlocked()) {
        openCfgActionMessageModal(TR("The radio does not answer: this microSD card blocks it. "
                                     "Remove the card and restart."),
                                  TR("Radio"));
    }
#endif
    onboardingBegin();
    s_lastActivityMs = millis();
    Serial.printf("[lvgl-poc] started (%dx%d)\n", displayDev().width(), displayDev().height());
    // Repeat of the boot-time report. The early copy runs before USB CDC has
    // enumerated, so on these boards it is never seen; by here the host is
    // attached and this is the first output a serial monitor reliably catches.
    logNvsHealth();
    // Which OTA slot actually booted. `pio run -t upload` always writes app0,
    // but the bootloader follows otadata — so on a device that has taken an OTA
    // update, otadata points at app1 and every subsequent local upload lands in
    // a slot that is never executed. That failure is silent and looks exactly
    // like a code change having no effect.
    if (const esp_partition_t *running = esp_ota_get_running_partition()) {
        Serial.printf("[boot] running app: %s @0x%06X (upload writes app0 @0x010000)\n",
                      running->label, (unsigned)running->address);
    }
    Serial.printf("[cfg] boot load: %s\n", s_cfgLoadReport);
    // Settings' "Device hotspot" choice outlives a reboot (persistWifiForceAp).
    {
        Preferences p;
        if (p.begin(kCmcNvsNs, /*readOnly=*/true)) {
            if (p.getBool("wifiForceAp", false)) restoreWifiForceAp();
            p.end();
        }
    }
    Serial.printf("[cfg] live: wifiSsid=\"%s\" override=%d selected=\"%s\"\n",
                  s_cfg.wifiSsid, (int)s_wifiUsingKnownOverride,
                  s_wifiSelectedSsid);

    // Last, once every subsystem the hooks touch actually exists. The boot gate
    // above runs without them on purpose: nothing is initialised that early, so
    // there is nothing to flush or shut down.
    powerInstallHooks();
    if (powerMgrConsumeLowBatteryBootNotice()) {
        // The previous session ended by itself. Say so — a device that switched
        // off on its own and says nothing about it reads as a fault.
        Serial.println("[power] previous shutdown was low battery");
        snprintf(s_cfgStatus, sizeof(s_cfgStatus),
                 "%s", TR("Device switched off last time: battery empty"));
    }
}

// ── Light-sleep power management (opt-in via isPowerSaving) ───────────────────
// While the screen is asleep we duty-cycle the CPU with light-sleep naps instead
// of busy-waiting. Every input that is allowed to wake the display is registered
// as a GPIO wake source, so the timer wake only has to be fast enough for
// scheduled TX (nodeinfo is 15 min) rather than doubling as the input-latency
// ceiling.
static bool powerSaveShouldNap() {
    return s_cfg.isPowerSaving
        && s_screenAsleep                 // only after screen-off inactivity
        // A nap is up to NAP_MAX_MS (1500 ms here) and the loop cannot service
        // the blink while it is asleep, so one landing mid-pattern would stretch
        // a 60 ms blink into a second-long glow. Only the burst holds the CPU
        // up; the gap between reminders still naps, which does mean the reminder
        // cadence drifts toward the nap length while the screen is off. That is
        // the trade — holding the CPU through the idle gap too would disable
        // power saving outright for as long as anything stayed unread.
        && !kbBlinkBusy()
#if defined(DEVICE_MESH_DECK)
        && s_mdHapIdx >= s_mdHapCount     // the loop stops the motor
#endif
        // The gesture that brings any of these boards back from a dark panel is
        // a two-second hold, and the loop has to be awake to time it. Only the
        // hold itself holds the CPU up; an idle dark panel naps as before.
        && s_wakeButtonsHeld == 0
#if defined(DEVICE_TDECK_PRO)
        && !s_spaceHoldPending            // a held Space is being timed
#endif
        && WiFi.getMode() == WIFI_OFF     // light sleep + active Wi-Fi don't mix
        // MeshCore's radio driver learns of a received packet from its DIO1
        // edge interrupt, which a level-triggered light-sleep wake swallows.
        // Until that path is proven on hardware, no naps while the radio is up.
        && !s_radioReady;
}

// Lines that must bring the CPU straight back: incoming packets, plus exactly
// the inputs that are allowed to wake the display. An input that cannot wake
// the screen must not wake the CPU either — it would burn a full wake cycle and
// then go straight back to sleep with nothing to show for it. That rules out
// the four trackball direction GPIOs on every board (they pulse on every roll,
// which deliberately does not wake the display), and on T-Deck the keyboard and
// touch lines as well, per SCREEN_WAKE_FROM_*.
struct NapWakeLine { int pin; bool wakeOnHigh; };
static const NapWakeLine kNapWakeLines[] = {
#if defined(LORA_DIO1) && (LORA_DIO1 >= 0)
    { LORA_DIO1,   true  },   // SX1262 holds DIO1 high on RX-done
#endif
#if SCREEN_WAKE_FROM_KEYBOARD && defined(KB_INT) && (KB_INT >= 0)
    { KB_INT,      (KB_INT_ACTIVE_LEVEL) == HIGH },
#endif
#if SCREEN_WAKE_FROM_TOUCH && defined(TOUCH_INT) && (TOUCH_INT >= 0)
    { TOUCH_INT,   false },   // touch panel (active low)
#endif
#if defined(TBALL_CLICK) && (TBALL_CLICK >= 0)
    { TBALL_CLICK, false },   // trackball click / pager wheel press
#endif
#if defined(USER_BUTTON_PIN) && (USER_BUTTON_PIN >= 0)
    { USER_BUTTON_PIN, (USER_BUTTON_ACTIVE_LEVEL) == HIGH },
#endif
#if defined(DISPLAY_TOGGLE_BUTTON_PIN) && (DISPLAY_TOGGLE_BUTTON_PIN >= 0)
    { DISPLAY_TOGGLE_BUTTON_PIN, (DISPLAY_TOGGLE_BUTTON_ACTIVE_LEVEL) == HIGH },
#endif
#if defined(DEVICE_WIO_TRACKER_L2)
    { EXPANDER_INT, false }, // PCA9555 wake-button interrupt (active low)
#endif
#if defined(DEVICE_TDISPLAY_P4)
    { TDISPLAY_P4_EXPANDER_INT, false }, // XL9535 radio/touch IRQ (active low)
#endif
};

// Returns false if it decided not to sleep, so the caller can fall back to a
// plain delay rather than spinning.
static bool enterLightNap() {
    // Longer naps amortise the fixed entry/exit cost (PLL relock, cache
    // restore). Per-board; see NAP_MAX_MS in hal/board.h.
    static constexpr uint32_t kNapMs = NAP_MAX_MS;

    // The S3 only supports level-triggered GPIO wake in light sleep, so a line
    // that is already asserted makes esp_light_sleep_start() return instantly.
    // Spinning on that would cost more than staying awake; skip the nap until
    // the line releases. A held key is about to wake the screen anyway.
    for (const NapWakeLine &w : kNapWakeLines) {
        if (digitalRead(w.pin) == (w.wakeOnHigh ? HIGH : LOW)) return false;
    }

    const uint32_t napMs = kNapMs;

    // gpio_wakeup_enable() rewrites the line's interrupt type to a level, and
    // gpio_wakeup_disable() does not put it back. A line that also carries an
    // edge ISR (DIO1, the trackball click, touch) would then fire continuously
    // while held -- an interrupt storm the watchdog ends. Note each type now and
    // restore it after the nap (Meshtastic 2.8.3, #12508).
    constexpr size_t kWakeLineCount = sizeof(kNapWakeLines) / sizeof(kNapWakeLines[0]);
    uint8_t savedIntrType[kWakeLineCount];
    for (size_t i = 0; i < kWakeLineCount; i++) {
        savedIntrType[i] = (uint8_t)::GPIO.pin[kNapWakeLines[i].pin].int_type;
    }
    for (const NapWakeLine &w : kNapWakeLines) {
        gpio_wakeup_enable((gpio_num_t)w.pin,
                           w.wakeOnHigh ? GPIO_INTR_HIGH_LEVEL : GPIO_INTR_LOW_LEVEL);
    }
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup((uint64_t)napMs * 1000ULL);
    esp_light_sleep_start();

    // Leave the lines unarmed while awake so an ordinary keypress isn't also
    // sitting as a pending wake source.
    for (const NapWakeLine &w : kNapWakeLines) {
        gpio_wakeup_disable((gpio_num_t)w.pin);
    }
    for (size_t i = 0; i < kWakeLineCount; i++) {
        gpio_set_intr_type((gpio_num_t)kNapWakeLines[i].pin,
                           (gpio_int_type_t)savedIntrType[i]);
    }
    return true;
}

// ── Low-battery hooks ────────────────────────────────────────────────────────
// power_mgr owns the decision; these are the machinery it drives. Kept here
// rather than inside that module so it stays free of the UI, the radio and the
// storage layer.

static void powerHookFlushPersistence() {
    // The clean shutdown path that has never existed. A brownout loses whatever
    // the debounced writers are still holding; this is what makes a low-battery
    // stop lose no more than a deliberate reboot would.
    flushPersistentState();
    flushConfigIfDirty();
}

static void powerHookShedLoads() {
    // Ordered by how much each one costs and how little it is missed. The LoRa
    // radio is deliberately left receiving: a node that is still listening is
    // still useful to the mesh, and silencing it is the last thing worth doing.
    //
    // Nothing here writes to config. These are emergency measures for this run
    // down, not settings the user chose — a charge and a reboot restore exactly
    // what they had.
    s_powerWifiHold = true;
    webCfgStop();
    if (WiFi.getMode() != WIFI_OFF) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
    }
    displayDev().setBrightness(cfgBrightnessDuty(BRIGHTNESS_PCT_MIN));
}

static void powerHookPrepareForOff() {
    displayDev().setBrightness(0);
#if defined(DEVICE_MESH_DECK)
    (void)meshDeckMotorWrite(false);
#endif
#if defined(DEVICE_TDISPLAY_P4)
    displayDev().sleep();
    storageUnmount();
    (void)tdisplayP4IoPrepareForSleep();
#endif
}

static void powerHookShowMessage(const char *msg) {
    Serial.printf("[power] %s\n", msg ? msg : "");
}

static void powerHookTierChanged(PowerBatteryTier tier) {
#if defined(DEVICE_TDISPLAY_P4)
    // No "Battery low" popup on the P4: the status strip already says so.
    if (tier == POWER_TIER_WARN) return;
#endif
    const char *label = (tier == POWER_TIER_WARN)     ? TR("Battery low")
                      : (tier == POWER_TIER_CRITICAL) ? TR("Battery critical - shedding load")
                      : (tier == POWER_TIER_CUTOFF)   ? TR("Battery empty")
                                                      : nullptr;
    if (!label) return;
    if (s_rootScreen) openCfgActionMessageModal(label);
}

static void powerInstallHooks() {
    PowerMgrHooks hooks;
    hooks.flushPersistence = powerHookFlushPersistence;
    hooks.shedLoads        = powerHookShedLoads;
    hooks.prepareForOff    = powerHookPrepareForOff;
    hooks.showMessage      = powerHookShowMessage;
    hooks.tierChanged      = powerHookTierChanged;
    powerMgrSetHooks(hooks);
}

void loop() {
    uint32_t now = millis();
    // Fixed for the whole pass, so the profiler can measure the whole pass.
    // Kept separate from `now`, which is deliberately re-read further down.
    const uint32_t loopStartMs = now;
    // Cleared here rather than in loopPhaseReport(), which several early
    // returns below skip entirely. Reset at the end, those passes carried their
    // phase time into the next one and the measured total could then exceed the
    // iteration it claimed to describe -- 3875ms "in phases" of a 2257ms pass.
    loopPhaseBeginPass();
#if HAS_HAPTIC
    // First, ahead of every early return below: a Long buzz loops on the chip
    // until this stops it.
    LOOP_PHASE("haptic", hapticService());
#endif

    // Sample loop-iteration rate once per second as a lightweight CPU-activity
    // proxy for the hidden system-stats screen (no direct CPU-load counter
    // exists under Arduino). Counted before the early returns below so every
    // iteration is included.
    s_loopIterations++;
    if (s_loopRateAnchorMs == 0) s_loopRateAnchorMs = now;
    if ((uint32_t)(now - s_loopRateAnchorMs) >= 1000UL) {
        s_loopsPerSec = s_loopIterations - s_loopRateAnchorCount;
        s_loopRateAnchorCount = s_loopIterations;
        s_loopRateAnchorMs = now;
    }

    if (serviceTdeckTrackballSleepHold(now)) {
        delay(5);
        return;
    }
#if defined(DEVICE_WIO_TRACKER_L2)
    if (serviceWioTrackerL2WakeButton(now)) {
        delay(5);
        return;
    }
#endif
    if (pollUserButton(now)) {
        delay(5);
        return;
    }
#if defined(DEVICE_MESH_DECK)
    // Front buttons live on an I2C expander, so they need polling. Kept out of
    // the key path on purpose — see meshDeckPollButtons().
    LOOP_PHASE("md:buttons", meshDeckPollButtons());
#endif
    LOOP_PHASE("kbblink", serviceKbBlink());
    LOOP_PHASE("kb:light", serviceKbLightTimeout());

#if defined(DEVICE_TDISPLAY_P4)
    LOOP_PHASE("kb:orient", serviceKbLandscapeSwitch());
    LOOP_PHASE("kb:nav", serviceP4NavBar());
#endif
    LOOP_PHASE("cpuscale", serviceCpuScaling());
    LOOP_PHASE("serial", serviceSerialCommands());
    LOOP_PHASE("keys", pumpKeyboardInput());

    LOOP_PHASE("ui", processPendingUiRebuild());
    // lv_timer_handler() deliberately runs below the screen-asleep gate now —
    // there is nothing to draw with the panel in SLPIN, and its indev timer
    // would otherwise keep polling the touch controller over I2C the whole
    // time the screen is off.
    if (s_sysStatsModal) LOOP_PHASE("sysstats", refreshSysStatsModal(false));
    LOOP_PHASE("wifi", serviceWifiStation(now));
    LOOP_PHASE("webcfg", { webCfgLoop(); serviceWebApprovalPrompt(); });
    LOOP_PHASE("settings", serviceSettings(now));
    LOOP_PHASE("onboard", serviceOnboarding());
    LOOP_PHASE("quick", serviceQuickSettings());
    LOOP_PHASE("power", powerMgrService(now));
    LOOP_PHASE("cfgflush", serviceConfigFlush(now));
    // The mesh runs on this task because the radio shares its SPI bus with the
    // panel: lv_timer_handler() below and the radio never overlap. Before the
    // screen-sleep return, so receiving keeps working with the display off.
    if (s_radioReady) LOOP_PHASE("mesh", the_mesh.loop());
    if (s_radioReady) LOOP_PHASE("companion", mcCompanionLoop());
    LOOP_PHASE("gps", serviceGpsPosition(now));
    LOOP_PHASE("gpstime", serviceGpsTimeSync(now));
    const bool meshChanged = serviceMcEvents();
    LOOP_PHASE("global", serviceGlobalChannel());
    LOOP_PHASE("timesync", serviceAutoTimeSync(now));
    LOOP_PHASE("emoji:rpt", serviceEmojiPickerRepeat(now));

    // Refreshed on purpose: the screen-timeout comparisons below want a current
    // reading, and reusing the loop's start time here would age them by however
    // long this pass has already taken. It is no longer what the profiler
    // measures against -- see loopPhaseReport() at the end.
    now = millis();
    // Runs before the idle check below and returns early through it: while the
    // lock screen is up the panel's fate belongs to lockScreenOffSecs, not to
    // the screen timeout that put it there.
    LOOP_PHASE("lockscreen", serviceLockScreen(now));
    if (!s_screenAsleep && s_cfg.screenOnSecs > 0
        && !s_lockScreenActive
#if defined(DEVICE_TDECK_PRO)
        && !kbBlinkBusy()   // let a pulse finish before the panel sleeps
#endif
    ) {
        const uint32_t idleMs    = (uint32_t)(now - s_lastActivityMs);
        const uint32_t timeoutMs = (uint32_t)s_cfg.screenOnSecs * 1000UL;
        if (idleMs > timeoutMs) {
            Serial.printf("[screen] idle %lus (timeout %us)\n",
                          (unsigned long)(idleMs / 1000UL),
                          (unsigned)s_cfg.screenOnSecs);
            // The idle timeout lands on the lock screen too, not just a manual
            // screen-off gesture. A device left on a desk is the main way
            // anyone sees this screen.
            requestScreenOff("idle timeout");
        } else {
            // Step the backlight down for the tail of the timeout. Skipped
            // entirely when the timeout is shorter than the dim window — there
            // is no useful warning in dimming immediately on going idle.
            const bool wantDim = (timeoutMs > kPreSleepDimMs)
                              && (idleMs > timeoutMs - kPreSleepDimMs);
            if (wantDim != s_preSleepDimmed) {
                s_preSleepDimmed = wantDim;
                if (wantDim) {
                    const uint8_t full = cfgBrightnessDuty(s_cfg.brightness);
                    uint8_t dim = (uint8_t)((uint32_t)full * kPreSleepDimPct / 100U);
                    if (dim == 0) dim = 1;   // 0 reads as "off", not "dim"
                    displayDev().setBrightness(dim);
                } else {
                    applyBrightness();       // any activity restores full level
                }
            }
        }
    }

    if (s_screenAsleep) {
#if defined(DEVICE_TDECK_PRO)
        // The sleeping panel keeps the clock overlay; repaint it each minute.
        serviceTdeckProSleepClock();
#endif
        // The touch poll normally rides on LVGL's indev timer, which no longer
        // runs here — without this, a tap could not wake the display.
        LOOP_PHASE("touchwake", serviceTouchWakeWhileAsleep());
        if (!powerSaveShouldNap() || !enterLightNap()) delay(5);
        return;   // loop re-enters and polls input/RX/announces on wake
    }
    LOOP_PHASE("map", serviceNodeLocateLiveMap(now));

    // The refresh helpers below all dirty-check internally, but running them
    // ~200x a second still burns a pile of comparisons per pass for a UI that
    // only needs ~30 fps. The loop itself stays fast — T-Deck's keyboard needs
    // a sub-12 ms poll cadence (see TDeckKeyboard::readKey) — so gate the
    // redraw work rather than slowing the loop.
    //
    // meshChanged is latched across skipped passes: it is recomputed every
    // iteration, so a packet landing between ticks would otherwise be dropped
    // before the views that take it as a force flag ever saw it.
    static uint32_t s_lastUiTickMs = 0;
    static bool s_meshChangedPending = false;
    if (meshChanged) s_meshChangedPending = true;

    // Forced on a wake pass so the panel gets a full repaint before the
    // backlight comes up, rather than briefly showing the pre-sleep frame the
    // controller held across SLPIN/SLPOUT.
    // Everything in the refresh block below is invisible while the lock screen
    // is up — it is an opaque, full-panel overlay — and any refresher that
    // created a new root-screen child would create it *above* that overlay.
    // So the lock screen's own repaint runs instead, and lv_timer_handler()
    // further down still runs either way, which is what puts it on the panel.
    if (s_lockScreenActive) {
        serviceTdeckProSleepClock();
    } else
    if ((uint32_t)(now - s_lastUiTickMs) >= kUiRefreshTickMs || s_backlightPendingOn) {
        s_lastUiTickMs = now;
        const bool meshDirty = s_meshChangedPending;
        s_meshChangedPending = false;

        // Timed with explicit calls rather than LOOP_PHASE(): this block
        // contains preprocessor directives, and those cannot legally appear
        // inside a macro argument.
        const uint32_t uiPhaseStartMs = millis();
        refreshHeaderTime(false);
        refreshHeaderStatus(meshDirty);
        refreshHomeDashboard(meshDirty);
        refreshDmTabs();
        serviceActiveChannelRead();
        refreshChannelGlow(false);
        refreshChatView(false);
        refreshContactScreens();
        loopPhaseNote("ui:refresh", millis() - uiPhaseStartMs);
    }

    // Runs after the refresh block so the flush carries this pass's updates,
    // and serviceBacklightWake() below only ever lights a panel that has
    // already been repainted.
    LOOP_PHASE("lvgl", lv_timer_handler());
#if defined(DEVICE_TDECK_PRO)
    if (einkRefreshDueNow()) LOOP_PHASE("eink", lcd.serviceRefresh());
#endif
    LOOP_PHASE("backlight", serviceBacklightWake());

    // Whole-iteration cost, and the periodic report. Placed before the delay so
    // the fixed 5 ms pace is not counted as work.
    //
    // Measured from loopStartMs rather than `now`, which is re-read part way
    // down for the screen-timeout checks.
    loopPhaseReport(millis(), millis() - loopStartMs);

    delay(5);
}

