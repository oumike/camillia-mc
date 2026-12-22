# Wio Tracker L2 Port Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ship camillia-mc on the Seeed Wio Tracker L2 as a touch-only
standalone MeshCore messenger with alert sounds. It is a second release
board next to `tdeck`.

**Architecture:**
- **Board layer:** copy camillia-mt's board files; add a Wio arm to
  `src/mc/mc_target.*` with wadamesh's radio wiring.
- **Touch UI:** carry camillia-mt's `UI_TOUCH_ONLY_PROFILE` paths and LVGL
  `lv_keyboard` on-screen keyboard onto camillia-mc's matching screens.
- **Audio:** carry camillia-mt's ES8311 alert path.
- **T-Deck:** every change is behind `DEVICE_WIO_TRACKER_L2` or
  `UI_TOUCH_ONLY_PROFILE`, so `tdeck` behaves as before.

**Tech Stack:**
- ESP32-S3, Arduino core via `espressif32@7.0.1`, PlatformIO;
- LVGL 9.5.0;
- LovyanGFX 1.2.27 (this env only);
- meshcomod;
- Adafruit ADS1X15 2.6.2;
- arduino-audio-driver v0.3.0;
- Unity host tests (`pio test -e native`).

**Spec:** `docs/superpowers/specs/2026-12-21-wio-tracker-l2-design.md`

**Reference sources** (read-only, cite in file headers):
- `CMT` = `/Volumes/T7Shield/Projects/camillia/camillia-mt`
- `WADA` = `/Volumes/T7Shield/Projects/wadamesh`

## Global Constraints

- Env name `wio-tracker-l2`, build flag `-DDEVICE_WIO_TRACKER_L2=1`, release
  slug `wio-tracker-l2`.
- LovyanGFX `1.2.27` in this env only; `tdeck` stays on `1.2.35`.
- Partition table: `CMT/partitions_16mb_wio.csv`, copied verbatim.
- SX1262 (from `WADA/platformio.ini` `[env:wio_tracker_l2_companion_radio_touch]`):
  - pins: NSS 21, RESET 7, DIO1 9, BUSY 8, SCLK 4, MISO 5, MOSI 6;
  - `SX126X_DIO2_AS_RF_SWITCH=true`, `SX126X_DIO3_TCXO_VOLTAGE=1.8f`,
    `SX126X_CURRENT_LIMIT=140`, `SX126X_RX_BOOSTED_GAIN=1`;
  - the radio uses its own `SPIClass(FSPI)`.
- I2C is SDA 47, SCL 48 (`PIN_BOARD_SDA`/`PIN_BOARD_SCL`).
- The I/O expander comes up once, before the display and the radio.
- Audio: arduino-audio-driver `v0.3.0` plus `tools/patch_audio_driver_codecs.py`
  from CMT.
- Never `nvs_flash_erase`. meshcomod headers only inside `src/mc/`. No flashing.
- Every copied file gets an SPDX header and an "Adapted from camillia-mt
  `<path>`" (or wadamesh) line.
- Commits:
  - on `next/2026-12-20`, signed off (`-s`), with the Copilot co-author
    trailer;
  - committed by path. Never commit the TEMP demo code (`src/mc/mc_demo.h` and
    the `CMC_DEMO_SHOTS` blocks) or another agent's uncommitted files.
- Out of scope: the microphone, the BLE keyboard, spellcheck, any screen
  camillia-mc lacks.

## Review Focus

1. **The expander doesn't answer at boot.** The radio and mesh still start, the
   log says why the screen is dark, and nothing hangs. (Task 1, step 4.)
2. **The ADS1115 stops answering.** A battery read gives up within 25 ms and
   reports "unknown"; the UI never freezes. (Task 3, step 1.)
3. **Typing on the on-screen keyboard past the compose limit** (160 bytes, or
   `160 - (name + 2)` on a channel). Input stops at the same whole-UTF-8
   character the physical keyboard stops at, including when an emoji would
   cross it. (Task 5, step 1.)
4. **A message arrives while the keyboard is up.** The chat list redraws
   without closing the keyboard or losing typed text. (Task 5, step 5.)
5. **The speaker amp is left on.** The PA rail is enabled only around a sound
   and switched off after it, so it doesn't drain the battery in standby.
   (Task 4, step 3.)

