# Tools screen and Contacts redesign

Approved in conversation, 2026-12-21.

## Intent

**Tools** today is a list of repeaters and room servers. That list belongs
with the contacts it is made from. Tools becomes a screen of buttons for radio
tools.

**Contacts** today is split into two columns on a 320 px wide screen. Neither
column has room, so it becomes a single list. Each contact opens its own info
screen.

## Goals

- **Tools** is a button grid with three buttons:
  - **(U) Channel util:** a chart of channel utilisation and our own transmit
    airtime.
  - **(S) Signal:** a chart of SNR and RSSI, plus the noise floor and packet
    counters.
  - **(D) Discovery:** sends a zero-hop discover request and lists the
    repeaters that answer.
- **Contacts** has a **Repeaters & rooms** button (key `S`) below the header.
  It opens today's server list, which keeps its "Heard recently" row.
- **Narrow screens** (under 480 px wide, which includes the T-Deck):
  - Contacts is one full-width list.
  - Tapping a contact, or Enter, opens a full-screen info screen for it.
  - The info screen shows what the right pane shows today: name, type, key,
    heard, route, position and favourite.
  - It has an **Actions** button, which opens today's actions menu.
- **Wide screens** (480 px or more, such as Tanmatsu or P4 landscape):
  - Keep the two panes.
  - Add an Actions button under the detail pane.
- The letter shortcuts (D/P/R/F/L/T/X/I) work from both the list and the info
  screen.

## Non-goals

- Adding a discovered repeater as a contact. A discover reply carries only an
  8-byte key prefix, so there is nothing to add it from. A repeater becomes a
  contact when it adverts.
- Discovery through the companion link (phone `CMD_SEND_CONTROL_DATA`).
- The Tanmatsu and P4 boards themselves.

## Anti-goals

- Breaking interop with stock MeshCore. The discover request is
  byte-for-byte stock: `0x81`, filter `0xFF`, then a 4-byte random tag, sent
  zero-hop.
- Losing a way to reach repeater admin or room login.

## Constraints

- Only `src/mc/` includes meshcomod headers. The UI reads stats and discovery
  through `McMesh`.
- Replies arrive under the mesh lock in `onControlDataRecv`. Bounds-check
  them: `payload_len >= 14`, the type nibble must be `0x90`, and the tag must
  match.

## Approaches

1. **Chosen: extend the existing modal pattern.**
   - Add a contact-info modal to `15_contacts.inc`.
   - Choose the layout by `lv_disp_get_hor_res() >= 480` when Contacts opens.
   - Rename the server list to "Repeaters & rooms" and open it over Contacts.
   - Add a new fragment `32_tools.inc` for the grid, the charts ported from
     camillia-mt, and Discovery.
   - This is the smallest change and matches every other screen in the
     codebase.
2. **A generic master-detail helper** that both Contacts and DMs use. This is
   cleaner in theory, but it means rewriting DMs too. Rejected as scope creep.
3. **Keep the server list inside Tools as a fourth button.** Rejected: the
   user wants it on Contacts.

## Decided details

**Channel util**
- Sampled every 10 s from Dispatcher airtime counters. A 60-point history
  covers 10 minutes.
- `ChUtil% = Δ(rx+tx airtime) / Δt`
- `AirTx% = Δtx airtime / Δt`
- Both are clamped to 0–100.
- Sampling runs all the time, so the history is there when the screen opens.

**Signal**
- One SNR/RSSI sample per UI tick in which the radio's received-packet count
  went up, taken from the last packet.
- The text shows:
  - the noise floor;
  - packets received, sent and with errors;
  - flood and direct counts, sent and received.

**Discovery**
- Enter or `D` sends the request.
- The list shows each responder's name (or its hex prefix if it isn't a
  contact), the SNR they heard us at and the SNR we heard them at. Strongest
  first; up to 16 entries.
- Replies to an older tag are ignored.
- Enter on a responder that is a contact opens its Contacts info.

**Navigation**
- The nav-bar Tools cell, the `L` key and the global Tools shortcut open the
  grid.
- Closing Contacts also closes the server list and admin screens opened over
  it.
- While the server list or the info screen is on top, Contacts gives up its
  keys to them.

## Left to the builder

Exact pixel layout of the grid and the info screen, colours (reuse the
existing palette), and hint wording.
