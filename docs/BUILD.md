# Building Camillia for Meshcore

Camillia for Meshcore builds with [PlatformIO](https://platformio.org/). Every
shipping board is listed, one env per line, in [`RELEASE_ENVS`](../RELEASE_ENVS);
today that is `tdeck` (LilyGo T-Deck Plus), `m9` (Elecrow ThinkNode M9),
`mesh-deck` (Attaky Mesh Deck 1.0), `crowpanel-35` and `crowpanel-50` (Elecrow
CrowPanel Advance 3.5" and 5.0"). See [HARDWARE.md](HARDWARE.md) for the
boards themselves.

## Install PlatformIO

```
python3 -m pip install --user platformio
```

or install the PlatformIO extension for VS Code. The first build downloads the
ESP32 toolchain (`espressif32@7.0.1`, Arduino 2.0.17) and every library in
`platformio.ini`, including MeshCore from
[meshcomod](https://github.com/ALLFATHER-BV/meshcomod), pinned to a commit.

## Get the source

```
git clone https://github.com/oumike/camillia-mc.git
cd camillia-mc
```

## Build (no flashing)

```
pio run -e tdeck
```

The ESP32-P4 boards (`p4-amoled-sx1262`, `p4-amoled-lr2021`, `tanmatsu`)
build on the pioarduino platform, whose Arduino core has the same package name
as the official espressif32 one, so they use a PlatformIO core dir of their
own, as camillia-mt does:

```
PLATFORMIO_CORE_DIR=$HOME/.platformio-p4 pio run -e p4-amoled-sx1262
```

`scripts/release.sh` and CI do this for you (`CAMILLIA_P4_PIO_CORE_DIR`
overrides the path).

The image lands in `.pio/build/tdeck/firmware.bin`. Pre-build scripts in
`tools/` regenerate `src/release_notes.h`, `src/i18n_builtin.h` and the app
version, and patch LovyanGFX's DMA descriptor allocation, as camillia-mt does.

Or build every board in `platformio.ini` (no device needed), with a pass/fail
summary:

```
scripts/build-upload-monitor.sh --just-build
```

Check how much of the 6.25 MB app slot the image uses:

```
python3 tools/flash_headroom.py --min-free 65536 --require-all
```

## Build and flash

Flashing over USB replaces whatever firmware is on the device, including
Camillia for Meshtastic; switching back means reflashing that one.

```
scripts/build-upload-monitor.sh --tdeck
```

builds, uploads and opens the serial monitor, printing the image's SHA256 so
you can match it against the boot log. `--fullclean` rebuilds from scratch;
`--erase` wipes the whole flash first, including the node identity and
anything bmorcelli's Launcher installed. By hand, that is
`pio run -e tdeck -t upload` then `pio device monitor -b 115200`.

On the first boot the device creates a new MeshCore identity and stores it on
its LittleFS partition, with a copy in NVS. Settings export (Settings → Export)
can include the private key if you ask for it, so you can move the identity to
another device.

For using the firmware once it is installed, see [USE.md](USE.md).

## Unit tests

Logic that does not need the hardware (message history and ACK states, channel
keys, contact formatting, map maths, settings text, repeater replies, companion
frames) has host tests under `test/`:

```
pio test -e native
```

## Contributing and CI

[CONTRIBUTING.md](../CONTRIBUTING.md) has the rules. Every push to a pull
request runs [`.github/workflows/build.yml`](../.github/workflows/build.yml):

- **Contribution guidelines** (PRs only): `python3 tools/pr_guidelines.py BASE
  HEAD` checks sign-off, SPDX headers on new files and exact dependency
  versions. Run it locally with `python3 tools/pr_guidelines.py origin/main HEAD`.
- **Host tests:** `pio test -e native`.
- **Build:** `python3 tools/i18n_audit.py`, then `pio run` for every env in
  `RELEASE_ENVS`, then the flash headroom check (fails under 64 KB free).
- **CardputerZero .deb:** `linux/build.sh --deb` on an arm64 runner (see
  [M5Stack CardputerZero](#m5stack-cardputerzero-linux)).

## Releasing

Releases run from `main` (or `alpha`) through
[`.github/workflows/release.yml`](../.github/workflows/release.yml), started by
hand (`workflow_dispatch`: channel, version, notes, recreate) or by
`./scripts/release.sh`, in the `release` environment. The workflow installs the
`OTA_SIGNING_KEY` secret, checks it against `src/ota_signing_pubkey.h`, runs the
host tests, builds every env in `RELEASE_ENVS`, publishes the GitHub release
and keeps the `.elf` files as a debug-symbol artifact.

```
./scripts/release.sh --check-targets              # validate RELEASE_ENVS
./scripts/release.sh --dry-run --version 0.1.0    # preview, changes nothing
./scripts/release.sh --dist-only --version 0.1.0  # images into dist/, local only
```

`--dist-only` signs the OTA image when `ota_signing_key.pem` (git-ignored) is
at the repo root. Assets per board:

| Asset | Use |
| --- | --- |
| `camillia-mc-<board>-v<version>.bin` | merged factory image, flash at 0x0; installed by bmorcelli's Launcher |
| `camillia-mc-<board>-v<version>-ota.bin` | app image for over-the-air updates |
| `camillia-mc-<board>-v<version>-ota.bin.sig` | ECDSA P-256 / SHA-256 signature of the OTA image |
| `flash.sh` | USB flashing helper |

### Over-the-air updates

**Settings → Firmware Update** checks
`http://ota.camillia.sumat.org/mc-firmware/latest` (or `latest-alpha`), and
installs `/mc-firmware/<tag>/camillia-mc-<board>-<tag>-ota.bin` once its `.sig`
verifies against the key built into the firmware. Plain HTTP is enough: the
signature, not the transport, is what makes an image trusted. Each image also
carries a `CMC-APP-VERSION:<tag>` marker under that signature; the device
refuses an image whose marker is not the tag it asked for, or is older than
what it runs (bar a deliberate switch between the stable and alpha tracks), so
an older signed release can't be replayed onto it. The proxy relays
GitHub's `releases/latest` and `releases` JSON (with `tag_name` and
`prerelease`) and the release assets. A firmware installed by bmorcelli's
Launcher does not update itself, because the other OTA slot belongs to
Launcher; update it through Launcher. Only the dual-slot layout of the factory
image (`partitions_16mb_fs.csv`) updates over the air.

## Board-specific notes

### LilyGo T-Deck Plus (`tdeck`)

- The TFT, SD card and SX1262 share one SPI bus, all driven from the Arduino
  loop task.
- meshcomod ships its own `lv_conf.h`; `platformio.ini` points LVGL at
  `src/lv_conf.h` by path so ours wins.
- Screen-off light-sleep naps are disabled while the radio runs, so no packet
  is missed; idle current is somewhat higher than camillia-mt's.

### Seeed Wio Tracker L2 (`wio-tracker-l2`)

New and untested on hardware; see [HARDWARE.md](HARDWARE.md).

```
pio run -e wio-tracker-l2
scripts/build-upload-monitor.sh --wio --just-build
```

- **LovyanGFX 1.2.27** for this env only: its NV3031B panel driver first
  appears in that release. `tdeck` stays on 1.2.35, and PlatformIO keeps each
  env's libraries apart.
- **Partition table:** `partitions_16mb_wio.csv`, from camillia-mt: two 6 MB
  app slots, nvs at 0xC10000, coredump, and a 3.8 MB LittleFS partition that
  holds `/cmc/` (identity, contacts, channels, history).
- **OTA and Launcher:** the factory image (`camillia-mc-wio-tracker-l2-<tag>.bin`)
  writes this table, and **Settings → Firmware Update** then fetches
  `camillia-mc-wio-tracker-l2-<tag>-ota.bin` like any other board. An OTA
  update never rewrites the partition table. Installed by bmorcelli's Launcher,
  it runs under Launcher's table and updates through Launcher, as on the
  T-Deck. There are no camillia-mc Wio units in the field yet, so no migration
  is needed; a device that ran camillia-mt or other firmware with a different
  table needs one USB flash of the factory image, which starts it with empty
  NVS.
- **Audio:** arduino-audio-driver, trimmed to the ES8311 by
  `tools/patch_audio_driver_codecs.py` (from camillia-mt).
- The env adds the Arduino `FS` library's include path by hand: `SD_MMC.h`
  includes `FS.h` in a way the `deep+` library finder misses.

### M5Stack CardputerZero (Linux)

The CardputerZero runs Debian on a Raspberry Pi CM0, so it gets a Linux program
rather than a PlatformIO env, ported from camillia-mt's `linux/`.
`linux/CMakeLists.txt` builds the shared firmware (`src/main_lvgl.cpp`, the
sources `[env:tdeck]`'s `build_src_filter` lists, and meshcomod at the commit
`platformio.ini` pins) for Linux as `DEVICE_CARDPUTER_ZERO`, over stand-ins for
the Arduino and ESP-IDF APIs in `linux/app/`. meshcomod runs inside the app and
drives the Cap LoRa-1262's SX1262 through camillia-mt's spidev/GPIO HAL
(`linux/hal/`), wired in by the Linux arm of `src/mc/mc_target.cpp`. The phone
companion (BLE/USB) is off on this board.

It makes two programs:

- `camillia-mc`, full-screen on the Zero's LCD, started from its launcher
  (APPLaunch) and driven from the keypad;
- `camillia-mc-desktop`, the same 320x170 interface in an SDL window at 2x on
  the Pi desktop, keyboard-driven, from the desktop menu's Radio submenu.

**Build** (Docker, any host that can run `linux/arm64` containers; native on
Apple Silicon): `linux/build.sh`. It builds a Debian 13 image, fetches the
library versions `platformio.ini` pins (configure fails if they drift) and
writes `linux/build/camillia-mc` and `camillia-mc-desktop`.

**Package:** `linux/build.sh --deb` also writes
`dist/camillia-mc-cardputer-zero-<VERSION>_arm64.deb` (CPack). It installs
under `/usr/share/APPLaunch` and `/usr/share/camillia-mc`, and every file
carries the `camillia-mc` name, so it installs beside camillia-mt's `camillia`
package. Both use the Cap LoRa-1262, so run only one at a time; the radio's
GPIO lines are claimed at start, so the second one reports the radio as failed.
Install it on the Zero with
`sudo apt install ./camillia-mc-cardputer-zero-<VERSION>_arm64.deb`, or copy
`linux/install/` and the two binaries over and run `sudo ./install.sh`
(`--remove` undoes it and keeps the data). The user who starts the app needs
the `spi`, `gpio`, `i2c`, `dialout`, `video` and `input` groups. The package
version is `VERSION` without its `v`. `release.yml` builds it on an arm64
runner and attaches it to each release; `build.yml` builds it on every PR.

**App Store:** the listing is `linux/packaging/app-builder.json` (package
`camillia-mc`, "Camillia for Meshcore", share code `CMMC`), with its icon and
320x170 screenshots under `linux/packaging/store/`. Publishing uses M5Stack's
`czdev` from [AppBuilder](https://github.com/CardputerZero/AppBuilder).
`release.yml`'s `app-store` job does it after every stable release: it signs in
with the `store` environment's `CZDEV_CREDENTIALS` secret (the maintainer's
`~/.czdev/credentials`, restricted to `main`), syncs the maintainer's
`packages` fork and runs `czdev publish` on the release's .deb. If that token
is revoked, run `czdev login` and update the secret with
`gh secret set CZDEV_CREDENTIALS --env store < ~/.czdev/credentials`. To
publish by hand, as a fallback only, from `linux/packaging/` run `czdev login`
once, then `czdev publish --deb <path to the release .deb>`. It checks the
package and the listing against the store's policy, uploads the .deb and opens
a pull request on `CardputerZero/packages`. The first release of a package also
needs a video of the app running on the device posted on that pull request.

**Data** lives in `~/.config/camillia-mc` (or `$CAMILLIA_MC_HOME`): `nvs/`
holds what Preferences keeps in NVS on other boards (namespaces `cmc` and
`cmc_id`), `fs/cmc/` what they keep under `/cmc/` on LittleFS (identity,
contacts, channels, history), and `app.log` the last run's log.

### Elecrow ThinkNode M9 (`m9`)

- Uses the custom board definition `boards/thinknode_m9.json` (from
  camillia-mt).
- The LR1110 radio builds with `USE_LR1110` and meshcomod's
  `CustomLR1110Wrapper`; `tools/patch_radiolib_lr11x0.py` patches RadioLib
  7.8.1 at build time and fails the build if RadioLib drifts.
- Console is a USB-UART bridge (`ARDUINO_USB_CDC_ON_BOOT=0`).

### Attaky Mesh Deck 1.0 (`mesh-deck`)

- Console is UART0 through the board's USB-UART bridge
  (`ARDUINO_USB_CDC_ON_BOOT=0`, `ARDUINO_USB_MODE=0`).
- esptool leaves the board halted after upload (`no_reset`): power-cycle it to
  boot, as with camillia-mt.

### Elecrow CrowPanel Advance 3.5" / 5.0" (`crowpanel-35`, `crowpanel-50`)

- `crowpanel-50` extends `crowpanel-35`.
- The 5.0" env builds for V1.1+ boards; V1.0 boards need `-D P_LORA_NSS=0
  -DCROWPANEL_50_HW_V10=1` (see HARDWARE.md).
- Both are touch-only and have no keyboard.

### LilyGo T-Display P4 (`p4-amoled-sx1262`, `p4-amoled-lr2021`)

- Flash the factory image over USB the first time: its partition table is
  new.
- The P4 has no radio of its own for Wi-Fi or Bluetooth. Its ESP32-C6 runs
  ESP-Hosted, and Wi-Fi (web config, OTA) needs v2.12.13, the version the
  pioarduino framework pins. A release ships it as
  `camillia-mc-tdisplay-p4-c6-esp-hosted-v2.12.13-coproc.bin`; write it through
  the C6's own UART with `scripts/flash-tdisplay-p4-c6.sh <port> [image]`
  (hold the C6's BOOT, tap its RESET, release BOOT first).
- No BLE companion on this board (`MC_BLE_COMPANION=0`).

### Nicolai Electronics Tanmatsu (`tanmatsu`)

- The SX1262 belongs to the ESP32-C6, which runs the vendor's firmware; the P4
  reaches it over ESP-Hosted. Do not flash ESP-Hosted onto this C6.
- No BLE companion on this board (`MC_BLE_COMPANION=0`).