## Verification used throughout

- `pio test -e native`: all suites pass.
- `pio run -e wio-tracker-l2`: SUCCESS (from Task 2 on).
- `pio run -e tdeck`: SUCCESS. Record its `Flash: ... used N bytes` line as the
  baseline before Task 1. After any UI task, `git diff` must show every new
  line inside a `UI_TOUCH_ONLY_PROFILE` or `DEVICE_WIO_TRACKER_L2` block.
- `python3 tools/pr_guidelines.py origin/main HEAD`: passes.

---

### Task 1: Board files, env and bring-up

**Files:**
- Create (copy from CMT, add the provenance line):
  - `src/hal/hw_wio_tracker_l2.h`
  - `src/hal/xl9555.h`, `src/hal/xl9555.cpp`
  - `src/hal/wio_tracker_l2_io.h`, `src/hal/wio_tracker_l2_io.cpp`
  - `boards/wio-tracker-l2.json`
  - `partitions_16mb_wio.csv`
  - `tools/patch_audio_driver_codecs.py`
- Modify:
  - `platformio.ini` (new `[env:wio-tracker-l2]`);
  - `src/main_lvgl.cpp` (expander bring-up and wake button);
  - `src/hal/board.h`, `src/hal/display.h`, `src/config.h`,
    `src/storage.cpp`: diff each Wio arm against CMT and fix any drift.
- Test: `test/test_flash_layout/test_main.cpp`

