# Camillia for Meshcore — working conventions

MeshCore firmware for ESP32 handheld LoRa devices with the Camillia UI from
[camillia-mt](https://github.com/oumike/camillia-mt). The first board is the
LilyGo T-Deck Plus (`tdeck`); `RELEASE_ENVS` lists every board that ships.

- **MeshCore** comes from the pinned
  [meshcomod](https://github.com/ALLFATHER-BV/meshcomod) library. Only
  `src/mc/` includes its headers. The UI reaches the mesh through `McMesh`
  (`src/mc/mc_mesh.h`), whose public methods take its lock, and learns about
  changes from `mcPollEvent` (`src/mc/mc_events.h`).
- **The UI** is `src/main_lvgl.cpp`, split into ordered fragments,
  `src/ui/NN_*.inc`, that it `#include`s and compiles as one file: put new UI
  code in the fragment for its screen, after anything it uses. LVGL, the mesh
  and the companion link all run on the Arduino loop task.
- **Host tests** for pure logic live under `test/` (`pio test -e native`).

See `docs/BUILD.md` for building and `CONTRIBUTING.md` for the rules CI checks.

## Every change goes through a pull request

Only the user and GitHub Actions push to `main` directly. Claude pushes to
`main` only when the user gives a direct command to do so for that specific
change; otherwise every change goes through a PR. CI (`build.yml`) runs the
host tests and builds every environment in `RELEASE_ENVS` on each push to a PR.

### The composite PR

Firmware changes made at the user's request accumulate in one open **composite
PR**. When the user asks to add a change to "the PR" or "the composite PR":

1. **Find it:** `gh pr list --base main --state open --label composite`.
   - None: create a branch `next/<YYYY-MM-DD>` from an up-to-date `main` and
     open a **draft** PR into `main` with the `composite` label. Create the
     label first if it does not exist (`gh label create composite`).
   - One: check out its branch and bring it up to date with its remote.
   - Two or more: ask the user which one.
   - The user can always name a different PR or ask for a new one.
2. **Commit and push** the change to that branch.
3. **Rewrite the PR description in full** every time, so it describes
   everything in the PR (not an append-only log). It is what the release notes
   are written from. Sections:
   - **Summary** — one or two lines on what the PR is about.
   - **Changes** — one bullet per change: the user-facing effect first, then a
     short technical note and the boards affected.
   - **Testing** — what was built, flashed or tested, and what was not.
   - **Notes for release** — anything the release notes must call out (config
     migration, USB reflash needed, behaviour changes). Omit when empty.
4. **Retitle** the PR to match its content.
5. **Mark it ready** (`gh pr ready <n>`) only when the user says it is ready.

The `composite` label only marks which PR is Claude's to add to. Any
developer's non-draft PR into `main` with a passing Build can be released.

## Releasing

Releases are the user's to start, and the user picks the version. Never flash a
device unless asked.

`./scripts/release.sh` releases one ready PR into `main`: it checks the PR's
Build passed and merges cleanly, writes the release notes for review, merges
it, commits the notes and dispatches
[`.github/workflows/release.yml`](.github/workflows/release.yml), which
builds every env in `RELEASE_ENVS`, signs the OTA image and publishes the GitHub
release. `--dry-run [--version V]` previews offline and changes nothing;
`--check-targets` validates the board list; `--pr N` picks a PR or resumes one
whose PR was merged; `--from-main` releases `main` without a PR, for
emergencies; `--alpha` cuts a prerelease. `--dist-only [--version V]` builds the
release images into `dist/` from the working tree and releases nothing. Name
special builds with `+` metadata (e.g. `0.1.1+bob`), never `-`, which would put
devices on the alpha track.

Per board the release publishes `camillia-mc-<board>-<tag>.bin` (merged
factory image at 0x0, the one bmorcelli's Launcher installs),
`-ota.bin` and `-ota.bin.sig` (ECDSA P-256 over the OTA image). Devices verify
the signature against `src/ota_signing_pubkey.h`; the private key is the
`OTA_SIGNING_KEY` secret of the `release` environment (locally
`ota_signing_key.pem`, git-ignored; never commit or print it). Devices fetch
updates from `http://ota.camillia.sumat.org/mc-firmware/` (see docs/BUILD.md).

