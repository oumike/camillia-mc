# Camillia for Meshcore Copilot Instructions

This repository is ESP32 firmware for MeshCore handhelds, with the Camillia UI
from camillia-mt. Treat this file as the default operating guide for
AI-assisted work in this workspace, alongside `CLAUDE.md`.

## Goals

- Keep changes safe on real hardware.
- Keep changes small and target-specific.
- Prefer clear evidence over assumptions.

## Hardware And Build Truth Sources

Use these files as the source of truth before changing board-specific behavior:

- `platformio.ini` for build environments and board flags.
- `src/hal/hw_<board>.h` (e.g. `src/hal/hw_tdeck.h`)
- `src/mc/mc_target.{h,cpp}` for the radio and board wiring MeshCore uses.
- `docs/HARDWARE.md`

Do not invent pin maps, bus addresses, or peripheral wiring. For T-Deck Plus
hardware, copy the working approach from camillia-mt, wadamesh or meshcomod and
cite it.

## Requesting Work

"New ticket" means **open a GitHub issue and stop there**. It is a request to
file the work, not to do it. Write the issue and report the issue number; do not
create a branch, write code, or push anything.

Implementation is a separate, explicit ask ("implement", "fix", "build this",
"work issue #12"). When a request could be read either way, ask which is wanted
before writing code.

## Default Workflow

1. Scope
   - Identify target environment(s) in `platformio.ini`.
   - Identify affected modules in `src/`, `src/mc/` and `src/ui/`.
2. Implement
   - Apply the smallest possible patch.
   - Keep meshcomod headers inside `src/mc/`; the UI uses `McMesh` only.
3. Validate
   - `pio test -e native` for host-testable logic; `pio run -e <env>` for the
     board the user is testing on.
   - If validation is skipped, say so explicitly.
4. Summarize
   - Report changed files, behavior impact, and any residual risk.

## Non-Negotiables

- Never flash.
- Do not claim hardware success without evidence (serial logs, measured behavior,
  or user confirmation).
- Stay interoperable with stock MeshCore firmware and the MeshCore phone apps.
- Do not rewrite unrelated code during targeted fixes.
- Never call `nvs_flash_erase`: under bmorcelli's Launcher NVS is shared. A
  factory reset clears only our own namespaces (`cmc`, `cmc_id`).

## Build Targets

Every shipping environment is listed, one per line, in `RELEASE_ENVS`:

- `tdeck` (LilyGo T-Deck Plus)
- `m9` (Elecrow ThinkNode M9)
- `p4-amoled-sx1262`, `p4-amoled-lr2021` (LilyGo T-Display P4 AMOLED)
- `tanmatsu` (Nicolai Electronics Tanmatsu)
- `wio-tracker-l2` (Seeed Wio Tracker L2)
- `mesh-deck` (Attaky Mesh Deck 1.0, also with the LoRa Pager / Pager 1W)
- `crowpanel-35` (Elecrow CrowPanel Advance 3.5")
- `tlora-pager-tft` (LilyGo T-LoRa Pager)
- `tdeck-pro` (LilyGo T-Deck Pro V1.1, e-paper)

`native` is the host-test environment.

## Config And Persistence

- UI settings: the `McConfig` blob in NVS namespace `cmc` (`src/config_io.h`,
  `src/config_store.cpp`). Append new fields only, with safe defaults, and keep
  older saved blobs loading.
- Mesh settings: separate NVS keys in `src/mc/mc_prefs.*` (radio, node name,
  location sharing, GPS, companion).
- Identity: `/cmc/identity` on LittleFS plus a copy in NVS namespace `cmc_id`
  (`src/mc/mc_datastore.*`). Contacts, channels and message history also live
  under `/cmc/` on LittleFS.
- Config import/export (`src/config_io.cpp`, `src/mc/mc_cfg_text.*`) and the
  web config (`src/web_config.cpp`) must stay in step with the device UI. The
  private key is exported only when the user asks for it, and never over the
  web config.

## Safety-Critical Repo Conventions

- Preserve identity-sensitive behavior (node identity and key material) unless
  user intent is explicit.
- Everything from the air, the phone app, the web config or an SD card is
  untrusted: bounds-check lengths before reading.

If a request is ambiguous on target board or acceptance criteria, ask one short
clarifying question before editing.
