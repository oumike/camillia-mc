# Wio Tracker L2 port: design

## Intent

Run Camillia for MeshCore on the Seeed Wio Tracker L2 as a standalone MeshCore
messenger: read, reply, and manage contacts and channels on the device itself,
with alert sounds, and without needing the phone app. It ships as a second
board next to the T-Deck Plus.

camillia-mt already runs on this board (`[env:wio-tracker-l2]`), and wadamesh
already runs MeshCore on it (`[env:wio_tracker_l2_companion_radio_touch]`).
This port combines the two: camillia-mt's board, UI and audio code with
wadamesh's MeshCore radio wiring.

## Goals

- A `wio-tracker-l2` build, listed in `RELEASE_ENVS`, that CI builds and
  releases. It publishes the merged factory image, the OTA image and its
  signature, like `tdeck`.
- Everything the T-Deck build can do, reachable by touch alone:
  - camillia-mt's on-screen keyboard for every text entry;
  - camillia-mt's touch-only layout (`UI_TOUCH_ONLY_PROFILE`) wherever
    camillia-mc's screens expect a key press.
- Alert sounds through the board's ES8311 codec and speaker, using
  camillia-mt's Wio audio path.
- Battery level, GPS, SD card and backlight work the way they do in
  camillia-mt.

## Non-goals

- The microphone (ES7243E), voice, or any audio beyond the alert sounds
  camillia-mc already plays on the T-Deck.
- camillia-mt's Bluetooth keyboard host (`ble_keyboard.cpp`). The BLE radio
  belongs to the MeshCore phone-app link.
- Features camillia-mc doesn't have on the T-Deck. The port brings the board
  up to parity; it adds no new screens.
- Other boards. Their touch-only needs are similar, but each is its own port.

## Anti-goals

- Breaking or changing the T-Deck build. Every touch-only change sits behind
  `UI_TOUCH_ONLY_PROFILE` or `DEVICE_WIO_TRACKER_L2`, so `tdeck` compiles to
  the same behaviour.
- Writing a new keyboard or touch layout. camillia-mt's code is the source; it
  gets carried over, not redesigned.
- Claiming the board works before someone has flashed it and reported back.

## Constraints

- **Hardware facts** come from camillia-mt's `src/hal/hw_wio_tracker_l2.h`,
  `wio_tracker_l2_io.{h,cpp}`, `xl9555.{h,cpp}`, `display.h` and
  `boards/wio-tracker-l2.json`. They are cited where they are copied.
  - Radio pins come from wadamesh's `[env:wio_tracker_l2_companion_radio_touch]`
    (`platformio.ini` ~line 1370) and `variants/wio_tracker_l2/target.cpp`:
    - SX1262: NSS 21, RESET 7, DIO1 9, BUSY 8, SCLK 4, MISO 5, MOSI 6.
    - DIO2 drives the RF switch; TCXO 1.8 V.
    - The radio has its own `SPIClass(FSPI)`, not the global `SPI`.
  - These agree with camillia-mt's header.
- **Display:** LovyanGFX 1.2.27 for this environment only; `Panel_NV3031B`
  first appears in that release. `tdeck` keeps 1.2.35.
- **Partitions:** camillia-mt's `partitions_16mb_wio.csv` (two 6 MB app slots,
  nvs, coredump, 3.8 MB littlefs). camillia-mc keeps identity, contacts,
  channels and history in LittleFS under `/cmc/`, which this table provides.
- **Audio:** arduino-audio-driver v0.3.0 with camillia-mt's
  `tools/patch_audio_driver_codecs.py`, which trims the library to the ES8311.
- **Repo rules** (`CLAUDE.md`):
  - meshcomod headers stay inside `src/mc/`;
  - never `nvs_flash_erase`;
  - everything read from the air, the phone app, web config or SD is
    bounds-checked;
  - no flashing unless the user asks;
  - stay interoperable with stock MeshCore and its apps.
- **Bring-up order** comes from camillia-mt's Wio notes:
  - the I/O expander (PCA9555 at 0x21) powers the LCD, touch, SD, GNSS and
    audio rails;
  - the LP5814 backlight starts before the GT911 touch controller;
  - `Wire` is restarted after GT911.
  The expander and the touch controller share the I2C bus (SDA 47, SCL 48)
  with meshcomod's `ESP32Board::begin()`.

## Approaches considered

