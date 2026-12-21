# Full MeshCore configuration in Settings and web config

## Intent

Everything the MeshCore phone app can change on a stock companion radio must be
changeable on the device (Settings screen) and in the browser (web config),
with no phone. Today several of those settings are hard-wired in McMesh and the
companion link answers "OK" to the app's attempt to change them without doing
anything (`src/mc/mc_companion.cpp`, `MCC_CMD_SET_OTHER_PARAMS`,
`MCC_CMD_GET_TUNING_PARAMS`). So this is not only UI: each setting must really
take effect.

## Goals

- Every stock `NodePrefs` setting (MeshCore `examples/companion_radio/NodePrefs.h`)
  except `buzzer_quiet` is stored, applied, and editable in Settings, web config,
  the companion link (get and set), and config export/import.
- Behaviour matches stock companion_radio (`examples/companion_radio/MyMesh.cpp`)
  for each setting, so a T-Deck behaves like any other companion on the mesh.

## Non-goals

- `buzzer_quiet`: Camillia's own sound settings already cover it.
- The non-settings companion commands listed under Companion link.
- Repeater/room-server admin (already in `31_repeater_room.inc`).
- Any change to identity handling.

## Anti-goals

- Changing on-air behaviour for someone who never touches the new settings.
  Defaults are stock MeshCore's, with one exception kept as today:
  overwrite-oldest-when-full stays on (it is hard-wired on now).
- Breaking older saved settings: new keys are added, none renamed.
- Exposing the private key over web config (unchanged rule).

## The settings

Already present everywhere (no change beyond moving rows into the new group if
it reads better): node name, radio (freq/BW/SF/CR), TX power, share location,
GPS on, BLE on + PIN, USB companion.

New:

| Setting | NodePrefs field | Values (stock range) | Default |
|---|---|---|---|
| Manual position | `node_lat/lon` (McMesh self position) | lat −90..90, lon −180..180, 6 decimals; used when GPS has no fix | none |
| Auto-add contacts | `manual_add_contacts` bit 0 | on/off | on |
| Auto-add types | `autoadd_config` bits | chat, repeater, room, sensor | stock default |
| Overwrite oldest when full | `autoadd_config` overwrite bit | on/off | on (today's behaviour) |
| Auto-add max hops | `autoadd_max_hops` | 0 = no limit, 1..64 | 0 |
| Telemetry: base / location / environment | `telemetry_mode_*` | deny / contacts with permission / everyone | deny |
| Extra ACKs | `multi_acks` | 0..2 (stock app range) | 0 |
| Airtime factor | `airtime_factor` | 0..9 | 1.0 |
| RX delay base | `rx_delay_base` | 0..20 (0 = off) | 0 |
| RX boosted gain | `rx_boosted_gain` | on/off | stock (on) |
| Client repeat | `client_repeat` | on/off | off |
| Path hash size | `path_hash_mode` | 1, 2 or 3 bytes (mode 0..2) | 1 byte |
| Default flood scope | `default_scope_name` (+ key = sha256 of name, 16 bytes) | text ≤30, empty = unscoped | empty |

GPS interval (`gps_interval`) is included under Position if McMesh has an
equivalent automatic advert-position update; otherwise it is left out and noted.

## How each takes effect (copy stock companion_radio)

- Airtime, RX delay, extra ACKs, client repeat, auto-add max hops: the
  matching `Mesh`/`BaseChatMesh` virtuals (`getAirtimeBudgetFactor`,
  `getRetransmitDelay` formula, `getExtraAckTransmitCount`,
  `allowPacketForward`, `getAutoAddMaxHops`), as MyMesh does.
- Auto-add / types / overwrite: `isAutoAddEnabled`, `shouldAutoAddContactType`,
  `shouldOverwriteWhenFull` (replacing today's hard `true`).
- Telemetry: "contacts with permission" means stock `TELEM_MODE_ALLOW_FLAGS`:
  per-contact share-base / share-location / share-environment bits in
  `contact.flags >> 1` (bit 0 stays the favourite star). Each contact's screen
  on the device gets those three toggles (they are also settable from the app).
  Implement `onContactRequest` for `REQ_TYPE_GET_TELEMETRY_DATA` like
  MyMesh: permissions from the three modes and the contact's flags, inverse
  mask from the request, battery voltage on base, GPS/self position on location,
  nothing on environment (the T-Deck has no environment sensor). Today the
  device ignores telemetry requests entirely.
- Scope key (user decision 2026-12-21: copy meshcomod): trim the name, prefix
  `#`, key = first 16 bytes of sha256("#name"), as meshcomod's
  `setDefaultFloodScope`. A key sent by the app is stored as sent.
- Auto-add off (user decision): nodes not auto-added are kept in a RAM list of
  heard nodes (bounded, newest first) shown in a new "Heard nodes" screen with
  an Add action, and pushed to the app as `PUSH_NEW_ADVERT` so the app can
  offer adding them too, as stock does.
- Path hash size and default scope: override `sendFloodScoped` (both overloads)
  like MyMesh: path hash size on every flood; default scope only on
  channel/group floods, never on unicast floods.
- RX boosted gain: the SX1262 driver's boosted-gain call at begin and on change.

## Where it shows

- **Settings screen:** a "MeshCore" group with sub-pages Position, Contacts,
  Telemetry, Advanced (airtime, RX delay, extra ACKs, boosted gain, repeat,
  path hash size, flood scope). Pickers for enums, the existing number/text
  entry modals for numbers and text, range-checked.
- **Web config:** matching fieldsets; Advanced inside a collapsed `<details>`.
  Validated before anything is applied (existing all-or-nothing rule).
- **Companion link (user decision: full app support):** report firmware
  version code 10 (upstream 1.14, where path hash size appears) instead of 8,
  so the app shows client repeat and path hash size. Add the stock commands
  these settings need, byte-compatible with stock MyMesh: SET_TUNING_PARAMS
  (21), real GET_TUNING_PARAMS, real SET_OTHER_PARAMS, SET_FLOOD_SCOPE (54),
  SET/GET_AUTOADD_CONFIG (58/59), GET_ALLOWED_REPEAT_FREQ (60),
  SET_PATH_HASH_MODE (61), SET/GET_DEFAULT_FLOOD_SCOPE (63/64), the repeat
  byte of SET_RADIO_PARAMS, and repeat + path hash mode in DEVICE_INFO.
  The ~20 other stock commands still missing (trace, telemetry/status/binary
  requests, stats, signing, raw data, CLI, factory reset...) are features, not
  settings: out of scope here, and already missing at version 8.
- **Export/import:** new keys in `mc_cfg_text`, unknown keys still skipped.

## Constraints

- meshcomod headers stay inside `src/mc/`; the UI uses McMesh getters/setters.
- Storage: one NVS key per field in `mc_prefs` (namespace `cmc`), defaults on
  missing keys, as the existing fields do.
- Everything from web, app or SD is untrusted: range-check every value.
- Host tests (`pio test -e native`) for the cfg text keys and any pure
  conversion (scope key, telemetry permission mask).

## Approaches considered

1. **Real settings end to end (chosen):** store, apply and expose each one;
   the companion link stops pretending.
2. **UI only:** add rows that save values but leave McMesh hard-wired. Rejected:
   the settings would lie, as the companion link does today.
3. **Mirror NodePrefs wholesale:** keep a stock `NodePrefs` struct as one blob.
   Rejected: breaks the one-key-per-field rule that lets old saves load.

## Left to the builder

Row order within each sub-page, label wording, exact NVS key names, whether
existing rows move into the MeshCore group, and how the sub-pages are reached
(a row opening a sub-list in the existing settings style).
