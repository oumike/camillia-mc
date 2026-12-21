# Camillia for Meshcore, plan 1: repo + T-Deck Plus Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Create `oumike/camillia-mc` and get the T-Deck Plus running Camillia's
UI on MeshCore through meshcomod. That covers:
- channels, chat, DMs with ACKs, contacts and the map;
- paths and adverts;
- repeater and room-server login;
- the phone-app link.

**Architecture:**
- Camillia's UI and T-Deck HAL are copied once from camillia-mt.
- Only `src/mc/` includes meshcomod headers:
  - a `BaseChatMesh` subclass (`McMesh`), modelled on wadamesh's `MyMesh`;
  - a pure-C++ message store (`McStore`), host-tested;
  - an event queue the UI drains on the LVGL task.
- The UI is rewired from camillia-mt's Meshtastic modules to `mc/`, screen by
  screen.

**Tech Stack:**
- PlatformIO, Arduino, `espressif32@7.0.1`, LVGL 9.5.0, LovyanGFX 1.2.35;
- meshcomod `core-v1.19.0`, RadioLib, rweather/Crypto, NimBLE;
- Unity (`pio test -e native`), GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-20-camillia-mc-design.md`. Until the
repo exists, it's in the session files.

**Also in this plan (added 2026-12-20 at the user's request):**
- `release.yml`, OTA signing and `scripts/release.sh`, like camillia-mt
  (Task 13);
- store submissions, last: bmorcelli's Launcher and the CardputerZero App
  Store (Task 14). The CardputerZero listing needs the CardputerZero app, so
  Task 14 only submits once that app exists; until then it prepares the
  Launcher submission and records what the CardputerZero one is waiting on.

**Not in this plan:**
- other boards;
- the website `/mc/` page;
- the CardputerZero app itself (its own plan).

Each of those gets its own plan once this one lands.

## Revisions after review (2026-12-20)

The first draft had these defects; the tasks below are already corrected.
- Task 2 checked that the identity survives a reboot, but nothing saved it
  until Task 4. The check moved to Task 4.
- Channel text shares meshcomod's 160-byte `MAX_TEXT_LEN` with the
  `"<name>: "` prefix (`BaseChatMesh::sendGroupMessage`, which truncates
  bytes and can split a UTF-8 character). Channel compose is capped at
  `160 - (strlen(name) + 2)`; DMs keep 160.
- DMs retry. `McStore` owns the attempt count and deadlines; `McMesh` resends
  with `attempt + 1` until 3 attempts, then the message is `Failed`.
- Message history is saved to the filesystem and survives a reboot.
- `McMesh`'s constructor matches meshcomod's `BaseChatMesh` (radio, ms clock,
  RNG, RTC, packet manager, tables).
- The partition table is camillia-mt's `partitions_16mb_fs.csv`, unchanged.
- When a full contact table overwrites a contact, its DM thread is dropped on
  purpose: the thread is keyed by that contact and nothing could reopen it.
- Task 5 brings screens over in slices that each build, instead of one cut.
- Host tests are their own CI job, as in the design.

## Global Constraints

- Repo `oumike/camillia-mc`, public, GPL-3.0-or-later. The product name is
  exactly **Camillia for Meshcore**.
- Checkout at `/Volumes/T7Shield/Projects/camillia/camillia-mc`, with a symlink
  at `~/Projects/camillia-mc`. Builds run on the SSD.
- Env name `tdeck`. Board settings are copied from camillia-mt `[env:tdeck]`:
  - `esp32-s3-devkitc-1`, `qio_opi`, 16 MB;
  - `ARDUINO_USB_CDC_ON_BOOT=1`, `-std=gnu++17`, `-DDEVICE_TDECK=1`.
- Pins come only from camillia-mt `src/hal/hw_tdeck.h` and wadamesh
  `variants/lilygo_tdeck/target.cpp`. Never invent pins.
- meshcomod is pinned at
  `https://github.com/ALLFATHER-BV/meshcomod.git#core-v1.19.0`, built with
  `-D MC_VENDORED_TOUCH_APP` only if we vendor wadamesh's touch-app files;
  otherwise without it.
- Only `src/mc/**` may include meshcomod headers (`Mesh.h`,
  `helpers/BaseChatMesh.h` and so on).
- Every dependency version is exact (`@x.y.z` or a commit). No `^`.
- Every new source file has an `SPDX-License-Identifier: GPL-3.0-or-later`
  header. Files copied from wadamesh keep their headers and attribution.
- Commits use `git commit -s`, with explicit paths and the trailer
  `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>`.
- **Never push and never flash** without the user saying so for that step.
  Hardware checks are "ask the user to flash and test".
- Settings (radio, UI, Wi-Fi) live in NVS/Preferences, namespace `cmc`.
  meshcomod's identity, contacts and channels live where its `DataStore`
  puts them (a SPIFFS partition).
- Message text is capped at **160 bytes** (meshcomod `MAX_TEXT_LEN`), counted
  in UTF-8 bytes. Channel text is capped at `160 - (strlen(node_name) + 2)`,
  because meshcomod sends it as `"<name>: <text>"` inside the same 160.