**Interfaces:**
- Produces (from CMT's `wio_tracker_l2_io.h`, unchanged):
  - `bool wioTrackerL2IoBegin()` and `bool wioTrackerL2IoReady()`;
  - `bool wioTrackerL2IoSetAudioPaPower(bool)`;
  - `bool wioTrackerL2IoReadWakeButton(bool&)`;
  - the rest of CMT's setters.
- Produces: `bool serviceWioTrackerL2WakeButton(uint32_t now)` in
  `main_lvgl.cpp`, as in CMT.

- [x] **Step 1: Write the failing test.** Add `test_wio_table_ota_slots` to
  `test/test_flash_layout/test_main.cpp`:
  - build `FlashLayoutParts` with `ota0 = app(kOta0, 0x10000, 0x600000)`,
    `ota1 = app(kOta1, 0x610000, 0x600000)`, `running = ota0`;
  - assert the OTA path accepts it with the same call `camilliaTable()`'s
    test uses;
  - assert a 0x5F0000-byte image fits and a 0x600001-byte image is refused, if
    the helper exposes a size check.
- [x] **Step 2:** Run `pio test -e native -f test_flash_layout`.
  - Expected: PASS if `flash_layout` is table-agnostic. In that case keep the
    test as a regression pin and note it in the commit.
  - If it fails, fix `src/flash_layout.*` minimally to accept any ota_0/ota_1
    pair.
- [x] **Step 3: Add `[env:wio-tracker-l2]`.** Start from `[env:tdeck]` and
  change it to match CMT's Wio env:
  - `board = wio-tracker-l2`, `upload_speed = 921600`,
    `board_build.partitions = partitions_16mb_wio.csv`;
  - add `pre:tools/patch_audio_driver_codecs.py` to `extra_scripts`;
  - in `build_flags`, replace `-DDEVICE_TDECK`, `LILYGO_TDECK` and every
    T-Deck pin with `-DDEVICE_WIO_TRACKER_L2=1`, the radio flags from Global
    Constraints, `PIN_BOARD_SDA=47` and `PIN_BOARD_SCL=48`. Take `PIN_USER_BTN`
    from `hw_wio_tracker_l2.h`.
  - `lib_deps`: LovyanGFX `1.2.27`, `adafruit/Adafruit ADS1X15@2.6.2`,
    `adafruit/Adafruit BusIO@1.17.4`, and
    `https://github.com/pschatzmann/arduino-audio-driver/archive/v0.3.0.zip`
    on top of `mc_common`.
  - `build_src_filter`: tdeck's list minus `keyboard.cpp` if CMT's Wio env
    omits the T-Deck keyboard driver (it keeps it; copy CMT), plus
    `+<hal/xl9555.cpp>` and `+<hal/wio_tracker_l2_io.cpp>`.
  - Copy CMT's comment about LovyanGFX 1.2.27 and the partition table.
- [x] **Step 4: Bring-up in `src/main_lvgl.cpp`.** Copy CMT's three Wio blocks:
  - the include;
  - `wioTrackerL2IoBegin()` before `lcd.init()`, logging
    `[wio-l2-io] initialization failed; display may remain unavailable` and
    carrying on when it fails (Review Focus 1);
  - the wake-button service in `loop()`.

  Keep CMT's order: LP5814 backlight before GT911, then `Wire.end()`/`Wire.begin(47, 48)`.
- [x] **Step 5:** Run `pio run -e wio-tracker-l2`.
  - Expected: it compiles up to link. Missing `mc_target` Wio symbols are fine
    here; Task 2 adds them.
  - If the link fails only there, commit Tasks 1 and 2 together.
- [x] **Step 6:** Run `pio test -e native` and `pio run -e tdeck`. Expected:
  PASS, and tdeck flash equals the baseline.
- [x] **Step 7: Commit** by path: "Wio Tracker L2: board files, partition
  table and build env".

  > Executor note: committed as 12dbb66.
  > Rulings: tests live in `test_flash_layout.cpp` (no size helper);
  > `serviceWioTrackerL2WakeButton` sits in `05_sleep_lock.inc` as in CMT;
  > T-Deck-only calls are guarded `DEVICE_TDECK`; the Wio env adds
  > `-I…/libraries/FS/src` because `SD_MMC.h` hides its `FS.h` include from
  > the deep+ LDF.

### Task 2: MeshCore radio wiring

**Files:**
- Modify: `src/mc/mc_target.h`, `src/mc/mc_target.cpp`. Add Wio arms; leave the
  T-Deck and CardputerZero arms as they are.

**Interfaces:**
- Consumes: `wioTrackerL2IoReady()` (Task 1).
- Produces:
  - `McBoard::getManufacturerName()` returns `"Seeed Wio Tracker L2"`;
  - `SPIClass* mcRadioSPI()` returns the FSPI instance;
  - `bool mcTargetInit()` and `mesh::LocalIdentity mcNewIdentity()`, with
    unchanged signatures.

- [x] **Step 1: `mc_target.cpp` Wio arm.**
  - `static SPIClass radioSpi(FSPI);` and
    `RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, radioSpi);`
    (from `WADA/variants/wio_tracker_l2/target.cpp`).
  - `McBoard::begin()` calls `ESP32Board::begin()` and nothing T-Deck-specific
    (no `PIN_PERF_POWERON`).
  - `mcTargetInit()` sets NSS high, `radioSpi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI)`,
    then `radio.std_init(&radioSpi)`.
- [x] **Step 2: Battery.** `McBoard::getBattMilliVolts()` returns
  `(uint16_t)(batteryReadVoltage() * 1000)` (existing `battery_util.h`; its Wio
  arm already reads the ADS1115).
- [x] **Step 3:** Run `pio run -e wio-tracker-l2` and `pio run -e tdeck`.
  Expected: both SUCCESS.
- [x] **Step 4: Commit:** "Wio Tracker L2: MeshCore radio on its own SPI bus".

  > Executor note: `getBattMilliVolts()` clamps a non-positive reading to 0. The
  > radio's SPIClass is `FSPI`, begun in `mcTargetInit()` with NSS held high first.

### Task 3: Battery read with a timeout

**Files:**
- Modify: `src/battery_util.cpp` (Wio arm only).

**Interfaces:**
- Produces: no new names. `batteryReadVoltage()` and `batteryReadVoltageNow()`
  keep their signatures, and return the last good reading (0 before the first
  one) instead of blocking.

- [x] **Step 1: Bound every ADS1115 read (Review Focus 2).**
  - Replace each `readADC_SingleEnded()` with `startADCReading()`, then poll
    `conversionComplete()` until `millis()` passes a 25 ms deadline.
  - On timeout:
    - set `sWioTrackerL2AdsReady = false`;
    - schedule a re-probe after `kWioTrackerL2AdsRetryBackoffMs`;
    - return the last good reading;
    - log `[batt] ads1115 timeout` once per backoff.
- [x] **Step 2:** `pio run -e wio-tracker-l2`. Expected: SUCCESS.
- [x] **Step 3:** Rebuild both envs. Expected: SUCCESS.
- [x] **Step 4: Commit:** "Wio Tracker L2: bounded ADS1115 battery reads".

  > Executor note: every read is one single-shot conversion polled for up to
  > 25 ms (`kWioTrackerL2AdsConversionTimeoutMs`); on timeout the reader backs off,
  > turns the sense line off and returns the last good value.

### Task 4: Alert sounds through the ES8311

**Files:**
- Modify: `src/ui/02_theme_alerts.inc`, `src/main_lvgl.cpp` (the
  `<AudioBoard.h>` and `<driver/i2s.h>` includes as in CMT lines 136–143).

**Interfaces:**
- Consumes: `wioTrackerL2IoSetAudioPaPower(bool)` (Task 1); `AUDIO_CODEC_ADDR`,
  `AUDIO_DAC_I2S_*`, `AUDIO_AMP_SETTLE_MS` (from `hw_wio_tracker_l2.h`).
- Produces: the existing alert-sound entry points now play on Wio. There are
  no new names.

- [x] **Step 1: Port the audio arms.** Copy CMT's `02_theme_alerts.inc` arms
  for `DEVICE_WIO_TRACKER_L2`:
  - the `audio_driver::AudioBoard` with `AudioDriverES8311` and its init;
  - the I2S setup;
  - `setI2CAddress(AUDIO_CODEC_ADDR)`.

  Map them onto camillia-mc's alert functions, which today call the T-Deck I2S
  path.
- [x] **Step 2:** `pio run -e wio-tracker-l2` and `pio run -e tdeck`.
  Expected: SUCCESS; tdeck flash at the baseline.
- [x] **Step 3: Power the amp only for a sound (Review Focus 5).**
  - Before a sound: `wioTrackerL2IoSetAudioPaPower(true)`, then wait
    `AUDIO_AMP_SETTLE_MS`.
  - After the last sample has been written: `wioTrackerL2IoSetAudioPaPower(false)`.
  - On boot, the PA is off.
  - Follow CMT's pattern, and confirm by reading the code path that no return
    leaves it on.
- [x] **Step 4: Commit:** "Wio Tracker L2: alert sounds on the ES8311".

  > Executor note: the T-Deck I2S tone path is wrapped in `#if defined(DEVICE_TDECK)`; the Wio
  > arm is CMT's ES8311 path only (Pager, P4 and Tanmatsu arms stripped). The amp is
  > off at boot, turned on only by a sound's start and off again at its stop.

### Task 5: On-screen keyboard in compose

**Files:**
- Modify: `src/ui/07_compose.inc`, `src/ui/01_core.inc` (state pointers as in
  CMT).

**Interfaces:**
- Consumes: `composeTextCap()` and `mcUtf8Cap(const char*, size_t)` (existing).
- Produces:
  - `static lv_obj_t *s_composeKeyboard` (under `UI_TOUCH_ONLY_PROFILE`);
  - `static void composeKeyboardCapInsert(lv_event_t *e)`.

- [x] **Step 1: Hold compose to its byte cap (Review Focus 3).**
  - In `composeKeyboardCapInsert`, on `LV_EVENT_INSERT`, read the pending
    insert with `lv_event_get_param` and the current text.
  - If the current text plus the insert would exceed `composeTextCap()`
    bytes, replace the insert with its longest whole-UTF-8 prefix that fits
    (`mcUtf8Cap`), or with `""` (`lv_textarea_set_insert_replace`).
  - Reuse the existing physical-keyboard cap function if one exists, so there
    is one rule.
- [x] **Step 2: Host test for the cap rule.** If step 1's prefix logic is new
  code, put it in a pure helper,
  `size_t mcUtf8InsertFits(size_t curLen, const char *ins, size_t cap)` in
  `src/mc/mc_store.{h,cpp}` next to `mcUtf8Cap`, and add to
  `test/test_mc_store/test_main.cpp`:
  - `curLen=158, ins="ab", cap=160` → `2`;
  - `curLen=159, ins="ab", cap=160` → `1`;
  - `curLen=157, ins="\U0001F600"` (4 bytes), `cap=160` → `0`;
  - `curLen=156`, the same emoji → `4`.

  Run `pio test -e native -f test_mc_store`: FAIL first, then PASS after the
  helper exists.
- [x] **Step 3: Build the keyboard.** Port CMT `07_compose.inc`'s
  `UI_TOUCH_ONLY_PROFILE` blocks (CMT lines ~1397–2231):
  - `lv_keyboard_create(s_composeModal)`, bound to `s_composeInput`;
  - its OK/close events map to camillia-mc's send/cancel;
  - the layout CMT uses at 320x240 (`UI_EDGE_TO_EDGE_TEXT_ENTRY`).

  The emoji button (shrunk earlier this session) keeps working above the
  keyboard. Repeater commands use the same composer and get the keyboard too.
- [x] **Step 4:** `pio run -e wio-tracker-l2` and `pio run -e tdeck`.
  Expected: SUCCESS; tdeck flash at the baseline.
- [x] **Step 5: Survive redraws (Review Focus 4).**
  - Check every path that cleans or rebuilds the chat or DM list while compose
    is open (incoming-message refresh in `29_chat_view.inc` and `21_dm.inc`).
  - None may delete `s_composeModal` or its children. If one does, defer it
    the way CMT's `s_dmRefreshPending` does, and note it in the commit.
- [x] **Step 6: Commit:** "Touch-only: on-screen keyboard in compose".

  > Executor notes: the cap rule is `mcUtf8InsertFits()` in `mc_store`, host-tested
  > by `test_utf8_insert_fits`. The touch compose is its own
  > `composeBuildTouchModal()`: one 44 px input line, the error line and count in one
  > meta row, and only CMT's edge-to-edge keyboard branch (P4, CrowPanel and
  > large-panel branches dropped; Wio has no physical keyboard, so
  > `keyboardAttached()`/`keyboardYieldSlack` are dropped too). The cap-insert hook
  > also drops "\\n". Step 5: list refreshes clean only their list containers and the
  > compose modal hangs off the root screen, so no deferral was needed.

