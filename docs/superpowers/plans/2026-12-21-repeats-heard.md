# Repeats Heard Implementation Plan

**Goal:** count and show the repeaters heard re-broadcasting each sent message.
**Spec:** docs/superpowers/specs/2026-12-21-repeats-heard-design.md

### Task 1: Echo tracker (host-tested)
- Create `src/mc/mc_echo.{h,cpp}`: `McEchoTracker` — `track(fp, key, seq, path, hashCount, hashSize, flood)`,
  `match(fp, path, hashCount, hashSize, McEchoHit&)` giving the thread, seq and the transmitter's hop ID.
- Test `test/test_mc_echo`: flood hop = last path hash; direct hop = sent path entry before the remaining
  path; unknown fingerprint misses; the 17th send evicts the oldest.

### Task 2: Store the repeaters
- `McMsg` gains `rpt_n`, `rpt_sz`, `rpt[8][3]`; `McStore::addRepeater(seq, hop, sz)` counts a hop once.
- Serialize as "CMS2"; still read "CMS1".
- Test in `test/test_mc_store`: distinct counting, CMS2 round trip, CMS1 loads with zero repeats.

### Task 3: Mesh wiring
- `McTables` (SimpleMeshTables with a hook on `markSeen`) in mc_target; McMesh captures during its sends,
  including DM retries; `logRx` matches, stores, posts `AckChanged(key, seq)`.
- `logRxRaw` → companion sink → `PUSH_CODE_LOG_RX_DATA` (0x88) to connected apps.
- `McMesh::hopName(hop, sz, out, cap)`.

### Task 4: Device UI
- "↻N" beside the ACK mark in the three chat styles; second tap on own message opens the repeaters list.

### Task 5: Web chat
- `/api/msgs` adds `r` (count) and `rn` (names); the chat shows "↻N" with the names as its title.

### Task 6: Verify
- `pio test -e native`, `pio run -e tdeck`, `python3 tools/pr_guidelines.py origin/main HEAD`; commit.
