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
