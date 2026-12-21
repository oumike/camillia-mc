# Web config as an app (camillia-mt style) — design

## Intent
The web config should feel like the same product as camillia-mt's: a header
with the node's state, a side rail, the device's own theme, and the extra
pages camillia-mt has (Live, Chat, Nodes, Utilities), on MeshCore data.

## Goals
- Header: node name, battery chip, GPS chip, public-key chip (click copies).
- Rail (>=720 px): Config with a link per section (highlighted on scroll),
  then Live, Chat, Nodes, Utilities. Phones: a bottom tab bar and a
  "Sections" sheet for Config.
- The page wears the device's current theme (presets and custom), with
  camillia-mt's contrast fix-ups (port of `web_theme.{h,cpp}` + host tests).
- Theme picker (swatch cards + filter) in Display; saving applies the theme to
  the device (palette + UI rebuild) and the page.
- Live: radio stats, ChUtil/AirTx and SNR/RSSI charts (the device's sample
  history), recently heard nodes (contacts by last advert, plus heard-not-added).
- Chat: channels and DM threads, history, send; live polling toggle.
- Nodes: contacts with type/favourite/location filters and search, detail,
  and a Leaflet map of positioned nodes (needs internet, as in camillia-mt).
- Utilities: send advert (zero-hop / flood), discovery with results, reboot.

## Non-goals
Files, remote VNC, onboarding, custom-theme editor, map downloads, reactions.

## Anti-goals
- No password; the approve-on-device gate covers every new route (JSON too).
- Private key never offered over the web.
- No large contiguous heap: CSS/JS live in flash and are served as
  `/app.css` and `/app.js` with a content hash in the URL (cached a year).

## Approach (agreed)
Port camillia-mt's shell (CSS, rail, tab bar, sheet) and theme code; keep
camillia-mc's form handling. Pages beyond Config fetch small JSON endpoints
(`/api/...`) rather than being rendered into the HTML.

## Left to the builder
Exact CSS trimming, JSON shapes, poll intervals (Live 2 s, Chat 3 s).
