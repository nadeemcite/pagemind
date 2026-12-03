#pragma once

#include <cstdint>

#include "stats/ReadingStats.h"

namespace readingstats {

// Brings `stats` up to date with /.crosspoint/reading_sessions.jsonl, starting from the
// on-card cache when it is valid and from the first line otherwise, then saves the cache.
// `now` is trustedtime::trustedNow() (0 when unknown); it rejects sessions dated in the future.
// Returns false only when the log exists but cannot be opened. A read error part-way keeps what was
// folded so far; the next call continues from there.
bool refresh(Stats& stats, int64_t now);

// UTC offset of the device clock at `at`, in minutes; the rule that wrote the log's tz field.
int localUtcOffsetMinutes(int64_t at);

// Refreshes the stats and copies out the summary and, when `books` is given, up to
// RECENT_BOOK_SLOTS recent books (newest first; pass `books` and `bookCount` together). The ~6 KB Stats lives on the
// heap only during the call. Returns false without a trusted clock (days cannot be counted) or on OOM.
bool loadSummary(Summary& summary, RecentBook* books = nullptr, int* bookCount = nullptr);

}  // namespace readingstats