- The filesystem may be missing (for example when installed by bmorcelli's
  Launcher, which uses its own partition table). Boot must not fail: run with
  identity, contacts and history in RAM and say so in Settings.

## Review Focus

These are failure modes the spec implies but no task's happy-path tests
exercise. Each is pinned by a test in the task named.

1. **Unconfigured channel slot.** An all-zero `ChannelDetails` slot must never
   show as a channel or receive messages; wadamesh hit this as "#unknown"
   threads (#260). Test in Task 4 (`test_zero_slot_is_not_a_channel`).
2. **ACK never arrives.** After the retries are used up, a DM goes to `Failed`
   and never stays `Pending` forever. Test in Task 3
   (`test_ack_timeout_marks_failed`).
3. **Over-long message.** Compose stops at 160 UTF-8 bytes without cutting a
   multi-byte character in half. Test in Task 3 (`test_utf8_cap_160`).
4. **Contact table full.** When `MAX_CONTACTS` is reached, the overwrite path
   runs and the contacts list and DM threads for the evicted key don't crash
   or point at the wrong contact. Test in Task 3
   (`test_thread_survives_contact_eviction`).
5. **No clock yet** (no GPS fix, no RTC). Messages still sort in arrival
   order, and timestamp 0 shows as "--:--". Test in Task 3
   (`test_order_without_clock`).

---

### Task 1: Create the repository locally

**Files:**
- Create: `LICENSE` (copy camillia-mt's GPL-3.0 text), `README.md`, `.gitignore`
  (camillia-mt's)
- Create: `docs/superpowers/specs/2026-12-20-camillia-mc-design.md`, copied
  from the session file
- Create: `docs/superpowers/plans/2026-12-20-camillia-mc-plan-1-tdeck.md`
  (this plan)

- [ ] **Step 1:** Run `mkdir -p /Volumes/T7Shield/Projects/camillia/camillia-mc && cd $_ && git init -b main`.
- [ ] **Step 2:** Replace the empty directory with a symlink:
  `rmdir ~/Projects/camillia-mc && ln -s /Volumes/T7Shield/Projects/camillia/camillia-mc ~/Projects/camillia-mc`.
  - `rmdir` fails if the directory isn't empty. If it does, stop and ask the
    user.
- [ ] **Step 3:** Write `README.md`: title "Camillia for Meshcore", a
  one-paragraph description, the boards list (T-Deck Plus first, the others
  "coming"), and the license.
- [ ] **Step 4:** Commit:
  `git add -- LICENSE README.md .gitignore docs && git commit -s -m "Camillia for Meshcore: license, readme, design" -- LICENSE README.md .gitignore docs`.
  - Expected: one commit on `main`.
- [ ] **Step 5: Stop and ask the user.** Once they say go:
  - `gh repo create oumike/camillia-mc --public --description "Camillia for Meshcore: MeshCore firmware with the Camillia UI" --source . --push`
  - `gh label create composite`
  - This is the one direct push to `main`.
- [ ] **Step 6:** Create the working branch, `git switch -c next/<YYYY-MM-DD>`.
  Every later task commits here.
  - The draft composite PR is opened on the first push the user approves.

### Task 2: Toolchain spike, meshcomod on `espressif32@7.0.1`

**Files:**
- Create: `platformio.ini`, with `[env:tdeck]` as above plus `lib_deps`:
  - `lovyan03/LovyanGFX@1.2.35`, `lvgl/lvgl@9.5.0`;
  - meshcomod at the pin;
  - `jgromes/RadioLib@7.8.1`, `rweather/Crypto@0.4.0`;
  - `adafruit/RTClib@2.1.4`, `melopero/Melopero RV3028@1.2.0`;
  - `electroniccats/CayenneLPP@1.6.1`, `h2zero/NimBLE-Arduino@1.4.3`;
  - `stevemarple/MicroNMEA@2.0.6`, `densaugeo/base64@1.4.0`,
    `bblanchon/ArduinoJson@7.4.3`, `SPI`, `Wire`.
  - `lib_ldf_mode = deep+` (otherwise Adafruit BusIO, pulled in by RTClib,
    can't find `SPI.h`).
- Create: `lib/ed25519/`, copied from meshcomod `lib/ed25519` at the pin
  (meshcomod's `library.json` doesn't ship it; wadamesh vendors it the same way).
- Create: `src/target.h`, which meshcomod's `ESP32Board.cpp` and
  `CommonRadioPrefs.cpp` include; it pulls in `mc/mc_target.h`, which also
  declares an empty `SensorManager sensors`.
- Create: `src/mc/mc_mesh.h`, `src/mc/mc_mesh.cpp`, `src/mc/mc_target.h`,
  `src/mc/mc_target.cpp`
- Create: `src/main.cpp` (temporary spike entry)
- Copy: camillia-mt's `partitions_16mb_fs.csv`, unchanged. It is camillia-mt's
  16 MB layout with a 3.3 MB `spiffs`-subtype data partition at 0xCB0000,
  already used by camillia-mt's Heltec boards.

**Interfaces:**
- Produces `class McMesh : public BaseChatMesh`.
  - Constructor: `McMesh(mesh::Radio&, mesh::MillisecondClock&, mesh::RNG&,
    mesh::RTCClock&, mesh::PacketManager&, mesh::MeshTables&)`, matching
    `BaseChatMesh`'s protected constructor at `core-v1.19.0`.
  - Every pure virtual in `BaseChatMesh.h` is implemented:
    - stubs for now;
    - `calcFloodTimeoutMillisFor` and `calcDirectTimeoutMillisFor` use
      wadamesh `MyMesh`'s formulas.
- Produces `bool mcTargetInit()` (radio, RTC and SPI bring-up) and these
  globals: `radio_driver`, `rtc_clock`, `fast_rng`, `tables`.
  - Taken from wadamesh `variants/lilygo_tdeck/target.cpp` and `TDeckBoard.*`.
  - GT911 touch, the GPS provider and sensors are left out.
  - The `-D P_LORA_*`, `SX126X_*` and `LORA_*` flags are copied from wadamesh's
    `[env:LilyGo_TDeck_companion_radio_touch]`.

- [ ] **Step 1:** Write the files above.
  - `main.cpp`: `setup()` calls `mcTargetInit()` and `the_mesh.begin()`, then
    prints `MC: radio ok` and the first 4 bytes of `self_id.pub_key` in hex.
  - `loop()` calls `the_mesh.loop()`.
- [ ] **Step 2:** Run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 3 (if Step 2 fails):** Work through these in order and stop at the
  first that builds:
  - Fix it with a build flag or a `tools/patch_*.py` pre-script, as
    camillia-mt does.
  - Switch the env to `platformio/espressif32@6.11.0`, wadamesh's platform,
    and record the switch in the design doc's Constraints.
  - Record the cause in the commit message.
- [ ] **Step 4:** Ask the user to flash the T-Deck Plus and read the serial
  output.
  - Expected: `MC: radio ok` and a pubkey prefix. The identity is not saved
    yet, so the prefix changes every boot; Task 4 checks that it persists.
- [ ] **Step 5:** Commit `platformio.ini partitions_16mb_fs.csv src/` with the
  message "T-Deck Plus: meshcomod links and the radio comes up".

### Task 3: `McStore`, the message history (host-tested)

**Files:**
- Create: `src/mc/mc_store.h`, `src/mc/mc_store.cpp` (no Arduino, no meshcomod
  includes)
- Create: `test/test_mc_store/test_main.cpp`
- Modify: `platformio.ini`, adding `[env:native]` with `platform = native`,
  `test_framework = unity`, `build_src_filter = +<mc/mc_store.cpp>`.

**Interfaces:**
- Produces:
  ```cpp
  enum class McAck : uint8_t { None, Pending, Acked, Failed };
  struct McThreadKey { bool is_channel; uint8_t channel_idx; uint8_t pub_prefix[6]; };
  struct McMsg { uint32_t ts; uint32_t seq; bool outgoing; McAck ack;
                 uint32_t expected_ack; uint8_t attempt; uint8_t hops;
                 char sender[32]; char text[161]; };
  struct McDue { McThreadKey key; uint32_t seq; uint8_t attempt; };  // a DM to resend
  class McStore {
   public:
    static constexpr int kMaxPerThread = 64;
    static constexpr int kMaxAttempts  = 3;
    uint32_t add(const McThreadKey&, const McMsg&);       // returns seq
    bool     onAck(uint32_t expected_ack);                // Pending -> Acked
    void     setDeadline(uint32_t seq, uint32_t deadline_ms);
    // Pending past its deadline: attempts left -> written to out for a resend
    // (caller calls rearm); none left -> Failed. Returns entries written.
    int      tick(uint32_t now_ms, McDue* out, int max_out);
    bool     rearm(uint32_t seq, uint8_t attempt, uint32_t expected_ack, uint32_t deadline_ms);
    int      count(const McThreadKey&) const;
    const McMsg* at(const McThreadKey&, int idx) const;   // 0 = oldest
    int      unread(const McThreadKey&) const;
    void     markRead(const McThreadKey&);
    void     forgetContact(const uint8_t pub_prefix[6]);  // drops that DM thread
    bool     dirty() const;                               // changed since last save
    size_t   serialize(uint8_t* out, size_t cap);         // 0 if cap too small; clears dirty
    bool     deserialize(const uint8_t* in, size_t len);  // false on a bad blob, store left empty
  };
  size_t mcUtf8Cap(const char* in, size_t max_bytes);     // byte length cut at a whole code point
  size_t mcChannelTextCap(size_t node_name_len);          // 160 - (name + ": "), floor 0
  ```
  - On load, a message that was `Pending` comes back `Failed`: its retries
    did not survive the reboot.

- [ ] **Step 1:** Write the failing tests:
  - `test_add_and_order`: three adds come back by `at()` in add order.
  - `test_ring_drops_oldest`: after `kMaxPerThread + 1` adds, `count == 64` and
    `at(0)` is the 2nd message.
  - `test_ack_pending_to_acked`: `add` with `ack=Pending` and
    `expected_ack=0xABCD`, then `onAck(0xABCD)` gives `Acked`, and
    `onAck(0xFFFF)` returns false.
  - `test_ack_timeout_retries_then_fails`: `add` with `attempt=0`,
    `setDeadline(seq, 1000)`; `tick(999)` returns 0; `tick(1000)` returns one
    `McDue` with `attempt=0`; after `rearm(seq, 1, ack2, 2000)` and
    `rearm(seq, 2, ack3, 3000)` past their deadlines, `tick(3000)` returns 0 and
    the message is `Failed`. `onAck(ack3)` then makes it `Acked` (a late ACK
    still counts).
  - `test_channel_text_cap`: `mcChannelTextCap(4) == 154`;
    `mcChannelTextCap(200) == 0`.
  - `test_serialize_roundtrip`: two threads with messages; `serialize` then
    `deserialize` into a new store gives the same counts, text and ACK
    states, except `Pending` comes back `Failed`. A truncated blob returns
    false and leaves the store empty.
  - `test_utf8_cap_160`:
    - 158 ASCII characters followed by "é" (2 bytes) gives 160;
    - 159 ASCII characters followed by "é" gives 159;
    - "🙂" repeated 41 times (164 bytes) gives 160.
  - `test_unread_and_markRead`: two incoming messages give `unread == 2`; after
    `markRead`, 0.
  - `test_thread_survives_contact_eviction`: `forgetContact(p)`, then
    `count(dmKey(p)) == 0`, and other threads are untouched.
  - `test_order_without_clock`: three adds with `ts=0` come back in add order,
    with increasing `seq`.
- [ ] **Step 2:** Run `pio test -e native -f test_mc_store`.
  - Expected: FAIL, because `McStore` isn't defined yet.
- [ ] **Step 3:** Implement `McStore` with a fixed ring per thread.
  - Up to 48 threads, allocated in PSRAM on the device and on the heap on the
    host.
  - Thread lookup is a linear scan over the thread keys.
- [ ] **Step 4:** Run `pio test -e native -f test_mc_store`.
  - Expected: PASS.
- [ ] **Step 5:** Commit with the message "McStore: message history and ACK
  states".

Note for Task 4: `McStore` is not thread-safe. The mesh task and the UI task
both touch it, so `McMesh` guards every call with one mutex, and the UI reads
through `McMesh` helpers that take it.

### Task 4: `McMesh` for real, plus the event queue

**Files:**
- Modify: `src/mc/mc_mesh.h`, `src/mc/mc_mesh.cpp`
- Create: `src/mc/mc_events.h`, `src/mc/mc_events.cpp`
- Create: `src/mc/mc_datastore.h`, `src/mc/mc_datastore.cpp`
  - Adapted from wadamesh `src/DataStore.*`: identity, contacts and channels
    on LittleFS (the `littlefs` partition, files under `/cmc/`), with an NVS
    copy of the identity for installs without a filesystem (Launcher).
- Create: `src/mc/mc_prefs.h`, `src/mc/mc_prefs.cpp`
  - NVS namespace `cmc`: node name, `freq`, `bw`, `sf`, `cr`, `tx_power`.
  - Defaults come from the env flags `LORA_FREQ`, `LORA_BW`, `LORA_SF` and
    `LORA_TX_POWER`.
- Create: `test/test_mc_channels/test_main.cpp`
- Create: `src/mc/mc_channel_util.h`, `src/mc/mc_channel_util.cpp` (pure)

**Interfaces:**
- Consumes `McStore` (Task 3).
- Produces `src/mc/mc_events.h`:
  ```cpp
  enum class McEvt : uint8_t { MsgAdded, AckChanged, ContactChanged, ContactRemoved,
                               PathChanged, LoginResult, ChannelsChanged, RadioStatus };
  struct McEvent { McEvt type; McThreadKey key; uint32_t seq; int32_t arg; };
  bool mcPostEvent(const McEvent&);   // mesh side; FreeRTOS queue, depth 32
  bool mcPollEvent(McEvent& out);     // UI side, drained on the LVGL task
  ```
- Produces this `McMesh` public API, the only things the UI calls:
  ```cpp
  bool sendChannelText(uint8_t ch_idx, const char* text);                 // McStore + sendGroupMessage
  bool sendDirectText(const uint8_t pub_prefix[6], const char* text);      // McStore Pending + sendMessage
  bool sendAdvert(bool flood);
  bool resetPath(const uint8_t pub_prefix[6]);
  int  contactCount();
  bool contactAt(int idx, ContactInfo& out);
  bool channelAt(int idx, ChannelDetails& out);                            // skips zero slots
  bool setChannel(int idx, const char* name, const char* psk_base64);      // "#tag" -> hashtag key
  bool login(const uint8_t pub_prefix[6], const char* password);           // repeater / room
  // History, read under the store mutex (copies out; never a pointer into the ring):
  int  msgCount(const McThreadKey&);
  bool msgAt(const McThreadKey&, int idx, McMsg& out);
  int  unread(const McThreadKey&);
  void markRead(const McThreadKey&);
  size_t channelTextCap();                                                 // mcChannelTextCap(our name)
  ```
- Produces in `mc_channel_util.h`:
  - `bool mcIsConfiguredSlot(const uint8_t secret[32], const char* name)`
  - `void mcHashtagSecret(const char* tag, uint8_t out[16])`, using the same
    derivation as meshcomod's hashtag channels.

- [ ] **Step 1:** Write the failing tests:
  - `test_zero_slot_is_not_a_channel`: an all-zero secret and empty name
    returns false.
  - `test_named_slot_is_channel`: a non-zero secret and name `"Public"`
    returns true.
  - `test_hashtag_secret_matches_meshcore`: `mcHashtagSecret("#test", out)`
    equals the 16-byte vector computed by meshcomod's own derivation.
    - Copy the expected bytes from running meshcomod's function once, and
      cite the file and line.
- [ ] **Step 2:** Run `pio test -e native -f test_mc_channels`.
  - Expected: FAIL.
- [ ] **Step 3:** Implement `mc_channel_util`.
- [ ] **Step 4:** Implement `McMesh`'s overrides. Each callback posts the
  matching `McEvent`:
  - `onMessageRecv`: adds a DM message to `McStore`.
  - `onChannelMessageRecv`: adds to the channel thread. The sender comes from
    the `"name: text"` prefix, as in wadamesh (`ChannelSenderSplit.h`).
  - `processAck`: calls `onAck` and posts `AckChanged`.
  - `onDiscoveredContact` and `onContactPathUpdated`: post `ContactChanged`
    and `PathChanged`.
  - `onContactOverwrite`: calls `forgetContact` and posts `ContactRemoved`.
  - `onSendTimeout`: no-op. `McMesh::loop()` calls `McStore::tick`; each
    `McDue` is resent with `sendMessage(..., attempt + 1, ...)` and `rearm`ed
    with the new `expected_ack` and `est_timeout`. Before the last attempt the
    path is reset, so it floods (the MeshCore app does the same).
  - `sendDirectText` stores the message `Pending` with `attempt=0`, then sets
    its deadline from `sendMessage`'s `est_timeout`.
  - **History persistence:** when `dirty()`, `McMesh::loop()` saves the store
    to `/cmc/history.bin` at most once every 60 s (write to `.tmp`, then
    rename), and once more before a deliberate reboot (`saveNow()`). 60 s, not
    10 s: a busy history is tens of KB, and frequent writes block the loop and
    wear flash. `begin()` loads it.
  - `onContactResponse`: login results post `LoginResult`, with `arg` 1 for ok
    and 0 for failed.
  - Use wadamesh `MyMesh.cpp` as the reference for each; copy it with
    attribution.
- [ ] **Step 5:** Run `pio test -e native` and `pio run -e tdeck`.
  - Expected: PASS and SUCCESS.
- [ ] **Step 6:** Temporary serial check, in `main.cpp`. Typing `c <text>` on
  USB serial sends it on channel 0, and received messages print as
  `RX ch0 <sender>: <text>`.
  - Ask the user to flash, then send a Public channel message from a stock
    MeshCore node or phone app and send one back.
  - Expected: both directions work.
  - Reboot: the same pubkey prefix prints (identity persisted), and
    `RX`/`TX` history lines from before the reboot are listed by a `h`
    serial command (history persisted).
- [ ] **Step 7:** Commit with the message "McMesh: channels, DMs, ACKs, adverts
  over meshcomod".

### Task 5: Bring over the Camillia shell (boots to the Camillia home screen)

**Files:**
- Copy from camillia-mt `src/`:
  - `main_lvgl.cpp`;
  - `ui/01_core.inc` through `ui/06_persistence.inc`, `13_sysstats_nav.inc`,
    `24_keyboard.inc` and `30_build_ui.inc`;
  - `hal/board.h`, `hal/display.h`, `hal/hw_tdeck.h`;
  - `keyboard.*`, `power_mgr.*`, `battery_util.*`, `storage.*`, `config.h`,
    `config_io.*`;
  - `i18n.*`, `fonts/`, `emoji_font.*`, `cjk_font.*`, `lv_conf.h`,
    `utf8_utils.h`, `ui_theme_presets.h`, `user_msg_colors.h`;
  - `tools/gen_lang_builtin.py`, `tools/gen_release_notes.py`,
    `tools/set_app_version.py`, `tools/patch_lgfx_dmadesc.py`, and the
    `lang/` files.
- Delete `src/main.cpp`. `main_lvgl.cpp` becomes the entry point and calls
  `mcTargetInit()` and `the_mesh.begin()`.
- Modify: `config.h`, keeping only the `DEVICE_TDECK` paths.
  - Other boards' `#if` branches stay in place, so later plans can re-enable
    them.
- Modify: `config_io.h`, replacing `RhinoConfig` with `McConfig`:
  - UI, display, keyboard, Wi-Fi and power fields stay;
  - radio fields are removed, because `mc_prefs` owns them;
  - every Meshtastic field goes.

**Interfaces:**
- Consumes `mcPollEvent` (Task 4), drained in the LVGL loop tick in
  `01_core.inc`.

- [ ] **Step 1:** Copy the files.
  - Remove every `#include` and call into these camillia-mt modules:
    `node_db`, `dm_mgr`, `channel_mgr`, `mesh_proto`, `mesh_radio`,
    `admin_client`, `admin_peers`, `admin_proto`, `mqtt_bridge`,
    `global_channel`, `cs_client`, `cs_proto`, `live_feed`, `mecp`,
    `wardrive_log`, `xeddsa_sig`, `ack_proof`, `key_pin`, `mesh_beacon`,
    `licensed_mode`, `community_presets`.
  - Where a removed call fed a header indicator, drop the indicator.
  - Work in slices that each build: core and theme, then header and power,
    then sleep/lock and persistence, then navigation and keyboard. Commit
    after each slice that builds.
  - A screen that a later task rewires may be reached through a temporary
    stand-in in `src/ui/mc_pending.inc` (a "coming soon" panel, or an empty
    function). Each later task deletes the stand-ins it replaces. Task 12
    checks the file is gone.
- [ ] **Step 2:** Run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 3:** Check nothing from those modules remains:
  `grep -rlE 'node_db\.h|dm_mgr\.h|channel_mgr\.h|mesh_proto\.h|mesh_radio\.h|admin_client\.h' src`.
  - Expected: no output.
- [ ] **Step 4:** Ask the user to flash.
  - Expected:
    - the Camillia home screen and theme on the T-Deck Plus;
    - keyboard and trackball move focus;
    - the header shows battery and clock;
    - the serial log still prints `MC: radio ok`.
- [ ] **Step 5:** Commit with the message "T-Deck Plus: Camillia shell on
  Camillia for Meshcore".

### Task 6: Channels (drawer, chat view, compose, channel settings)

**Files:**
- Copy: `ui/07_compose.inc`, `ui/10_cfg_channels.inc`,
  `ui/26_header_channels.inc`, `ui/29_chat_view.inc`
- Modify: the copies, wired to `McMesh::channelAt`, `setChannel`,
  `sendChannelText`, `msgCount`, `msgAt`, `unread` and `markRead`.

- [ ] **Step 1:** Rewire:
  - **Drawer and list:**
    - `channelAt(0..MAX_GROUP_CHANNELS-1)`, configured slots only;
    - unread badge from `unread(key)`.
  - **Chat view:** rows from `msgAt(key, i, msg)`, ACK glyphs for
    None/Pending/Acked/Failed, and a refresh on `MsgAdded` / `AckChanged`
    events for the open thread.
  - **Compose:**
    - the input is capped with `mcUtf8Cap(text, channelTextCap())` (DMs use
      160);
    - the counter shows the bytes left;
    - Enter calls `sendChannelText`.
  - **Channel settings:** add or edit name and key with three kinds:
    - **Public:** the default key;
    - **Hashtag:** the name starts with `#` and the key is derived;
    - **Private:** a base64 key, with paste and generate.
  - Remove Meshtastic-only fields: channel index, uplink/downlink, position
    precision, MQTT.
- [ ] **Step 2:** Run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 3:** Ask the user to flash and test with a stock MeshCore node:
  - Public chat both ways.
  - Create `#test` on both sides and chat both ways.
  - A 161-byte paste is cut at the channel cap (160 minus our name and
    `": "`), and the stock node receives it whole.
  - Reboot: the channel history is still there.
- [ ] **Step 4:** Commit with the message "Channels: drawer, chat, compose and
  channel settings on MeshCore".

### Task 7: Contacts, DMs, paths and adverts

**Files:**
- Copy: `ui/15_nodes_list_map.inc` (the list part), `ui/17_nodes_actions.inc`,
  `ui/21_dm.inc`
- Modify: the copies, wired to `contactCount`, `contactAt`, `sendDirectText`,
  `resetPath` and `sendAdvert`.

- [ ] **Step 1:** Rewire.
  - **Contacts list:**
    - name, type icon (chat, repeater, room, sensor), last-heard age;
    - hops, from `out_path_len`; show "flood" when unknown.
  - **Actions:** DM, show path, reset path, favourite, delete.
    - Remove Meshtastic actions: traceroute, remote admin, request position
      or telemetry, key pinning.
  - **DM thread:** the chat view with ACK states, using
    `McThreadKey{false, 0, prefix}`.
  - **Header menu:** add "Send advert" with two options, Zero-hop and Flood.
- [ ] **Step 2:** Run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 3:** Ask the user to flash and test with a stock MeshCore node:
  - The node appears after it adverts.
  - DM both ways; ours goes Pending, then Acked.
  - DMing a powered-off node ends in Failed.
  - Reset path, then DM again: it floods and a new path is learned.
- [ ] **Step 4:** Commit with the message "Contacts, DMs, paths and adverts on
  MeshCore".

### Task 8: Map

**Files:**
- Copy: `ui/15_nodes_list_map.inc` (the map part), `ui/16_node_locate.inc`,
  `map_tiles.h`, `gps.*`
- Modify: positions come from `ContactInfo.gps_lat` and `gps_lon` (1e6
  fixed-point). Contacts with 0/0 are hidden. Our own position comes from
  `gps.*`, and is included in adverts when the user enables "Share location".

- [ ] **Step 1:** Rewire the code, then run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 2:** Ask the user to flash.
  - Expected: a contact whose advert carries a location shows on the map, and
    Locate points at it.
- [ ] **Step 3:** Commit with the message "Map: contact positions from
  adverts".

### Task 9: Settings (radio, node name, web config)

**Files:**
- Copy: `ui/08_cfg_panel.inc`, `ui/09_cfg_modals_display.inc`,
  `ui/11_cfg_modals_system.inc`, `ui/22_cfg_actions.inc`,
  `ui/25_webcfg_time_touch.inc`, `web_config.*`, `web_config/*.inc`,
  `web_theme.*`, `ui/03_wifi_ota.inc` (Wi-Fi part only; OTA comes in a later
  plan)
- Modify: the Radio section edits `mc_prefs`.

- [ ] **Step 1:** Rewire.
  - **Radio section:** edits `mc_prefs`:
    - frequency, BW, SF, CR and TX power;
    - presets: the MeshCore regional presets wadamesh offers.
  - **Node name:** stored in prefs and applied to the next advert.
  - **Web config:** the same sections, restricted to the same fields.
  - Remove the Meshtastic sections: role, modem presets, region enum,
    MQTT, telemetry, licensed mode.
  - **Config import and export:** keep Camillia's format with `McConfig`
    fields.
    - Identity is exported only behind an explicit "Include private key"
      option, which is off by default.
- [ ] **Step 2:** Run `pio test -e native` and `pio run -e tdeck`.
  - Expected: PASS and SUCCESS.
- [ ] **Step 3:** Ask the user to flash.
  - Change the SF and reboot: the setting is kept, and the radio uses it,
    shown by the `RadioStatus` event in the serial log.
  - Rename the node and send an advert: the stock node sees the new name.
- [ ] **Step 4:** Commit with the message "Settings: MeshCore radio, node name
  and web config".

### Task 10: Repeater admin and room servers

**Files:**
- Create: `ui/31_repeater_room.inc`
  - Reference: wadamesh `ui-touch/RepeaterAdminApp.h` and
    `RepeaterAdminProto.h`, copied with attribution where reused.
- Modify: `McMesh`, adding
  `bool sendCli(const uint8_t pub_prefix[6], const char* cmd)` and
  `bool sendRoomPost(const uint8_t pub_prefix[6], const char* text)`.
  - CLI replies arrive as `MsgAdded` events in that contact's DM thread.

- [ ] **Step 1:** Implement:
  - **Repeater contact:** a "Log in" password prompt calls `login()`.
    - A `LoginResult` of ok opens the admin screen: status, neighbours, and a
      CLI box sending `sendCli`.
    - The reply shows in that contact's thread.
  - **Room contact:** "Log in", then the room opens as a thread. Posts use
    `sendRoomPost`, and room history arrives as messages.
- [ ] **Step 2:** Run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 3:** Ask the user to flash and test against a real repeater and a
  room server:
  - A wrong password shows "Login failed".
  - The right password shows status.
  - A room post appears in the room.
- [ ] **Step 4:** Commit with the message "Repeater admin and room servers".

### Task 11: Phone-app companion link (BLE and USB)

**Files:**
- Create: `src/mc/mc_companion.h`, `src/mc/mc_companion.cpp`
  - Adapted from wadamesh `helpers/esp32/MultiTransportCompanionInterface.*`,
    plus the companion command handling in `MyMesh::handleCmdFrame`.
- Modify: settings, adding a Companion section:
  - BLE on/off;
  - a 6-digit PIN, stored in `mc_prefs`;
  - USB serial companion on/off (default off, so the serial log stays
    readable).

**Interfaces:**
- Produces `void mcCompanionBegin(McMesh&)` and `void mcCompanionLoop()`.
  - Messages the phone sends go through the same `McStore` path as
    on-device sends, so both UIs show them.

- [ ] **Step 1:** Implement, then run `pio run -e tdeck`.
  - Expected: SUCCESS.
- [ ] **Step 2:** Ask the user to flash and pair the MeshCore phone app over
  BLE with the PIN:
  - Contacts and channels sync.
  - A message sent from the phone shows on the device's thread, and the
    reverse.
- [ ] **Step 3:** Commit with the message "Companion link: MeshCore phone app
  over BLE and USB".

### Task 12: CI for the T-Deck Plus

**Files:**
- Create: `.github/workflows/build.yml`
  - Modelled on camillia-mt's, triggered on push to `main` and on PRs into
    `main`, with cancel-in-progress concurrency.
  - `guidelines` job (PRs only): `python3 tools/pr_guidelines.py`.
    - Copy camillia-mt's `tools/pr_guidelines.py` and `CONTRIBUTING.md`, with
      the product name changed.
  - `host-tests` job: `python3 -m unittest` (if `tests/` has any) and
    `pio test -e native`.
  - `build` job (needs `host-tests`), in order:
    - `pio run -e tdeck --disable-auto-clean`;
    - `python3 tools/flash_headroom.py --min-free 65536 --require-all`.
  - No release, signing or upload steps.
- Check: `src/ui/mc_pending.inc` no longer exists (Task 5's stand-ins are
  all replaced).
- Create: `RELEASE_ENVS`, containing the single line `tdeck`.
  - `build.yml` reads it, so later boards are a one-line add.
- Copy: `CLAUDE.md`, `.github/copilot-instructions.md`, `docs/BUILD.md`,
  `docs/HARDWARE.md` (T-Deck section)
  - Rename the product, drop Meshtastic references, and keep the composite-PR
    rules.

- [ ] **Step 1:** Write the files. Then run `pio test -e native && pio run -e tdeck`
  and `python3 tools/flash_headroom.py --min-free 65536 --require-all`
  locally.
  - Expected: both pass.
- [ ] **Step 2:** Commit with the message "CI: build and test the T-Deck Plus".
- [ ] **Step 3: Stop and ask the user** to push the branch and open the draft
  composite PR.
  - Expected: the Build workflow passes on the PR.

### Task 13: Release pipeline and signed OTA (like camillia-mt)

**Files:**
- Create: `.github/workflows/release.yml`, modelled on camillia-mt's:
  `workflow_dispatch` only (`channel`, `version`, `notes`, `recreate`),
  concurrency group `release` never cancelled, runs from `main` (or `alpha`)
  in the `release` environment; installs `OTA_SIGNING_KEY`, checks it
  against `src/ota_signing_pubkey.h`, runs `scripts/release.sh`, archives
  debug symbols, removes the key.
- Create: `scripts/release.sh` (and `scripts/lib/` as needed), adapted from
  camillia-mt's with the same flags (`--pr`, `--dry-run`, `--from-main`,
  `--dist-only`, `--audit`, `--alpha`, `--version`, `--check-targets`),
  building only `RELEASE_ENVS`. Assets: `camillia-mc-<slug>-<version>.bin`,
  `-ota.bin`, `-ota.bin.sig` (camillia-mt's slugs; `tdeck` for the T-Deck).
- Create: `VERSION` (`0.1.0`), `RELEASE_NOTES.md`.
- Copy and adapt: `src/ota_update.*`, `ui/23_ota_onboarding.inc` (OTA part)
  and the OTA half of `ui/03_wifi_ota.inc`. URLs become
  `http://ota.camillia.sumat.org/mc-firmware/latest` (and `latest-alpha`),
  images `/mc-firmware/<tag>/camillia-mc-<slug>-<tag>-ota.bin`.
- Create: a **new** ECDSA P-256 key. The private key stays out of git
  (`ota_signing_key.pem` is ignored); `src/ota_signing_pubkey.h` holds the
  public half.

- [ ] **Step 1:** Write the files; run `scripts/release.sh --check-targets`
  and `scripts/release.sh --dry-run --version 0.1.0`.
  - Expected: both succeed; the dry run lists the three T-Deck assets.
- [ ] **Step 2:** Run `pio run -e tdeck`. Expected: SUCCESS.
- [ ] **Step 3:** Commit with the message "Release pipeline and signed OTA".
- [ ] **Step 4: Stop and ask the user** to create the `release` environment
  and its `OTA_SIGNING_KEY` secret (the new key), and for the version number
  before any release.

### Task 14 (last): Store submissions

Runs only after a release exists, and only when the user says to publish.

- **bmorcelli's Launcher.** Find how Launcher lists firmware today (its
  catalogue and the submission route it documents) and prepare the
  submission for the T-Deck build: name "Camillia for Meshcore", the
  release's factory `.bin`, a description and screenshot. Confirm the
  firmware boots without its filesystem partition (Global Constraints).
  Submit when the user says go.
- **CardputerZero App Store.** Needs the CardputerZero `.deb`, which comes
  from the CardputerZero plan. Write `linux/packaging/app-builder.json` as
  the design lists. Once a `.deb` exists: `gh repo sync oumike/packages
  --source CardputerZero/packages --branch main`, then from
  `linux/packaging`, `czdev publish --deb <release .deb>`.

---

## Self-review notes

- **Spec coverage.** The design goals map to tasks as follows; the remaining
  goals are deferred to named later plans in the header:
  - channels: Task 6;
  - chat and DMs with ACKs: Tasks 3, 4, 6 and 7;
  - contacts and paths: Task 7;
  - adverts: Tasks 4 and 7;
  - map: Task 8;
  - repeater admin and rooms: Task 10;
  - companion link: Task 11;
  - settings in NVS: Tasks 4 and 9;
  - CI: Task 12;
  - repo creation: Task 1.
- **Platform risk (design risk 1)** is Task 2's gate. The Tanmatsu and P4
  half of that risk belongs to the plan for those boards.
- **Hardware checks** always ask the user to flash; no task flashes on its
  own.