### Task 6: On-screen keyboard in channel and settings text

**Files:**
- Modify: `src/ui/10_cfg_channels.inc` (`s_chanTextInput`),
  `src/ui/22_settings.inc` (`s_setTextInput`).

**Interfaces:**
- Produces: `s_chanTextKeyboard` and `s_setTextKeyboard` (under
  `UI_TOUCH_ONLY_PROFILE`).

- [x] **Step 1: Port the keyboards.**
  - Channel: CMT `10_cfg_channels.inc` around line 1316 (`s_chanTextKeyboard`).
  - Settings: CMT `11_cfg_modals_system.inc` around line 1270 and
    `12_cfg_beacon_lang.inc` around line 2059. CMT gives each text setting its
    own modal; camillia-mc has one shared settings text modal, so build one
    keyboard there.
  - Password-type settings (Wi-Fi, repeater login) keep their masking.
  - Each modal's existing `max_length` stays in force.
- [x] **Step 2:** Build both envs. Expected: SUCCESS; tdeck at the baseline.
- [x] **Step 3: Commit:** "Touch-only: on-screen keyboard for channel and
  settings text".

  > Executor notes: both modals share `appendTouchTextEntry()` (07_compose.inc), a
  > Cancel/OK row plus a keyboard whose OK/hide keys commit/cancel. The channel
  > key field's '=' button is a T-Deck aid and is skipped on touch (the keyboard has
  > '='). Build: wio-tracker-l2 Flash 5060693 / RAM 96240; tdeck Flash 5107733,
  > +3740 over the 5103993 baseline, all from other uncommitted work in the tree
  > (About QR, PNG screenshot); every Task 6 line is under `UI_TOUCH_ONLY_PROFILE`.

