# About Section Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A read-only About in device Settings and in the web config, with two QR codes generated offline.

**Architecture:**
- A Python script writes the QR module bitmaps into a committed header.
- `about_qr.{h,cpp}` (pure C++) holds the strings, module lookup and SVG builder.
- The device page builds I1 images from it, and the web config inlines the SVGs.

**Tech Stack:** Python and segno (generator only); C++ with LVGL 9.5; Unity host tests.

**Spec:** `docs/superpowers/specs/2026-12-21-about-section-design.md`

## Global Constraints

- **URLs:** `https://camillia.sumat.org/mc/` and `https://github.com/oumike`.
- **Text:**
  - Name: "Camillia for Meshcore".
  - Made-by: "Made by %s" with `Rhino (@oumike)`.
  - Bio: "Rhino builds Camillia: firmware for handheld LoRa devices, made so off-grid mesh chat feels like a real messaging app."
- **Translation:** the name, version and URLs are never translated.
- **Dependencies:** no runtime QR library, no `LV_USE_QRCODE`, no external JS/CDN.
- **Persistence:** none, and no new settings.
- **Validation:** `pio test -e native` and `pio run -e tdeck` only. Never flash, never push.
- **Commits:** by path, my hunks only; other uncommitted and TEMP code stays out.

## Review Focus

1. **Wrong module bit order** draws a mirrored or garbled QR. The test checks
   the three finder patterns at their corners.
2. **SVG with no quiet zone** won't scan on dark themes. The test checks the
   `viewBox` includes the 4-module margin and that the background rect is white.
3. **A URL changed without re-running the script.** The test checks that each
   header's encoded-URL string equals `kAboutUrl*`.
4. **Narrow screens** must stack the codes rather than clip them. That is
   layout logic, `aboutQrSideBySide(screenW, qrPx)`, and the test covers 320
   (side by side) and 170 (stacked).
5. **Translation fallback:** an untranslated "Made by %s" must still contain
   `%s` once. `tools/i18n_audit.py` (CI) covers this already.

---

### Task 1: Generator, data header, shared module

**Files:**
- Create: `tools/gen_about_qr.py`, `src/about_qr_data.h` (generated),
  `src/about_qr.h`, `src/about_qr.cpp`, `test/test_about_qr/test_main.cpp`.
- Modify: `platformio.ini`: add `+<about_qr.cpp>` wherever `+<main_lvgl.cpp>`
  is listed, and to the native env's sources if it filters.

**Interfaces (Produces):**
- Generated header: `struct AboutQrCode { const char *url; uint8_t size; const uint8_t *bits; };`
  and `extern const AboutQrCode kAboutQrSite, kAboutQrGithub;`.
- `bool aboutQrModule(const AboutQrCode &q, int x, int y)` returns true when
  the module is dark; out of range is false.
- `size_t aboutQrSvg(const AboutQrCode &q, char *out, size_t cap)` writes a
  `<svg>` with a 4-module quiet zone and one `<path>`. It returns the length,
  or 0 if `cap` is too small; the output is always NUL-terminated.
- `bool aboutQrSideBySide(int screenW, int qrPx)` returns
  `2*qrPx + 3*8 <= screenW`.
- `extern const char kAboutName[], kAboutMadeBy[], kAboutBio[], kAboutUrlSite[], kAboutUrlGithub[];`

- [ ] **Step 1:** Write the tests:
  - `test_finders`: dark at (0,0), (6,6), (size-1,0) and (0,size-1); light at (7,7).
  - `test_urls_match_header`.
  - `test_svg_quiet_zone`: `viewBox='0 0 size+8 size+8'`; contains `fill='#fff'`.
  - `test_svg_small_cap_returns_0`.
  - `test_side_by_side`: true for (320, 99); false for (170, 99).
- [ ] **Step 2:** Run `pio test -e native -f test_about_qr`. Expected: FAIL (the file is missing).
- [ ] **Step 3:** Write the script with segno: `error='m'`, `boost_error=False`,
  smallest version. Run it to write the header, with a do-not-edit banner
  naming the script. Then implement `about_qr.cpp`; the path uses one
  `M x y h1v1h-1z` per dark module, offset by 4.
- [ ] **Step 4:** Run `pio test -e native`. Expected: all pass.
- [ ] **Step 5:** Commit these files by path.

### Task 2: Device About page

**Files:** Modify `src/ui/22_settings.inc` (my hunks only), `src/main_lvgl.cpp`
(include `about_qr.h` if it is not reachable), and `lang/*.lang` (nothing
needed: the English fallback covers it).

**Interfaces:**
- Consumes Task 1.
- Produces `openAboutModal()` and `closeAboutModal()`, declared in
  `01_core.inc` next to `openLegendModal`.

- [ ] **Step 1:** Add the row `{SET_ABOUT, TR_NOOP("About")}` after `SET_HELP`.
  Its value text is `APP_VERSION`. Activating it calls `openAboutModal()`
  async, the way Help does.
- [ ] **Step 2:** Build the page, modelled on the legend modal:
  - a scroll body with the name and version, `TR("Made by %s")`, and `TR(kAboutBio)`;
  - per code, an `LV_COLOR_FORMAT_I1` buffer (palette: white, black) at
    scale `max(1, min(4, avail/(size+4)))`, from `lv_malloc` and freed on close;
  - the URL label under each code;
  - a flex row when `aboutQrSideBySide`, a column otherwise.

  Keys: up/down scroll; any other key closes and reopens Settings at the About
  row. A tap on the header closes it too.
- [ ] **Step 3:** Run `pio run -e tdeck`. Expected: SUCCESS; report the flash delta.
- [ ] **Step 4:** Commit by path, staging only these hunks.

### Task 3: Web config About tab

**Files:** Modify `src/web_config.cpp` (my hunks only) and `src/web_assets.h`
if the tab router needs the new id.

- [ ] **Step 1:**
  - Add the `tab-about` panel: name and `APP_VERSION`, made-by, bio, and two
    figures, each an `aboutQrSvg` plus an `<a href>` with the URL.
  - Append `<a data-tab=about href='#about'>About</a>` last in the rail, and an
    icon link last in `kTabIcons`.
  - Escape nothing dynamic: all the strings are constants.
- [ ] **Step 2:** Run `pio run -e tdeck`. Then check the page HTML for the SVG
  through a host-side render of `aboutQrSvg` (already tested).
- [ ] **Step 3:** Update `docs/USE.md` with an About line (my hunk only). Commit by path.
