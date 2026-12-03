# Feature: Reading stats on Home (offline)

**Status:** Phases 1-2 done; Phase 3 working on the device (2026-12-03).
**Progress and logs:** [reading-stats-logs/STATUS.md](reading-stats-logs/STATUS.md) holds the current
position, gate checklist and step log. Raw run output goes in `reading-stats-logs/phase-N/`.
STATUS.md is updated after every step so work can be reviewed or resumed in a new session.

## Goal

The Home screen shows a short reading-stats strip, for example:

    12-day streak · Today 34 min · This week 3 h 10 min · 7 books finished

Selecting the strip opens a full stats page. Everything is computed on the device from
data the firmware already records. Nothing is uploaded. Almanac keeps working alongside it.

## Data we already have

- `/.crosspoint/reading_sessions.jsonl`, appended by `ReaderActivity::flushReaderSession()`
  (`src/activities/reader/ReaderActivity.cpp:136`). One line per session:
  `doc, start (Unix), secs, tz (UTC offset, min), from/to (progress 0..10000), path, title`.
  Format: `src/sync/ReadingSessionLog.h`. The file is never trimmed.
- A session is only recorded when the clock is trusted: `ReaderSession` takes its start time
  from `trustedEpoch` and `isEmitWorthy()` needs `startEpoch > 0` and at least 10 s
  (`src/activities/reader/ReaderSession.h:13`, `ReaderSession.cpp:16`).

## Definitions (decided here, tested in Phase 1)

| Stat | Rule |
|---|---|
| Reading day | Local calendar day of the session start, using the session's own `tz` field |
| Today / this week | Sum of `secs` for sessions whose day is today / in the current Mon-Sun week (device clock, local time) |
| Current streak | Consecutive reading days ending today, or ending yesterday if nothing read yet today |
| Longest streak | Longest run of consecutive reading days in the log |
| Day counts toward streak | At least 1 minute read that day (setting later if wanted) |
| Book finished | A session for that book ends at `to >= 9800` (98 %); counted once per book path |
| Total | Sum of all `secs`; number of distinct books read |

Sessions that cross midnight count on their start day (simple, matches Almanac closely).

## Design

- **`ReadingStats` (new, `src/stats/`)**: pure C++, no Arduino, host-testable.
  `fold(const SessionRecord&)` updates a small summary; `summary()` returns numbers.
  Keeps seconds per day for the last 512 days in a ring, so memory is fixed (about 6 KB in all).
- **Summary cache** `/.crosspoint/reading_stats.bin`: version byte + summary + byte offset
  into the `.jsonl` already folded. On Home, read the cache, then fold only new lines
  past the offset (normally zero or one). If the cache is missing, wrong version, or the
  log is shorter than the offset, rebuild from the whole log once. No full-log read per render.
- **Home layout: option E "dashboard split"** (chosen by the owner 2026-12-03 from five mockups,
  https://claude.ai/artifact/PRS7ayBUPX7R59WEbKrNHu#artboard-E-Dashboard). The cover tile area
  (`HomeActivity::render`, `src/activities/home/HomeActivity.cpp:482`) splits in two: the
  continue-reading cover and progress bar on the left; on the right a big streak number,
  "day streak", "Best: N days", then rows Today / This week / Finished, and 7 mini bars for the
  last 7 days at the bottom. Menu below as today. With no data yet, the right side shows a short
  "Read for a minute a day to build a streak" line.
  Built as its own theme, **"PageMind default"** (owner's request, so Lyra Extended stays as
  upstream): Lyra 3 covers styling, one cover in column one, the panel in columns two and three.
  Default in PageMind builds only. Other Home styles do not show stats.
- **Stats page** (`ReadingStatsActivity`, opened by selecting the Home panel): streak (current and longest), today / week / month / all time, sessions,
  a 7-day bar chart drawn with rectangles, the last 5 books with time and progress.
- **Setting**: none; choosing the "PageMind default" theme turns the stats on.
- **Heap**: no allocation in the render path; the summary is a fixed struct. Line parsing
  reuses `ReadingSessionLog`'s fixed line buffer approach. Justify any new allocation in review.

## Phases

| # | Phase | Main output | Gate |
|---|---|---|---|
| 1 | Stats engine + host tests | `ReadingStats` fold/summary, cache read/write, rebuild | All host tests pass (see list) |
| 2 | Clock and capture audit | Know whether X4 Pro readings are lost when offline; fix Bluetooth page turns (#4348) | Serial log evidence on the device; decision recorded |
| 3 | Home panel | "PageMind default" theme with the stats panel, i18n | Builds; checked on the device in both orientations; Home render time not slower (serial timing) |
| 4 | Stats page | Full page from the strip / Home menu | Builds; screenshots; numbers match a script run on the same `.jsonl` |
| 5 | Device verification + release | Real reading over 2+ days, OTA release `0.3.0` | Device checklist below passes; owner sign-off |

### Phase 1 tests (host, `test/reading_stats/`)

- Empty log, one session, sessions on the same day summed.
- Streak: today counts; yesterday-only keeps streak; a gap breaks it; longest streak kept.
- Time zones: session at 23:30 local stays on that day; tz change between sessions (travel).
- Under-1-minute day does not count for streak.
- Book finished at 98 %, counted once even if re-read; re-read of a different path counts.
- Bad lines (truncated, not JSON, missing fields, start before 2000, future start) skipped.
- Cache: incremental fold equals full rebuild; wrong version / shorter log triggers rebuild.
- Day bitmap wraps correctly past 400 days.
- Size: 10,000-line log rebuild stays within a fixed buffer (no growth), timed on host.
- A Python reference script (`scripts/reading_stats_ref.py`) computes the same numbers from a
  `.jsonl`; a test compares C++ and Python output on generated logs. The script is also used
  in Phase 4/5 to check the device against the real log copied from the SD card.

### Phase 2 questions to answer on the device

1. Does the X4 Pro report an RTC (`HalClock::isAvailable()`; boot log line `SDK RTC found`)?
2. After a cold boot with no Wi-Fi, is time trusted? Read a book and check if a line is appended.
3. If readings are lost offline, options: (a) record with an "untrusted" flag and fix the date at the
   next time sync using monotonic offsets, (b) accept the loss and show a hint. Owner decides.
4. Bluetooth page turns: `ActivityManager::remoteTurn()` does not call `notePageTurn()` (upstream
   #4348). Fix in our fork, with a host or device test.

### Phase 5 device checklist

- D1 Panel shows correct numbers vs the Python script on the copied log.
- D2 Streak rolls over correctly after midnight (read before and after).
- D3 Offline reading (per Phase 2 decision) is counted or explained.
- D4 Finished book increments the count.
- D5 PageMind default shows the panel; Lyra Extended shows three covers and no panel.
- D6 PageMind default in portrait and landscape.
- D7 Home opens no slower than before (serial timing, 10 opens).
- D8 Free heap after 20 Home/reader round trips unchanged.
- D9 Almanac still receives sessions.

## Out of scope (for now)

Reading goals and reminders, heatmap, per-hour charts, syncing stats anywhere,
editing or deleting sessions.

## Risks

- **Lost offline sessions** (Phase 2) would make streaks wrong; this is the biggest risk.
- Upstream may later add its own stats; our code stays in `src/stats/` plus small Home hooks
  so a future merge is easy to resolve.
- Flash: strings and one activity; check the size report in Phase 3/4.
