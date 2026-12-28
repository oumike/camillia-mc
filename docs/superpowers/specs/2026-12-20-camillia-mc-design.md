# Camillia for Meshcore: design

Date: 2026-12-20
Repo: `oumike/camillia-mc`
Product name: **Camillia for Meshcore**

This document moves into the new repo as
`docs/superpowers/specs/2026-12-20-camillia-mc-design.md` in its first commit.

## Intent

Camillia for Meshtastic (camillia-mt) has a UI and UX the user likes. Camillia
for Meshcore puts that same experience on the MeshCore network.

It does not write its own MeshCore stack. It uses `ALLFATHER-BV/meshcomod`,
the MeshCore fork wadamesh already builds on. Using meshcomod is what makes it
interoperable with stock MeshCore nodes, repeaters, room servers and the
MeshCore phone app.

## Goals

- A completely separate repo, `oumike/camillia-mc`. It is **not a GitHub fork**
  of camillia-mt and shares no git history with it.
- MeshCore networking comes from meshcomod, consumed as a pinned library,
  never re-implemented.
- A UI and UX that closely resemble Camillia. Camillia's screens, theme,
  fonts, drawers, keyboard handling and HAL are copied into the new repo once,
  then adapted to MeshCore data. From then on the new repo owns them. Drifting
  from camillia-mt is accepted; nothing syncs the two automatically.
- Full MeshCore feature set:
  - channels: public, hashtag and private;
  - chat;
  - DMs, with ACK states;
  - contacts learned from adverts;
  - map with positions from adverts;
  - repeater login and admin;
  - room servers;
  - message paths: view, reset, flood or direct;
  - manual advert send, flood or zero-hop;
  - phone-app companion link over BLE and USB, plus TCP/Wi-Fi where wadamesh
    has it.
- Every board camillia-mt supports, including the CardputerZero.
- Its own build and release pipeline, modelled on camillia-mt's: CI builds,
  signed OTA, GitHub releases, and the CardputerZero `.deb` published to the
  CardputerZero App Store.
- Its own section on the Camillia website, with a web flasher.
- Listed in bmorcelli's Launcher, so Cardputer and T-Deck users can install it
  from there. A Launcher install has no filesystem partition of ours, so the
  firmware must boot and run without one (identity, contacts and history in
  RAM, with a notice in Settings).

## Non-goals

- Meshtastic features. These do not carry over:
  - Meshtastic remote admin (`admin_client`);
  - telemetry broadcasts;
  - traceroute;
  - MQTT bridge;
  - Camillia chat server client (`cs_client`).
- Interoperating with camillia-mt or Meshtastic over the radio. The one meeting
  point is the internet-only Global channel, added later (see
  `docs/superpowers/plans/2026-12-27-global-channel.md`).
- One firmware that speaks both protocols, or switching protocols over OTA.
  Users switch between the two firmwares by reflashing.
- Sharing code with camillia-mt at build time: no submodule, no shared library.

## Anti-goals: it fails if any of these happen, even if it works

- MeshCore interoperability breaks because the networking code was forked or
  rewritten instead of using meshcomod as shipped.
- It doesn't feel like Camillia, for example because it ends up looking like
  wadamesh.
- A camillia-mt device accepts a camillia-mc OTA image, or the other way round.
- camillia-mt's repo, releases, OTA track or CardputerZero store listing are
  affected.

## Constraints

- **Licensing.**
  - camillia-mc is GPL-3.0-or-later, like camillia-mt.
  - meshcomod's core is MIT.
  - Code borrowed from wadamesh is GPL-3, so it's compatible. It keeps its
    SPDX headers and attribution.
- **Repo location.** ESP32 firmware builds must run on the external SSD.
  - The checkout lives at `/Volumes/T7Shield/Projects/camillia/camillia-mc`.
  - `~/Projects/camillia-mc` is a symlink to it. An empty real directory of
    that name exists today; replace it with the symlink.
  - Worktrees, if any, go under `<repo>/.worktrees/`.
- **Board truth sources.**
  - Pin maps and peripheral setup come from camillia-mt's `src/hal/hw_*.h`
    and `docs/HARDWARE.md`.
  - MeshCore radio and board integration come from wadamesh's `variants/` and
    its ESP-IDF projects.
  - Don't invent pins.
