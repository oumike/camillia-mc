# Building Camillia for MeshCore

Camillia for MeshCore builds with [PlatformIO](https://platformio.org/). Every
shipping board is listed, one env per line, in [`RELEASE_ENVS`](../RELEASE_ENVS);
today that is `tdeck` (LilyGo T-Deck Plus), `m9` (Elecrow ThinkNode M9),
`wio-tracker-l2` (Seeed Wio Tracker L2), `mesh-deck` (Attaky Mesh Deck 1.0, with
or without the LoRa Pager), `crowpanel-35` (Elecrow CrowPanel Advance 3.5"),
`tlora-pager-tft` (LilyGo T-LoRa Pager), `tdeck-pro` (LilyGo T-Deck Pro),
`p4-amoled-sx1262` and `p4-amoled-lr2021` (LilyGo T-Display P4 AMOLED) and
`tanmatsu` (Nicolai Electronics Tanmatsu). See [HARDWARE.md](HARDWARE.md) for
the boards themselves.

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

The ESP32-P4 boards (`p4-amoled-sx1262`, `p4-amoled-lr2021`, `tanmatsu`) build
on the pioarduino platform, whose Arduino core has the same package name as the
official espressif32 one, so they use a PlatformIO core dir of their own, as
camillia-mt does:

```
PLATFORMIO_CORE_DIR=$HOME/.platformio-p4 pio run -e tanmatsu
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
- **CardputerZero .deb:** `linux/build.sh --deb`.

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

Verified on hardware; see [HARDWARE.md](HARDWARE.md).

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

### Elecrow ThinkNode M9 (`m9`)

- Uses the custom board definition `boards/thinknode_m9.json` (from
  camillia-mt).
- The LR1110 radio builds with `USE_LR1110` and meshcomod's
  `CustomLR1110Wrapper`; `tools/patch_radiolib_lr11x0.py` patches RadioLib
  7.8.1 at build time and fails the build if RadioLib drifts.
- Console is a USB-UART bridge (`ARDUINO_USB_CDC_ON_BOOT=0`).

### Attaky Mesh Deck 1.0 (`mesh-deck`)

- One image covers the stock LoRa Junior module, the LoRa Pager and the LoRa
  Pager 1W. The Pager is found at boot; the 1W is a setting.
- Console is UART0 through the board's USB-UART bridge
  (`ARDUINO_USB_CDC_ON_BOOT=0`, `ARDUINO_USB_MODE=0`).
- esptool leaves the board halted after upload (`no_reset`): power-cycle it to
  boot, as with camillia-mt.

### Elecrow CrowPanel Advance 3.5" (`crowpanel-35`)

```
pio run -e crowpanel-35
scripts/build-upload-monitor.sh --crowpanel-35 --just-build
```

- Touch-only, landscape unless turned in Settings. Pins and radio wiring are in
  [HARDWARE.md](HARDWARE.md).
- The log is on UART0, through the board's USB-UART bridge. The serial commands
  also answer on the ESP32-S3's own USB.
- GPIO0 is both the BOOT button and the radio's chip select: hold it only to
  enter download mode.

### LilyGo T-LoRa Pager (`tlora-pager-tft`)

```
pio run -e tlora-pager-tft
scripts/build-upload-monitor.sh --pager --just-build
```

- For the SX1262 model only; the LR1121 one has a different radio.
- The log and serial commands are on the ESP32-S3's own USB. If it will not
  enter download mode by itself, hold **BOOT** while plugging it in.
- The PSRAM is quad (`qio_qspi`), not octal as on the T-Deck.

### LilyGo T-Deck Pro (`tdeck-pro`)

```
pio run -e tdeck-pro
scripts/build-upload-monitor.sh --tdeck-pro --just-build
```

- The log and serial commands are on the ESP32-S3's own USB. If it will not
  enter download mode by itself, hold **BOOT** while plugging it in.
- The PSRAM is quad (`qio_qspi`), not octal as on the T-Deck Plus.
- The screen is 1-bit e-paper. LVGL renders one bit per pixel, and
  [`src/ui/00_paper.inc`](../src/ui/00_paper.inc) turns every screen's colours
  into ink and paper; read it before styling anything.

### LilyGo T-Display P4 (`p4-amoled-sx1262`, `p4-amoled-lr2021`)

```
PLATFORMIO_CORE_DIR=$HOME/.platformio-p4 pio run -e p4-amoled-sx1262
scripts/build-upload-monitor.sh --p4-amoled-sx1262 --just-build
```

- Two environments, one per radio chip: check which your board has. The wrong
  one starts, but reports no radio.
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

### M5Stack CardputerZero (Linux)

The CardputerZero runs Debian on a Raspberry Pi CM0, so it gets Linux programs,
not a firmware image, and nothing is flashed. It is not a PlatformIO env and is
not in `RELEASE_ENVS`. `linux/` compiles the shared sources as
`DEVICE_CARDPUTER_ZERO` over stand-ins for the Arduino and ESP-IDF APIs in
`linux/app/`, into:

- `camillia-mc`, the app its launcher starts, drawing the LVGL interface on the LCD;
- `camillia-mc-gtk`, the desktop app (`linux/gtk/`): GTK 3 windows on one
  thread, the mesh on another, sharing only `gtk/core_host.h`;
- `camillia-mc-desktop`, the LVGL interface in a window, for development. The
  package installs a link of that name to `camillia-mc-gtk` instead.

**Build** (Docker; native on Apple Silicon and arm64 Linux): `linux/build.sh`.
`--deb` also writes `dist/camillia-mc-cardputer-zero-<VERSION>_arm64.deb`.
`build.yml` builds the package on every pull request and `release.yml` attaches
it to each release.

**App Store:** a stable release also submits the `.deb` to the CardputerZero App
Store, as a pull request to CardputerZero/packages. The job signs in with the
`CZDEV_CREDENTIALS` secret of the `store` environment: the maintainer's
`~/.czdev/credentials`, from `czdev login`.

**Install:** on the Zero, `sudo apt install ./camillia-mc-cardputer-zero-<VERSION>_arm64.deb`.
For development, `scripts/build-upload-monitor.sh --cardputer-zero --cz-host=user@host`
builds the package and installs it over ssh, and `linux/build.sh --deploy
user@host --install` copies the binaries without packaging them
(`sudo ~/camillia-mc/install.sh --remove` undoes that; do so before installing
the package). It installs beside Camillia for Meshtastic, but only one program
at a time can use the radio.

**Data** is in `~/.config/camillia-mc` (or `$CAMILLIA_MC_HOME`), shared by the
apps, with the last run's `app.log`. A lock keeps one copy running.

**Without the hardware:** configure CMake with `-DCMC_SIM_RADIO=ON` and the
radio is simulated: copies running on one computer, each with its own
`CAMILLIA_MC_HOME`, hear each other. Never package such a build.
