# Reading stats: status

**Current position:** Phase 4 stats page done on the device (2026-12-04), awaiting commit. Next: Phase 5, the device checklist and release 0.3.0.

**Plan:** [../reading-stats.md](../reading-stats.md)

## Phase 3 progress (2026-12-03)

- Design (owner's choice): its own theme "PageMind default" (`UI_THEME::PAGEMIND = 5`, `src/components/themes/pagemind/PageMindTheme.*`). It is the Lyra 3 covers look with one cover in column one and the stats panel in columns two and three. No separate setting: choosing the theme turns the stats on.
- It is the default only in PageMind builds (`-DPAGEMIND_DEFAULT_THEME=1` in `platformio.fork.ini`); other builds keep Lyra. Without PSRAM the theme is not listed and falls back to Lyra Extended.
- Home loads one recent book for this theme, refreshes the stats (`HomeActivity::loadStatsSummary()`) and hands the summary to the theme. With no trusted clock the panel stays hidden.
- New: `src/stats/ReadingStatsStore.*` (incremental fold of the log, cache at `/.crosspoint/reading_stats.bin`), `src/stats/ReadingStatsPanel.*` (drawing).
- Fix: `readingstats::RECENT_BOOKS` collided with the `RECENT_BOOKS` macro in `RecentBooksStore.h`; renamed to `RECENT_BOOK_SLOTS`.
- Memory: `Stats` (about 6 KB) is heap-allocated in `onEnter` only and freed before the first render; the theme keeps the small `Summary`.
- Backup: `backups/2026-12-03-before-stats-home/` (515 files; `wifi.json` refused by the server, as designed).
- Flashed twice over USB (16:55 and 17:5x Bangkok). Serial (`phase-3/serial*.txt`): no errors, free heap steady at 156-157 KB.
- Owner checked on the device: PageMind default shows the panel; Lyra Extended shows three covers.
- Review round (4 reviewers, no blocking findings). Fixed: default theme limited to PageMind builds; PSRAM fallback; panel layout moved from Home into `PageMindTheme`; panel hidden without a trusted clock; comments (cache version, `refresh` return); docs.
- Deferred (advisory): read/write the cache straight into `Stats` instead of a ~6 KB buffer; build the JSON filter once per fold; a session rejected as "in the future" is never retried.
- Known limit: theme values are list positions, so `PAGEMIND = 5` must be rechecked if upstream adds a theme after Cover Grid.
- Pre-existing, not from this work: upstream env `default` fails to build on this branch (`src/fork/ForkIdentity.h:19`, `CROSSPOINT_VERSION` undefined outside the pagemind envs).
- Timing (2026-12-03, `phase-3/serial-timing.txt`, debug log in `HomeActivity::loadStatsSummary()`):
  warm (cache valid, no new lines) 16-17 ms over 5 Home opens; cold (cache deleted over Wi-Fi, full
  12,154-byte log, about 46 sessions) 102 ms, once. Roughly 8 ms per KB of log, so a year of reading
  (about 180 KB) would cost about 1.5 s on the one visit that rebuilds. Free heap back to 157 KB after.
- Committed and pushed: 5ad2e579 (with README images and the all-features GIF).

## Phase 4 progress (2026-12-03)

- Owner's choice: the stats panel is a selectable tile after the book (no new menu row). Confirm or a tap
  opens `ReadingStatsActivity` (`src/activities/home/ReadingStatsActivity.*`), pushed so Back returns to Home.
- Page: streak and best, today / week / month / all time, books finished, sessions, 7-day bars (80 px), and the
  last 5 books with time and progress.
- Memory: the page allocates `Stats` (~6 KB) in `onEnter` only and keeps the `Summary` plus 5 `RecentBook`
  copies (~0.5 KB) as members. Panel helpers (`drawStreak`, `drawRow`, `drawBars`, `formatDuration`) are shared.
- Numbers: the page shows the same `Summary` as Home plus `monthSeconds`, `totalSeconds`, `sessions` and the
  recent books; the engine matches `scripts/reading_stats_ref.py` (Phase 1, 60/60, and the device log).
- Build: pagemind_x4pro OK (RAM 34.3 %, flash 85.5 %, +3 KB); host 1123/1123. Flashed 2026-12-03; owner
  checked it on the device ("looks okk"). Serial log `phase-4/serial.txt` (idle only, no errors).
- Review round (4 reviewers, nothing blocking). Fixed: the page closes on Back only (docs and hints say Back);
  `readingstats::loadSummary()` shared by Home and the page, Home's hook returns whether a summary loaded (no
  read-back of the theme's static flag); Phase 3 timing lines removed from Home; cache log labelled by cache hit;
  panel inset on the right so it clears the selection ring; the two-column branch removed (Home and its pages are
  always portrait, only the reader rotates); OOM log gives the byte count.
- Accepted, not changed: the stats code (~3 KB flash with this page) links into every env because the theme is
  chosen at run time; PageMind ships only its own builds, so it is not put behind a build flag. A failed load
  (no clock, OOM) shows the empty hint. Book time on the page counts only while the book stayed in the last 5.
  `truncatedText` makes small heap strings per book on this once-per-visit page.
- Fixed build flashed 2026-12-04 and checked by the owner: highlight, open with Confirm and with a tap, close on
  Back. Serial: 4 opens and 4 closes, no errors, free heap back to about 156 KB on Home. That log names a book,
  so it stays out of the repo.

## Gates

- [x] Phase 1: stats engine, host tests and Python reference pass
- [x] Phase 2: clock/capture audit on device, decision recorded, Bluetooth turn fix
- [x] Phase 3: PageMind default theme with stats panel on the device, timing check (warm 16 ms, cold 102 ms)
- [ ] Phase 4: stats page, numbers match reference script
- [ ] Phase 5: device checklist D1-D9, release 0.3.0, owner sign-off

## Phase 1 result

- Engine: `src/stats/ReadingStats.h/.cpp` (namespace `readingstats`). State is a fixed
  `sizeof(Stats)` under 7 KB (test `StateSizeIsBounded`), meant for the heap only while computing.
  `deserialize` copies in place so no second 6 KB object goes on the stack.
- Tests: `test/reading_stats/` — 28 gtest cases + `ReadingStatsMatchesReference`
  (60 generated logs, C++ `ReadingStatsDump` vs `scripts/reading_stats_ref.py`, 60/60 match).
  Logs: `phase-1/run1.log`.
- Full host suite: 1121/1121 pass (`phase-1/full-suite.log`).
- Firmware `pagemind_x4pro` builds: RAM 34.3 %, Flash 85.2 % (`phase-1/firmware-build.log`).
  The engine is not called yet, so the flash cost shows in Phase 3.
- Host rebuild of a 10,000-line log: about 20 ms. The device will be much slower; measure in Phase 3
  (only happens when the cache is missing).

## Phase 2 progress (device part still pending: reader not on USB)

**Clock, from code** (`lib/TrustedTime/TrustedTime.cpp`, `.h`):
- `trustedNow()` is non-zero whenever the clock was ever set: the last known time is saved in NVS
  (the floor) and restored at boot. So sessions are **not dropped** offline after the first sync.
- Deep sleep keeps the system clock running, so normal sleep/wake keeps correct dates.
- After a **full power-off or flat battery** with no RTC, the clock resumes from the floor (the last
  saved time) and runs behind until Wi-Fi time sync. Sessions in that gap get earlier dates and can
  land on the wrong day, which can break or merge streak days.
- X4 Pro is an ESP32-S3 board. Whether it has a battery RTC is **not settled from code**: the SDK only
  documents DS3231 on the X3. Device check: boot log line `SDK RTC found` / `RTC not found`
  (`lib/hal/HalClock.cpp:12`).

**Bluetooth page turns (upstream #4348), fixed:**
- `src/activities/ActivityManager.cpp` `remoteTurn()` now calls `reader->notePageTurn(forward && !chapter, turned)`,
  same rule as the button path in `ReaderActivity::loop()`.
- Tests: `test/test_remote_button_input.py` harness (runs the real `remoteTurn` source) asserts a remote turn
  is noted and a chapter skip is not; checked that it FAILS without the fix. Two `ReaderSession` tests document
  the contract. Host suite 1123/1123 (`phase-2/host-tests.log`).

**Device results (2026-12-03, serial log `phase-2/serial.txt`):**
- Boot: `rst:0xc (RTC_SW_CPU_RST)`, `[CLK] SDK RTC found`, `RTC clock read: 2026-12-03 13:02` at 636 ms after
  boot. Real time then was 13:02 Bangkok (06:02 UTC). The X4 Pro has a battery-backed RTC chip
  (PCF8563/PCF85063 class, `freeink-sdk/libs/hardware/Rtc`), and it was right to the minute before Wi-Fi.
- Wi-Fi could not be turned off for the test (owner), but the clock read happens 0.6 s into boot, before
  any network, so the offline case is covered by this reading.
- Not verified: the reset was a software restart, so a full power cut (battery out) was not tested.
  With an RTC chip present, the drift case only applies if that chip loses power.
- Session log fetched over Wi-Fi File Transfer (`http://<reader>/download?path=/.crosspoint/reading_sessions.jsonl`,
  44 lines; copy kept outside the repo because it holds reading history). Python reference and C++ engine agree:
  sessions 44, total 23,238 s, today 161 s, week 11,163 s, streak 9, longest 9, finished 1.
- The quick test read (4 turns about 1 s apart) wrote no session: upstream only counts a page held 2 s or
  more, and time on the last page before leaving a book is never counted (no render follows it).
  Open refinement: count the final dwell when the reader exits.

**Second read (2026-12-03, 79 s with 3 s per page):** one new line, `start` 06:27:52 UTC = 13:27:52
Bangkok, `secs` 79, progress 1030 to 1090. Time and date are right. Updated totals: 45 sessions,
23,317 s, today 240 s, week 11,242 s, streak 9, longest 9, finished 1. Python and C++ agree.

**Still to do on the device (optional, owner does not use Bluetooth):**
1. Boot log: RTC found or not.
2. Power off fully, wait 5+ min, boot with Wi-Fi off, read a few pages; compare the new log line's `start`
   with real time.
3. Owner decision if dates drift: (a) accept and show nothing, (b) at the next time sync, re-date sessions
   recorded since boot using the monotonic offset, (c) skip streak counting for sessions recorded before the
   first sync after a cold boot.
4. If the owner has a Bluetooth page turner: read with it only and check a session line is written.

## Notes for later phases

- Cache file planned at `/.crosspoint/reading_stats.bin` with log offset + FNV hash of the log's
  first bytes (`logHead`) to detect a replaced log.
- Known limits (documented, tested): per-day history 512 days; streaks longer than the window
  may be under-counted once they leave it; finished books past 1024 are counted but not de-duplicated;
  per-book time in the recent list restarts if a book drops out of the 5 and returns.

## Step log

- 2026-12-03: Plan written. Facts checked: session log format (`src/sync/ReadingSessionLog.h`),
  sessions need trusted time (`ReaderSession.cpp:16`), Bluetooth turns not counted (#4348),
  Home render entry point (`HomeActivity.cpp:482`).
- 2026-12-03: Phase 1 — engine, tests, Python reference and comparison written. First run all pass;
  sanity-checked that generated cases contain real streaks (30+ days) and finished books.
  Firmware compile OK. Nothing committed yet (needs owner approval).
- 2026-12-03: Phase 2 started, but the reader was not on USB (no /dev/cu.usbmodem*); waiting for it.
  Five Home layout mockups (A strip, B tiles, C week chart, D header, E dashboard split) published
  for the owner to choose: https://claude.ai/artifact/PRS7ayBUPX7R59WEbKrNHu
- 2026-12-03: Owner chose **E, dashboard split**. Plan design section updated. The engine already
  provides every number E shows (streak, longest, today, week, finished, last7).

## Phase 5 progress (2026-12-04)

- D1 pass: panel (10-day streak, today 4 min, week 3h 23m, month 1h 21m, all time 6h 44m, 2 finished, 50 sessions) matches `scripts/reading_stats_ref.py` on the copied log exactly.
- D4 pass: the Alice session ended at 98.8% and the finished count went 1 to 2.
- D9 not applicable (owner does not use Almanac; stats do not depend on it).
- D6: orientation changes work in the reader only; Home is portrait only.
- Open: D2 (after midnight Bangkok), D3 (offline read), D5 (Lyra Extended and back), D7 (phase-3 timing may stand), D8 (20 round trips; 6 so far, Home heap 153-157 KB).
- Serial recorder output (`phase-5/serial-24h.txt`) names a book, so it stays out of the repo.
- D8 pass (2026-12-04): 18 more Home/reader round trips on the recorder, 21 reader opens in all. Free heap at reader enter 155,180 B and at exit 153,056 B, identical on every trip (no growth); Home back to 156.8 KB. Only errors: a book's oversized CSS skipped, three first-open section-cache rebuilds, no IMU on this unit; none from stats.
- D5 pass (owner): Lyra Extended shows three covers and no panel; PageMind default shows the panel.
- D3 pass on count (2026-12-04): Wi-Fi is off unless a feature needs it, so normal reads are offline. A 2 min read raised sessions 58 to 59. Boot log reads the battery-backed RTC (12:04 and 12:17, matching real time) before any Wi-Fi. Session start time to be confirmed from the log file when D2 is fetched.