- **Platforms.**
  - camillia-mt's ESP32-S3 boards use `espressif32@7.0.1` (Arduino 2.x).
  - camillia-mt's P4 boards and the Tanmatsu use Arduino 3.x through
    PlatformIO, with a separate core dir (`~/.platformio-p4`).
  - wadamesh builds its ESP32-S3 boards on `espressif32@6.11.0`.
  - wadamesh builds the T-Display P4 and Tanmatsu as ESP-IDF 5.5.1 projects
    (`tdisplay_p4/`, `tanmatsu/`), using meshcomod's core as an IDF component.
- **Settings persistence.** Stays in NVS/Preferences (camillia-mt convention).
  MeshCore identity and contacts are stored as meshcomod expects.
- **Project workflow.** Same as camillia-mt:
  - composite PRs, rewritten PR descriptions, and `scripts/release.sh`
    releases;
  - `git commit -s` sign-off and SPDX headers;
  - a ticket means an issue only;
  - the user starts releases.
- **Flashing.** Never flash without the user's explicit say-so. Boards are
  swapped often.

## Board coverage

| camillia-mt env | Board | MeshCore support today (wadamesh) |
|---|---|---|
| `tdeck` | LilyGo T-Deck / Plus | `LilyGo_TDeck_companion_radio_touch` |
| `tdeck-pro` | LilyGo T-Deck Pro | `LilyGo_TDeck_Pro_*` |
| `tlora-pager-tft` | LilyGo T-Lora Pager | `tlora_pager_sx1262/lr1121_*` |
| `cardputer-cap` | M5 Cardputer-Adv + Cap LoRa-1262 | **none; new port** |
| `heltec-v4` | Heltec V4 TFT | `heltec_v4_tft_*` |
| `heltec-r8` | Heltec V4 R8 TFT | `heltec_v4_r8_tft_*` |
| `mesh-deck` | Attaky Mesh Deck | `attaky_mesh_series(_v19)` |
| `m9` | ThinkNode M9 | `ThinkNode_M9_*` |
| `wio-tracker-l2` | Seeed Wio Tracker L2 | `wio_tracker_l2_*` |
| `crowpanel-35` | Elecrow CrowPanel 3.5 | `crowpanel_35_*` |
| `crowpanel-50` | Elecrow CrowPanel 5 | `crowpanel_50_*` |
| `p4-amoled-sx1262` | LilyGo T-Display P4 AMOLED, SX1262 | `tdisplay_p4/` (ESP-IDF) |
| `p4-amoled-lr2021` | LilyGo T-Display P4 AMOLED, LR2021 | `tdisplay_p4/` (ESP-IDF, `WADA_P4_LR2021`) |
| `tanmatsu` | Nicolai Electronics Tanmatsu | `tanmatsu/` (ESP-IDF) |
| CardputerZero (Linux) | M5 CardputerZero + Cap LoRa-1262 | wadamesh's CardputerZero port (`CARDPUTER_ZERO.md`) |

The Cardputer-Adv is the only ESP32 board that needs MeshCore radio setup
written from scratch. Its pins come from camillia-mt's `hw_cardputer.h`.

The CardputerZero also needs new radio work, because it runs meshcomod inside
the app (see risk 4).

**Boards are released as they're ready (decided).** A release ships the boards
that work, and boards are added over time.

- One list is the single source of truth for which boards are enabled: a
  `RELEASE_ENVS` list that `scripts/release.sh --check-targets` validates, as
  in camillia-mt.
- `build.yml` and `release.yml` build only the listed envs. CI's
  `--require-all` headroom check applies to those.
- The website's device filter uses the same list. A board shows in the
  flasher only once a release has its asset; `versionsForEnv` already filters
  on that.
- A board that isn't enabled can still exist in `platformio.ini` while it's
  being brought up.

## Approaches considered

1. **One repo, protocol chosen at build time.** Put a backend boundary layer
   into camillia-mt, with Meshtastic and MeshCore behind it.
   - Best long-term sharing.
   - Biggest refactor, and it puts the MeshCore work inside camillia-mt.
   - Not chosen.
2. **Separate repo, Camillia UI copied in once (chosen).** A new standalone
   repo; copy Camillia's UI pieces and HAL, then rewire them to meshcomod.
   - Fastest to a working device; no risk to camillia-mt.
   - UI fixes don't carry across automatically. The user accepted the drift.
3. **Restyle wadamesh.** The MeshCore side is done.
   - The UI is a different codebase, so "resembles Camillia" means rebuilding
     it there.
   - Rejected by the user.

A shared theme or widget library used by both repos was also offered. The user
chose a one-time copy instead.