### Task 7: Touch-only paths on the remaining screens

**Files:**
- Modify (touch-only blocks only):
  - shared with CMT: `src/ui/01_core.inc`, `04_power_header.inc`,
    `05_sleep_lock.inc`, `21_dm.inc`, `24_keyboard.inc`,
    `26_header_channels.inc`;
  - camillia-mc-only: `15_contacts.inc`, `31_repeater_room.inc`,
    `32_tools.inc`, and the repeats-heard list.

- [x] **Step 1: Port the shared screens.** For each file, port CMT's
  `UI_TOUCH_ONLY_PROFILE` blocks that apply to code camillia-mc has. List
  every dropped block (Meshtastic-only screen) for the PR description.
- [x] **Step 2: Touch paths for camillia-mc-only screens.**
  - Find every action reachable only by a key (`grep` the key handlers in
    these files).
  - Give each a touch path: a tap or long-press on the row, or a button in the
    nav bar, styled like the CMT equivalent.
  - Examples: opening repeats-heard (Enter on own message), Tools shortcuts,
    contact actions.
- [x] **Step 3: Sleep and lock.**
  - `05_sleep_lock.inc`: the wake source is the expander wake button and
    GPIO0.
  - `SCREEN_WAKE_FROM_TOUCH 0` is honoured, as in CMT.
