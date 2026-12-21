# Tools screen and Contacts redesign Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn Tools into a grid of radio tools (Channel util, Signal, Discovery). Make Contacts a single list with a per-contact info screen and a Repeaters & rooms button.

**Architecture:**
- Pure helpers in `src/mc/mc_tools_util.*`, host-tested: the airtime percentage and parsing a discover reply.
- New `McMesh` stats and discovery API.
- A new UI fragment, `src/ui/32_tools.inc`.
- Contacts changes in `15_contacts.inc`.
- The server list is renamed and opened from Contacts.

**Tech Stack:** ESP32-S3 Arduino, LVGL 9, meshcomod, PlatformIO, Unity.

**Spec:** `docs/superpowers/specs/2026-12-21-tools-contacts-design.md`

## Global Constraints

- The discover request is `{0x81, 0xFF, tag[4]}`, sent with `createControlData` and `sendZeroHop`.
- A reply is accepted only if `payload_len >= 14`, `(payload[0] & 0xF0) == 0x90` and the tag matches.
- Up to 16 discovered entries.
- Wide layout when `lv_disp_get_hor_res(NULL) >= 480`.
- Channel util is sampled every 10 s, with `ChartHist::CAP` (60) points.
- New UI strings use `TR()`.
- Only `src/mc/` includes meshcomod headers.

## Review Focus

1. **Airtime counter wrap or reset** (for example after a radio re-init): the percentage must clamp to 0–100 and never go negative. Covered by `test_airtime_pct_*`.
2. **A short, malformed or stale-tag discover reply:** ignore it. Covered by `test_parse_discover_*`.
3. **The same repeater answering twice:** one row, updated, not two. Covered by the `mcDiscoverMerge` test.
4. **Deleting a contact from its info screen:** the info screen closes and the list shows what's left. Checked by hand.
5. **The server list over Contacts:** keys go to the list, not to Contacts underneath. Checked by hand (dispatch-order change in Task 3).

---

### Task 1: Pure tools helpers (host-tested)

**Files:** Create `src/mc/mc_tools_util.h` and `src/mc/mc_tools_util.cpp`. Add the `.cpp` to native `build_src_filter`. Test in `test/test_mc_tools/test_main.cpp`.

**Produces:**
- `float mcAirPct(uint32_t prevMs, uint32_t curMs, uint32_t dtMs)`
  - Returns 0 when `dtMs == 0` or `cur < prev`.
  - Otherwise clamps to 0–100.
- `struct McDiscovered { uint8_t prefix[8]; uint8_t type; int8_t snrThemX4; int8_t snrUsX4; }`
- `bool mcParseDiscoverResp(const uint8_t* p, size_t len, uint32_t tag, int8_t snrUsX4, McDiscovered& out)`
- `int mcDiscoverMerge(McDiscovered* list, int count, int cap, const McDiscovered& d)`
  - Replaces the entry with the same prefix, otherwise appends while there is room.
  - Keeps the list sorted by `snrUsX4`, strongest first.
  - Returns the new count.

- [ ] Write tests:
  - `test_airtime_pct_basic`: 0→500 over 1000 gives 50.
  - `test_airtime_pct_wrap`: cur < prev gives 0.
  - `test_airtime_pct_clamp`: 0→3000 over 1000 gives 100.
  - `test_parse_discover_ok`
  - `test_parse_discover_short`: len 13 is rejected.
  - `test_parse_discover_wrong_type`
  - `test_parse_discover_stale_tag`
  - `test_merge_dedup_sorted`
- [ ] Run `pio test -e native -f test_mc_tools`. Expect FAIL (undefined).
- [ ] Implement.
- [ ] Run `pio test -e native`. Expect all to pass.
- [ ] Commit.

### Task 2: McMesh stats and discovery

**Files:** `src/mc/mc_mesh.h` and `src/mc/mc_mesh.cpp`.

**Produces:**
- `struct McRadioStats`:
  - `uint32_t txAirMs, rxAirMs, pktsRecv, pktsSent, recvErrors, sentFlood, sentDirect, recvFlood, recvDirect;`
  - `int16_t noiseFloor;`
  - `float lastRssi, lastSnr;`
- `void radioStats(McRadioStats&)`
- `bool startDiscovery()`
- `int discoveredCount()`
- `bool discoveredAt(int, McDiscovered&)`
- `uint32_t discoverySeq()`: bumps on every start and on every accepted reply.
- `void onControlDataRecv(mesh::Packet*) override`: uses `mcParseDiscoverResp` with `radio_driver.getLastSNR()*4`, then `mcDiscoverMerge`.

- [ ] Implement. Every public method takes the `Lock`.
- [ ] Run `pio run -e tdeck`. Expect SUCCESS.
- [ ] Commit.

### Task 3: Contacts redesign

**Files:**
- `src/ui/15_contacts.inc`
- `src/ui/31_repeater_room.inc`
- `src/ui/01_core.inc`
- `src/ui/13_sysstats_nav.inc`
- `src/ui/23_nav.inc`
- `src/ui/24_keyboard.inc`
- `src/ui/05_sleep_lock.inc`

**Renames:**
- `s_liveToolsModal` → `s_serversModal`
- `openLiveToolsModal`/`closeLiveToolsModal` → `openServersModal`/`closeServersModal`
- Title "Repeaters & rooms"; nav cell `HELTEC_NAV_NODES`.

**Contacts:**
- Add `s_contactInfoModal` and `openContactInfo()`/`closeContactInfo()`.
- Add `static bool contactsWide()`.
- Add the Repeaters & rooms button and the `S` key.
- Narrow layout: a row tap selects the row and opens the info screen.
- Info screen:
  - Enter opens Actions.
  - Letter keys run actions.
  - The close key goes back to the list.
  - It closes when its contact is deleted.
- Wide layout: tapping the selected row opens Actions, as today, and there is an Actions button under the detail pane.
- `handleNodesKey` returns false while `s_serversModal || s_liveModal` is up.
- `closeNodesModal` also closes the info screen, the server list, Live and admin.

- [ ] Implement.
- [ ] Run `pio run -e tdeck`. Expect SUCCESS.
- [ ] Commit.

### Task 4: Tools grid, charts and Discovery

**Files:**
- Create `src/ui/32_tools.inc` and include it after `31_repeater_room.inc`.
- Forward declarations in `01_core.inc`.
- Wiring in `13_sysstats_nav.inc`, `23_nav.inc`, `24_keyboard.inc`, `05_sleep_lock.inc` and `31` (`mcScreensCloseAll`).

**Produces:**
- `openToolsModal`/`closeToolsModal`
- `closeToolScreens(bool closeGrid)`
- `handleToolsKey(int)`
- `refreshToolsScreens()`, called from the UI tick that calls `refreshServerScreens`
- `toolsSampleTick()`
- `chartPushSample`/`chartSampleAt`
- `openChUtilChartModal`/`openSnrRssiChartModal`, ported from camillia-mt `19_charts_home.inc`
- `openDiscoveryModal`

- [ ] Implement.
- [ ] Run `pio run -e tdeck` and `pio test -e native`. Expect SUCCESS.
- [ ] Run `python3 tools/pr_guidelines.py origin/main HEAD`. Expect OK.
- [ ] Commit.