## Architecture

```
camillia-mc/
  platformio.ini          one env per camillia-mt env (same names)
  src/
    main_lvgl.cpp + ui/NN_*.inc   copied from camillia-mt, rewired
    hal/                  copied from camillia-mt (hw_*.h, display, input, power)
    mc/                   NEW: the MeshCore layer
      mc_mesh.{h,cpp}     subclass of meshcomod's BaseChatMesh (the job
                          wadamesh's MyMesh does), owns radio + identity
      mc_store.{h,cpp}    contacts, channels, message history
      mc_companion.*      phone-app link (BLE/USB/TCP), from wadamesh's
                          MultiTransportCompanionInterface
      mc_events.h         what the UI subscribes to: message received,
                          ACK, advert/contact change, path change, login result
    config_io.*           config struct, import/export, web config:
                          Camillia's pattern, MeshCore fields
  linux/                  CardputerZero app (camillia-mt's linux/ pattern)
  scripts/release.sh      adapted from camillia-mt
  .github/workflows/      build.yml, release.yml (below)
```

- **UI and MeshCore layer.** The UI talks only to `src/mc/`.
  - That layer is the only code that includes meshcomod headers. It's the one
    place to fix when meshcomod's pinned tag moves.
  - In camillia-mt, the screens call `node_db`, `dm_mgr`, `channel_mgr` and
    `admin_client` directly. Each of those call sites is rewired to `mc/`. This
    is the bulk of the work.
- **Reference code.** wadamesh's `src/MyMesh.cpp`, `DataStore.cpp` and
  `helpers/esp32/*` are the working reference for driving meshcomod from a UI.
  Copy and adapt them with attribution rather than guessing.
- **meshcomod build flags.**
  - Pin `https://github.com/ALLFATHER-BV/meshcomod.git#core-vX.Y.Z`, the same
    way wadamesh does; start at `core-v1.19.0`.
  - Use `-DMC_VENDORED_TOUCH_APP` (or the equivalent) so meshcomod's own app
    files aren't compiled alongside ours.
- **Screens with no MeshCore equivalent** are removed, not stubbed:
  - Meshtastic remote admin, telemetry, traceroute, MQTT bridge and
    chat server.
  - Their config fields and web-config sections go with them.
- **New screens:**
  - repeater login and admin, using wadamesh's `RepeaterAdminApp` and
    `RepeaterAdminProto` as reference;
  - room servers;
  - path view and reset on a contact;
  - advert send (flood or zero-hop);
  - companion-link settings.
- **Identity.**
  - The MeshCore keypair is generated on first boot and stored in NVS under
    camillia-mc's own namespace.
  - Flashing camillia-mc over camillia-mt does not migrate settings or keys.
  - Config import and export carries the MeshCore identity only when the
    user explicitly asks for it.

## Build and release

### Repository creation

Do these in order:

1. Create the local checkout on the SSD:
   - `mkdir -p /Volumes/T7Shield/Projects/camillia/camillia-mc`
   - `git init -b main`
   - replace the empty `~/Projects/camillia-mc` with a symlink to it.
2. Create the GitHub repo:
   - `gh repo create oumike/camillia-mc --public --description "Camillia for Meshcore: MeshCore firmware with the Camillia UI"`
   - Public, like camillia-mt.
3. Copy these from camillia-mt and adapt them: `CLAUDE.md`,
   `.github/copilot-instructions.md`, `CONTRIBUTING.md`, `LICENSE`
   (GPL-3.0), `README.md`, `docs/BUILD.md`, `docs/HARDWARE.md`.
   - Rename the product to Camillia for Meshcore.
   - Drop Meshtastic references.
   - Keep the composite-PR and release rules.
4. Create the `composite` label (`gh label create composite`).
5. Create the `release` environment:
   - deployment branch policy: `main`, plus an `alpha` branch if alphas are
     used;
   - secret `OTA_SIGNING_KEY`: a **new** ECDSA key, not camillia-mt's (see
     OTA below);
   - secret `ANTHROPIC_API_KEY`, if `generate` notes are wanted.
