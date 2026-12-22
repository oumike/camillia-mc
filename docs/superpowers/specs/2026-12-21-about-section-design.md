# About section — design

Approved 2026-12-21.

## Intent

A read-only "About" in Settings on the device and in the web config. It
credits the author and points people at the website and GitHub.

## Goals

The About shows:

- "Camillia for Meshcore" and the firmware version;
- "Made by Rhino (@oumike)";
- the bio;
- two QR codes, each with its address printed under it:
  - `https://camillia.sumat.org/mc/` (the Meshcore page; it goes live with
    the next website release);
  - `https://github.com/oumike`.

## Non-goals

- no new settings;
- nothing persisted;
- no runtime QR library;
- no `LV_USE_QRCODE`;
- no external JS or CDN in the web page.

## Approaches

1. **Generated header, chosen.** `tools/gen_about_qr.py` encodes both URLs once
   and writes the module bitmaps into a committed `src/about_qr_data.h`. The
   device draws the bitmaps, and the web page turns them into SVG.
2. **Runtime QR library.** Rejected: it costs flash and is ruled out.
3. **LVGL's QR widget.** Rejected: ruled out.

## Design

### The QR data

- **Script:** `tools/gen_about_qr.py`.
  - It uses `segno` (needed only to re-run the script, not to build).
  - ECC M, the smallest version that fits.
  - It writes `src/about_qr_data.h`: for each code, the size and the modules
    packed 1 bit each, row-major, MSB first, no quiet zone.
- **Shared code:** `src/about_qr.{h,cpp}`, pure C++ and host-testable, holds:
  - the strings: name, made-by, bio, URLs;
  - `aboutQrModule()`;
  - `aboutQrSvg()`, which builds one `<path>` with a quiet zone.

  Tested in `test/test_about_qr/`.

### Device (`src/ui/22_settings.inc`)

- **Entry:** a `SET_ABOUT` row, "About", after "Keys and symbols". Its value is
  `APP_VERSION`.
- **Page:** it opens a full-screen read-only page modelled on Help.
  - Up/down scroll it.
  - Any other key, or a tap on the header, closes it and returns to Settings.
- **QR codes:** each is an `LV_COLOR_FORMAT_I1` image built at runtime at an
  integer scale, with a 2-module quiet zone.
  - Side by side when both fit the screen width; stacked otherwise.
  - Each has its full URL printed under it.
- **Translation:** "About", "Made by %s" and the bio go through `TR()`. The
  name, the version and the URLs never do.

### Web config (`src/web_config.cpp`)

- An "About" tab, last in the rail and in the bottom tab bar.
- The same text, with the links as `<a>`s.
- The QR codes as inline SVG from `aboutQrSvg()`.

### Targets

Every target that builds `main_lvgl.cpp` also builds `about_qr.cpp`.

## Left to the builder

The exact pixel scale, colours (theme vs. plain black on white: the QR codes
stay black on white for scanners), and the tab icon.
