# Full MeshCore Settings Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every stock companion `NodePrefs` setting (except `buzzer_quiet`) is stored, applied as stock MeshCore applies it, and editable from Settings, web config, the phone app and export/import.

**Architecture:** A pure `McMeshOpts` struct (`src/mc/mc_opts.*`, host-tested) holds the new settings, their defaults, validation and the pure rules (scope key, telemetry permissions, auto-add type check, RX delay, repeat frequencies). `McPrefs` embeds it and stores one NVS key per field. `McMesh` applies it through the stock virtual hooks and exposes `meshOpts()/setMeshOpts()`, a heard-nodes list and contact flags. UI, web config, companion and `mc_cfg_text` read and write through those.

**Tech Stack:** ESP32-S3 Arduino, meshcomod (MeshCore), LVGL 9.5, CayenneLPP, Unity host tests (`pio test -e native`).

**Spec:** `docs/superpowers/specs/2026-12-21-meshcore-settings-design.md`

## Global Constraints

- meshcomod headers only inside `src/mc/`; UI and web config use `McMesh` methods (each takes the lock).
- NVS namespace `cmc`, one key per field; missing key = default. Never rename existing keys.
- Defaults = stock companion_radio: airtime 1.0, rx delay 0, multi-ACKs 0, manual_add 0 (add every type), autoadd_config `0x01` (overwrite oldest; our one deviation from stock 0), max hops 0, telemetry all deny, rx boosted gain on, client repeat off, path hash mode 0, scope empty, manual position none.
- Ranges: airtime 0..9, rx delay 0..20, multi-ACKs 0..2, max hops 0..64, telemetry modes 0..2, path hash mode 0..2, scope name ≤30 bytes, lat ±90, lon ±180.
- Client repeat only on stock's allowed frequencies: 433000, 869495, 918000 kHz exactly.
- Scope key = first 16 bytes of SHA-256 of the trimmed name with a leading `#` added if missing; empty or `#` alone = unscoped (zero key).
- Companion: report firmware ver code 10; DEVICE_INFO appends `client_repeat`, `path_hash_mode`. All new frames byte-compatible with stock `MyMesh.cpp`.
- Everything from web, app or SD is range-checked before use.
- Commit with `git commit -s` and the Copilot co-author trailer; `python3 tools/pr_guidelines.py origin/main HEAD` must print OK.

## Review Focus

- Changing frequency while client repeat is on to a frequency not on the allowed list: repeat turns off rather than repeating illegally (Task 2 test `test_repeat_freq_allowed`; McMesh::setRadio clears it).
- A settings file or web form with only some of the new keys: missing ones keep the device's current value, never reset to zero (Task 3 test `test_partial_opts_keep_has_bits`).
- Scope name with surrounding spaces or a leading `#`: same key as stock (Task 1 test `test_scope_key_matches_stock`).
- A telemetry request whose inverse mask strips BASE: no reply at all, as stock (Task 1 test `test_telem_no_base_no_reply`).
- Heard list overflow (many unknown nodes): bounded, newest replaces oldest, a node later added leaves the list (Task 4, checked on device by log).

---

### Task 1: Pure options module

**Files:**
- Create: `src/mc/mc_opts.h`, `src/mc/mc_opts.cpp`
- Create: `test/test_mc_opts/test_main.cpp`
- Modify: `platformio.ini` (native `build_src_filter` += `+<mc/mc_opts.cpp>`)

**Interfaces — Produces:**
```c++
enum : uint8_t { MC_TELEM_DENY = 0, MC_TELEM_FLAGS = 1, MC_TELEM_ALL = 2 };
enum : uint8_t { MC_AUTOADD_OVERWRITE = 0x01, MC_AUTOADD_CHAT = 0x02, MC_AUTOADD_REPEATER = 0x04,
                 MC_AUTOADD_ROOM = 0x08, MC_AUTOADD_SENSOR = 0x10 };
enum : uint8_t { MC_TELEM_PERM_BASE = 0x01, MC_TELEM_PERM_LOC = 0x02, MC_TELEM_PERM_ENV = 0x04 };
struct McMeshOpts {
  uint8_t manual_add; uint8_t autoadd_config; uint8_t autoadd_max_hops;
  uint8_t telem_base, telem_loc, telem_env; uint8_t multi_acks;
  float airtime_factor; float rx_delay_base;
  bool rx_boost; bool client_repeat; uint8_t path_hash_mode;
  char scope_name[31]; uint8_t scope_key[16];
  int32_t manual_lat, manual_lon;   // degrees x 1e6; 0/0 = none
};
void mcOptsDefaults(McMeshOpts& o);
bool mcOptsValid(const McMeshOpts& o);            // every range above
void mcOptsSanitize(McMeshOpts& o);                // clamp into range (NVS load)
bool mcRepeatFreqAllowed(uint32_t freq_khz);
bool mcScopeKey(const char* name, uint8_t key[16]); // false + zero key = unscoped
bool mcAutoAddType(const McMeshOpts& o, uint8_t adv_type);
uint8_t mcTelemPermissions(const McMeshOpts& o, uint8_t contact_flags, uint8_t req_byte1);
int mcRxDelayMs(float base, float score, uint32_t air_time);
```