- [x] **Step 4:** Build both envs. Expected: SUCCESS; tdeck at the baseline.
- [x] **Step 5: Commit:** "Touch-only: remaining screens for the Wio Tracker
  L2". Split it by screen if the diff runs past ~400 lines.

  > Executor: most CMT blocks did not apply because camillia-mc already has the nav bar, buildSecondaryHeader/secondaryHeaderBtn and its own touch handlers. Ported: bottomNavEnabled() on touch, appendHeltecCloseX (pick menu, channel actions, map), and secondary-header buttons for Contacts (Repeaters/Map/GPS), Repeater admin (Command/Status/Neighbours/Log in), Discovery (Scan again) and DM (Write), plus touch wording for the hints. Dropped CMT blocks: 24_keyboard key remaps (590, 1895, 1919, 2581, 3295, 3798, 3804; the Wio has no keyboard); 21_dm (CMT's Meshtastic DM screen); s_adminKeyboard, NODES_KEYBOARD_TOP_BUTTONS and the DM row-press deferral (CMT-only screens); the 26 header gps/wifi labels and selector caret (CMT-only header fields); the 05_sleep_lock touch action-button branch (uses CMT-only functions; GPIO0 keeps camillia-mc's behaviour); channelColumnDocked (absent in camillia-mc). New TR() strings are untranslated (warnings only).

### Task 8: Release, OTA and docs

**Files:**
- Modify: `RELEASE_ENVS`, `src/ota_update.cpp`, `.github/workflows/release.yml`,
  `scripts/build-upload-monitor.sh`, `docs/HARDWARE.md`, `docs/BUILD.md`,
  `docs/USE.md`, `RELEASE_NOTES.md`.

**Interfaces:**
- Produces: `otaCurrentDeviceAssetSlug()` returns `"wio-tracker-l2"` under
  `DEVICE_WIO_TRACKER_L2`.

- [x] **Step 1:** Add `wio-tracker-l2` on its own line in `RELEASE_ENVS`. Add
  the `#elif defined(DEVICE_WIO_TRACKER_L2)` arm in `ota_update.cpp`.
- [x] **Step 2:** Run `./scripts/release.sh --check-targets`. Expected: it
  lists `wio-tracker-l2 -> wio-tracker-l2` and prints `Release target contract OK.`
- [x] **Step 3:** In `release.yml`, add `pio pkg install -e wio-tracker-l2` to
  the "Install device frameworks" step. In `build-upload-monitor.sh`, add
  `--wio` and the board name.
- [x] **Step 4: Docs.**
  - `HARDWARE.md`: the board, its pin sources and what's untested.
  - `BUILD.md`: the env, the partition table, the LovyanGFX pin, and the OTA
    and Launcher notes (no field units yet, so no migration).
  - `USE.md`: a short "On the Wio Tracker L2" section on the on-screen
    keyboard, the wake button and touch navigation.
  - `RELEASE_NOTES.md`: "New board, untested on hardware until confirmed."
- [x] **Step 5: Full verification.** Run `pio test -e native`, `pio run -e tdeck`,
  `pio run -e wio-tracker-l2`, `python3 tools/flash_headroom.py --min-free 65536 --require-all`,
  and `python3 tools/pr_guidelines.py origin/main HEAD`. Expected: all pass.
- [x] **Step 6: Commit:** "Wio Tracker L2: release target, OTA slug and docs".

  > Executor: RELEASE_NOTES.md not edited — release.sh overwrites it from the PR description at every release and bakes it into the firmware, so 'new board, untested on hardware' belongs in the composite PR's Notes for release. docs/USE.md section written but left uncommitted: the file is untracked and someone else's draft. Wio flash rose ~36 KB once otaCurrentDeviceAssetSlug() returned a slug (OTA code no longer dead).