1. **Carry over camillia-mt's touch-only code (chosen by the user).** Port
   `UI_TOUCH_ONLY_PROFILE` and the LVGL `lv_keyboard` on-screen keyboard from
   camillia-mt's screens onto camillia-mc's matching screens.
   - It reuses code that already works on this exact board and panel size.
   - Cost: careful porting across several UI fragments.
2. **Phone-app-only input.** Read on the device, send from the MeshCore app.
   - Less work, but it fails the standalone-messenger goal. Rejected.
3. **Bluetooth keyboard.** camillia-mt's BLE keyboard host.
   - It conflicts with the phone-app link and needs extra hardware. Rejected.

## How it's built (decided)

- **Board files:** copy from camillia-mt and cite it:
  - `src/hal/hw_wio_tracker_l2.h`, `src/hal/xl9555.{h,cpp}`,
    `src/hal/wio_tracker_l2_io.{h,cpp}`;
  - `boards/wio-tracker-l2.json`;
  - `partitions_16mb_wio.csv`;
  - `tools/patch_audio_driver_codecs.py`.

  `hal/board.h`, `hal/display.h`, `storage.cpp`, `battery_util.cpp` and
  `config.h` already carry Wio branches from camillia-mt; check them against
  camillia-mt and complete them.
- **Radio:** add a Wio arm to `src/mc/mc_target.{h,cpp}`:
  - wadamesh's pins, with the radio on its own FSPI bus;
  - the battery read through the ADS1115, as camillia-mt does;
  - the expander brought up before the radio if any rail it needs is gated.
  The T-Deck arm is unchanged.
- **Build:** `[env:wio-tracker-l2]` in `platformio.ini`:
  - based on `[env:tdeck]` plus camillia-mt's Wio board settings and library
    pins;
  - `-DDEVICE_WIO_TRACKER_L2=1`;
  - wadamesh's radio flags;
  - added to `RELEASE_ENVS`.
- **Touch-only UI:**
  - the on-screen keyboard on camillia-mc's three text entries:
    - chat/DM compose and repeater commands (`07_compose.inc`);
    - channel name/secret (`10_cfg_channels.inc`);
    - the shared settings text modal (`22_settings.inc`), covering the node
      name, Wi-Fi password and other text settings;
  - camillia-mt's `UI_TOUCH_ONLY_PROFILE` paths for the screens camillia-mc
    shares with it: `01_core`, `04_power_header`, `05_sleep_lock`, `21_dm`,
    `24_keyboard`, `26_header_channels` and their kin;
  - any camillia-mc-only screen (contacts, repeater/room, tools,
    repeats-heard) gets a touch path wherever it currently needs a key.
- **Audio:**
  - camillia-mt's ES8311 path in `02_theme_alerts.inc` (the
    `DEVICE_WIO_TRACKER_L2` arms);
  - the expander's audio-PA bit;
  - `AUDIO_AMP_SETTLE_MS`;
  - feeding the alert sounds camillia-mc already plays.
- **Docs:**
  - `docs/HARDWARE.md` gets the board;
  - `docs/BUILD.md` gets the env and its partition note;
  - `docs/USE.md` gets a short "On the Wio Tracker L2" section covering
    touch-only use and the keyboard.
  - The release notes must say this board is new and untested on MeshCore
    until someone confirms it.

## Calls made while writing this up

- **Where the work goes.** It lands on the current branch (`next/2026-12-20`)
  with the rest of the pending work, not in a PR of its own.
- **Battery reads get a timeout.** camillia-mt reads the ADS1115 with plain
  `readADC_SingleEnded()`, which can block forever if the chip stops
  answering. wadamesh saw this freeze the UI for 3–94 s on this board, so the
  port bounds every read.
- **OTA and release plumbing.** A Wio entry goes into:
  - `otaCurrentDeviceAssetSlug()`, which today knows only `tdeck`;
  - `release.yml`'s per-env install step;
  - any script that lists release assets.

## Left to the builder

- Order of work, and how the touch-only ports are split into commits.
- Exactly which camillia-mt `UI_TOUCH_ONLY_PROFILE` blocks apply. Take the ones
  for screens camillia-mc has, drop the ones for Meshtastic-only screens, and
  list the drops in the PR description.
- Whether the expander init lives in `mc_target.cpp`'s `McBoard::begin()` or
  the UI's board bring-up. Pick one place so it runs once, before both the
  radio and the display.
- How OTA and Launcher installs interact with the new partition table. Say so
  in `docs/BUILD.md`. There are no camillia-mc Wio units in the field yet, so
  no migration is needed.