- [ ] **Step 1: failing tests** `test_defaults_valid` (defaults pass `mcOptsValid`, autoadd 0x01, airtime 1.0, rx_boost true); `test_ranges` (airtime 9.1, rx 20.1, multi_acks 3, hops 65, telem 3, path hash 3, lat 90.000001 each invalid); `test_repeat_freq_allowed` (869495 true, 869618 false, 433000 true); `test_scope_key_matches_stock` (`" foo "` and `"#foo"` give `sha256("#foo")[0..16)`; `""`, `"#"`, `"  "` false + zero key); `test_autoadd_type` (manual_add 0 → every type true; manual_add 1 + config CHAT → chat true, repeater false, unknown type false); `test_telem_permissions` (ALL base → BASE; FLAGS base with flags `0x02` → BASE, flags `0x01` (fav only) → 0; req_byte1 = `~BASE` strips BASE); `test_telem_no_base_no_reply` (loc ALL, base DENY → no BASE bit); `test_rx_delay` (base 0 → 0; base 10, score 0.85, air 100 → 0).
- [ ] **Step 2:** `pio test -e native -f test_mc_opts` → fails (no header).
- [ ] **Step 3:** implement. Telemetry: `cp = flags >> 1`, per mode ALL → bit, FLAGS → `cp & bit`; then `&= ~req_byte1`. RX delay: `(int)((powf(base, 0.85f - score) - 1.0f) * air_time)`, 0 when base ≤ 0. Scope: trim spaces/tabs/CR/LF, prefix `#`, `mcSha256`.
- [ ] **Step 4:** tests pass.
- [ ] **Step 5:** commit.

### Task 2: Prefs and McMesh apply the options

**Files:** Modify `src/mc/mc_prefs.h/.cpp`, `src/mc/mc_mesh.h/.cpp`.

**Interfaces — Consumes:** Task 1. **Produces (McMesh public):**
```c++
void meshOpts(McMeshOpts& out);
bool setMeshOpts(const McMeshOpts& in);   // false if !mcOptsValid or repeat on a disallowed freq; recomputes scope_key from scope_name unless keepKey
bool setMeshOptsRaw(const McMeshOpts& in); // same but keeps in.scope_key as given (phone app)
bool repeatAllowedHere();                  // current freq on the allowed list
void setSendScope(const uint8_t* key16);   // CMD_SET_FLOOD_SCOPE; null = clear override
bool setContactFlags(const uint8_t pub_prefix[6], uint8_t flags);
```
`McPrefs` gains `McMeshOpts opts;` with NVS keys `man_add, aa_cfg, aa_hops, tm_base, tm_loc, tm_env, m_acks, af, rxd, rx_boost, c_rep, ph_mode, scope_n, scope_k (bytes), m_lat, m_lon`; load = defaults → keys → `mcOptsSanitize`.

- [ ] McMesh overrides (copy stock): `getAirtimeBudgetFactor`, `calcRxDelay` (via `mcRxDelayMs`), `getExtraAckTransmitCount`, `allowPacketForward` (= client_repeat), `isAutoAddEnabled` (= manual_add bit0 == 0), `shouldAutoAddContactType` (`mcAutoAddType`), `getAutoAddMaxHops`, `shouldOverwriteWhenFull` (overwrite bit), `sendFloodScoped(ContactInfo)` (override scope or unscoped, path hash size), `sendFloodScoped(GroupChannel)` (override else default scope). Self advert flood uses default scope + path hash size, as stock.
- [ ] `applyRadio()` sets `setRxBoostedGainMode(opts.rx_boost)`. `setRadio()` turns client_repeat off (saved) when the new freq is not allowed.
- [ ] `selfPosition()` returns the GPS position if set, else the manual one.
- [ ] Telemetry: `onContactRequest` handles `REQ_TYPE_GET_TELEMETRY_DATA` (data[0]); permissions from `mcTelemPermissions(opts, contact.flags, data[1])`; no BASE → 0. Reply = sender_timestamp (4) + CayenneLPP: `addVoltage(TELEM_CHANNEL_SELF, batteryReadVoltage())`, plus `addGPS(TELEM_CHANNEL_SELF, lat, lon, 0)` when LOC permitted and a position exists.
- [ ] Build `pio run -e tdeck` passes; commit.

### Task 3: Export/import keys

**Files:** Modify `src/mc/mc_cfg_text.h/.cpp`, `test/test_mc_settings/test_main.cpp`.