6. First commit:
   - Contents: `LICENSE`, `README.md`, `.gitignore`, this design doc and the
     first implementation plan.
   - It's pushed straight to `main`, because a new repo needs a base before a
     PR can exist. Push it only when the user says to; this is the one direct
     push to `main`. *(Builder's call.)*
7. Everything after that goes through a composite PR, starting with the
   skeleton: `platformio.ini`, the copied project docs, and one board (the
   T-Deck) building a blank LVGL screen with meshcomod linked in.

### GitHub Actions (mirroring camillia-mt)

- **`build.yml`**
  - Triggers:
    - pushes to `main`, skipping `docs/**`, `README.md` and `.gitignore`;
    - pull requests into `main`;
    - concurrency group per ref, cancel in progress.
  - Jobs:
    - `guidelines` (PRs only): `tools/pr_guidelines.py` checks sign-off, SPDX
      headers and exact dependency versions.
    - `host-tests`: `python3 -m unittest`, plus `pio test -e native` for
      pure logic (message store, path formatting, config round-trip).
    - `build`: `pio run -e <env> --disable-auto-clean` for every env in
      `RELEASE_ENVS`, then `tools/flash_headroom.py --min-free 65536
      --require-all`, run over those envs.
    - `cardputer-zero` (`ubuntu-24.04-arm`): `linux/build.sh --deb`.
  - Must never publish assets; only release.yml signs and uploads.
- **`release.yml`**
  - Triggered by `workflow_dispatch` only, with these inputs:
    - `channel`: stable or alpha;
    - `version`;
    - `notes`: committed or generate;
    - `recreate`.
  - Concurrency group `release`, never cancelled.
  - Runs only from `main`, or from `alpha` for alpha releases.
  - In the `release` environment:
    - install the OTA key;
    - verify it matches `src/ota_signing_pubkey.h`;
    - `scripts/release.sh`: build every env, merge factory images, sign
      `-ota.bin`, tag, `gh release create`;
    - archive debug symbols;
    - remove the key.
  - Then a `cardputer-zero` job builds the `.deb` from the tag and uploads it
    to the release.
- **`scripts/release.sh`**
  - Adapted from camillia-mt's, with the same flags (`--pr`, `--dry-run`,
    `--from-main`, `--dist-only`, `--audit`, `--alpha`, `--version`).
  - Keeps the same composite-PR flow.
  - Asset names: `camillia-mc-<slug>-<version>.bin`, `-ota.bin` and `.sig`,
    using camillia-mt's slugs (`heltec` for `heltec-v4`, others unchanged).
  - CardputerZero asset: `camillia-mc-cardputer-zero-<version>_arm64.deb`.

### OTA

- Devices check `http://ota.camillia.sumat.org/mc-firmware/latest` (stable)
  and `/mc-firmware/latest-alpha`, and download
  `/mc-firmware/<tag>/camillia-mc-<slug>-<tag>-ota.bin`.
  - This mirrors camillia-mt's `/firmware/...` routes (`src/ota_update.cpp`).
- Images are signed with camillia-mc's own key. Separate URLs and separate
  keys mean neither firmware will install the other's image.

### Versioning

- **Builder's call:** start at `0.1.0`, and cut `1.0.0` when chat, channels,
  DMs, contacts and the map work on every board.
- Tags are `v<version>`, alphas `v<version>-alpha.<n>`, and special builds use
  `+` metadata, as in camillia-mt.

### CardputerZero App Store

- `linux/packaging/app-builder.json`:
  - `package_name: "camillia-mc"`;
  - `app_name: "Camillia for Meshcore"`;
  - `bin_name: "camillia-mc"`;
  - `source_repo: https://github.com/oumike/camillia-mc`;
  - a new `share_code`;
  - store summary and description written for MeshCore;
  - `Radio & Comms` category;
  - the same permissions as camillia-mt's;
  - its own icon and screenshots.
- It installs alongside `camillia`. Both use the Cap LoRa-1262, so only one
  should run at a time; the store description says so.
- Every release is published after it lands:
  - first `gh repo sync oumike/packages --source CardputerZero/packages --branch main`;
  - then, from `linux/packaging`, `czdev publish --deb <release .deb>`.

## Website: new section in camillia-mt-web

camillia-mt-web already serves two pages from one bundle: camillia-mt at `/`
and the chat server at `/cs/`. Add a third page, **`/mc/`**, the same way.

- **`src/App.jsx`**
  - `currentPage()` recognises `mc`.
  - `TITLES.mc = 'Camillia for Meshcore'`.
  - The `mc` branch renders an `McPage`.
  - The footer reads `mark="Camillia for Meshcore, GPLv3"` with
    `repo="oumike/camillia-mc"`.
