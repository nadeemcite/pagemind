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

}  // namespace readingstats
