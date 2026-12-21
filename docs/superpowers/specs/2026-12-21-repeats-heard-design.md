# Repeats heard — design

## Intent
Show, on every message we send, how many repeaters re-broadcast it, everywhere
the message appears: the device chat, the web config's Chat page and the
MeshCore phone app.

## What it can and cannot know
Our radio hears only the repeaters in range re-broadcasting the message, so the
number is "repeaters in range that passed it on", not the whole mesh. A DM on a
known path is forwarded by its first hop only, so it usually shows 0 or 1; a
flooded DM counts like a channel post.

## Approaches
1. **Fingerprint at send, match echoes in `logRx` (picked).** The packet hash
   (payload type + payload, no path) is identical on every re-broadcast.
   meshcomod's own companion example does the same (`MyMesh::logRxRaw`).
2. Leave it to the phone app via the raw RX log. Only covers the app.
3. Ask repeaters (trace / status). Costs airtime and only covers known repeaters.

## Design
- Sent text (channel, DM, room post, and each DM retry) is fingerprinted as it
  goes out: McMesh captures the packet meshcomod marks as seen while it sends.
- A received TXT_MSG / GRP_TXT whose hash matches one of the last 16 sends
  counts the repeater that transmitted it once (flood: the last hash in the
  path; direct: the hop before the remaining path, from the path we sent).
- Each sent message keeps the count and up to 8 repeater IDs, saved with the
  history (new "CMS2" format; "CMS1" files still load, with no repeats).
- Device chat: "↻N" next to the delivery mark, in every chat style, live.
  Tapping your own selected message opens a list of the repeaters, by name
  where a known contact or heard node matches the ID, else the hex ID.
- Web Chat: the same "↻N", with the names in its tooltip.
- Phone app: the companion link pushes the raw RX log (0x88) as stock does,
  so the app's own "heard N repeats" works.

## Non-goals
Repeats beyond radio range; repeats of other people's messages.