- **`src/components/McPage.jsx`**
  - Hero and feature list written for MeshCore.
  - Devices section, using the shared `DEVICES` filtered to boards with a
    camillia-mc build. At launch that's all of them; the Cardputer shows only
    once its port ships.
  - Theme rail and screenshots, with camillia-mc screenshots.
  - `<Flasher product={MC_FIRMWARE} devices={...} />`.
  - Docs for MeshCore setup: region, advert, companion app.
- **`src/firmware.js`**
  - Add `MC_FIRMWARE`:
    - `name: 'Camillia for Meshcore'`;
    - `repo: 'oumike/camillia-mc'`;
    - `proxyBase: withBase('/mc-firmware')`;
    - `assetName`: the same slug table, with a `camillia-mc-` prefix and a
      `.deb` for `cardputer-zero`;
    - `fallbackVersion: null`.
  - Generalise `ASSET_SLUG` and `LINUX_ASSET` so both products can use them.
- **`src/components/Nav.jsx`**
  - Add `mc: 'oumike/camillia-mc'` and the `{ page: 'mc', suffix: '/mc',
    path: '/mc/' }` entry.
  - Every page links to the others.
- **`nginx.conf`**
  - Add `location = /mc-firmware/latest`, proxying
    `api.github.com/repos/oumike/camillia-mc/releases/latest`.
  - Add `/mc-firmware/latest-alpha` if camillia-mt has an equivalent; mirror
    whatever it does.
  - Add `location ~ ^/mc-firmware/(?<release_path>.+)$`, proxying
    `github.com/oumike/camillia-mc/releases/download/$release_path` and
    using the same redirect-following `@firmware_redirect` pattern.
- **`vite.config.js`**: add the `/mc-firmware/` dev proxy.
- **Deploy.**
  - nginx.conf is baked into the published image, so these changes need a
    camillia-mt-web release, not just an edit on the host.
  - After the release, deploy with
    `ssh mike@donut '~/Projects/camillia-mt-web/update-container.sh'`.
  - The camillia-mc firmware OTA routes depend on this deploy. Ship the
    website change before the first camillia-mc release that has OTA.

## Risks to resolve early (spike before full port)

1. **meshcomod on camillia-mt's platforms.**
   - Build meshcomod `core-v1.19.0` with the `tdeck` env on
     `espressif32@7.0.1`.
   - Build it with the `tanmatsu` env through PlatformIO Arduino 3.x.
   - If either fails, choose one of these:
     - patch meshcomod;
     - match wadamesh's platform for that board family;
     - build the P4 and Tanmatsu boards as ESP-IDF projects, as wadamesh
       does.
   - That choice changes the CI and release jobs for those boards, so make it
     before writing the workflows.
2. **Cardputer-Adv MeshCore port.** New radio and board glue (SX1262 on the Cap
   LoRa-1262), from `hw_cardputer.h`. Not tested on MeshCore by anyone yet.
3. **Rewiring the UI.** About 64k lines of `ui/*.inc` call camillia-mt's
   Meshtastic stores directly. Rewiring them screen by screen is most of the
   schedule.
4. **CardputerZero.**
   - **Decided:** meshcomod runs inside the app, driving the SX1262 through
     camillia-mt's existing CardputerZero radio code (`linux/hal`). It does
     not use MeshCoreRPI.
     - wadamesh's CardputerZero port talks to MeshCoreRPI over TCP
       `127.0.0.1:5000` instead, which limits it to what that protocol
       carries.
     - Running in-app keeps the full feature set and our own phone-app link,
       and keeps the rule that only `mc/` uses meshcomod. The `.deb` has no
       service dependency.
   - The work is adapting meshcomod's radio interface to camillia-mt's Linux
     SX1262 driver. That's the second new radio port, alongside the
     Cardputer-Adv.

## Message length

meshcomod caps text at 160 bytes (`MAX_TEXT_LEN`). A channel message is sent
as `"<name>: <text>"` inside those 160 bytes, so channel compose allows
`160 - (strlen(name) + 2)` bytes; DMs allow 160. Compose cuts at a whole UTF-8
character, so meshcomod never has to truncate.

## Left to the builder

- Board bring-up order: **the T-Deck Plus first (decided)**, then the rest in
  whatever order the builder chooses.
- How the `mc/` event interface is shaped, as long as only `mc/` includes
  meshcomod.
- How the message store works internally, and the NVS key layout.
- Which camillia-mt UI pieces to copy wholesale and which to rewrite.
- Website copy and screenshots.