**Interfaces — Produces:** `McCfgSnapshot` gains `McMeshOpts opts; uint32_t opts_has;` (bits `MC_OPT_*` one per key), `bool ble_on, usb_companion; uint32_t ble_pin;` with `MC_CFG_BLE = 1u<<16, MC_CFG_USB_COMP = 1u<<17, MC_CFG_BLE_PIN = 1u<<18`. Keys: `contacts_auto_add` (all|selected), `contacts_auto_add_types` (comma list of chat,repeater,room,sensor), `contacts_overwrite_oldest`, `contacts_max_hops`, `telemetry_base|location|environment` (deny|permission|everyone), `extra_acks`, `airtime_factor`, `rx_delay_base`, `rx_boosted_gain`, `client_repeat`, `path_hash_bytes` (1..3), `flood_scope` (string), `manual_lat`, `manual_lon`, `bluetooth`, `bluetooth_pin`, `usb_companion`.

- [ ] Tests: `test_opts_roundtrip` (non-default opts write → parse equal, all opts bits set); `test_partial_opts_keep_has_bits` (file with only `extra_acks: 2` → only that bit); `test_opts_out_of_range_dropped` (`airtime_factor: 12` → bit clear).
- [ ] Implement, tests pass, commit.

### Task 4: Heard nodes and phone-app protocol

**Files:** Modify `src/mc/mc_mesh.h/.cpp`, `src/mc/mc_companion.cpp`, `src/mc/mc_companion_proto.h/.cpp`, `test/test_mc_companion/test_main.cpp`.

**Interfaces — Produces (McMesh):** `int heardCount(); bool heardAt(int idx, ContactInfo& out); bool addHeard(const uint8_t pub_prefix[6]);` — RAM ring of 16, newest first; filled from `onDiscoveredContact(is_new=true)`; entry dropped when added or when that key becomes a contact. Posts `McEvt::ContactChanged` as today.
**Proto:** command codes 21, 54, 58–61, 63, 64; resp 25, 26, 28; `MccDeviceInfo` gains `client_repeat, path_hash_mode` appended after version.

- [ ] Test `test_device_info_v10_tail` (encoded length 1+1+1+1+4+12+40+20+2, last two bytes = repeat, mode).
- [ ] Companion handlers byte-compatible with stock: SET_RADIO_PARAMS repeat byte (refuse repeat on a disallowed freq with ILLEGAL_ARG); SET/GET_TUNING (x1000 u32s); SET_OTHER_PARAMS (manual_add, telemetry byte, advert_loc_policy → share location, multi_acks); SET_FLOOD_SCOPE (`f[1]==0`, key or clear); SET/GET_AUTOADD (max hops clamp 64); GET_ALLOWED_REPEAT_FREQ; SET_PATH_HASH_MODE (`f[1]==0`, mode<3); SET/GET_DEFAULT_FLOOD_SCOPE ([name31,key16] or empty clears); SET_ADVERT_LATLON sets the saved manual position; SELF_INFO real multi_acks/telemetry/manual_add; ver code 10; `onAdvert(c, is_new=true)` pushes `PUSH_NEW_ADVERT` with the full contact frame.
- [ ] Native tests and `pio run -e tdeck` pass; commit.

### Task 5: Settings screen and contact screen

**Files:** Modify `src/ui/22_settings.inc`, `src/ui/15_contacts.inc`.

Rows (new headers in the existing list — the design's "sub-pages" are header groups, my call):
- Location: `Manual position` (text "lat, lon"; empty clears).
- **Contacts:** `Add new contacts` (All / Selected types), `Types to add` (pick menu of 4 toggles), `Overwrite oldest` (toggle), `Max hops` (Any, 1..64; ←/→ step, Enter text), `Heard nodes` (count; Enter → pick list of names, pick → Add).
- **Telemetry:** `Battery`, `Location`, `Environment` — Deny / With permission / Everyone (Enter or ←/→ cycles).
- **MeshCore advanced:** `Airtime factor`, `RX delay`, `Extra ACKs` (0–2), `RX boosted gain`, `Client repeat` (refused with a notice off the allowed frequencies), `Path hash size` (1–3 bytes), `Flood scope` (text, empty = none).
- Contact actions gain `(T)elemetry sharing` → menu toggling the three per-contact permission bits (`flags` bits 1–3), reopened after each toggle.
- [ ] Build passes; commit.

### Task 6: Web config

**Files:** Modify `src/web_config.cpp` (+ hook for BLE/USB in `src/web_config.h`, wired in `22_settings.inc`).

- [ ] Fieldsets: Location gains manual lat/lon; **Contacts**, **Telemetry**, **Companion** (Bluetooth on, PIN, USB companion); **Advanced** inside `<details>` (collapsed). Save validates all into a `McMeshOpts` copy and checks `mcOptsValid` + repeat frequency before applying anything; refusal saves nothing.
- [ ] Build passes; `pr_guidelines` OK; commit.

### Task 7: Verify

- [ ] `pio test -e native` all pass; `pio run -e tdeck` passes. Do not flash (user: "build, but no flash").
