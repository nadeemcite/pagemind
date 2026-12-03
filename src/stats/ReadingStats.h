#pragma once

#include <cstddef>
#include <cstdint>

// Offline reading statistics folded from /.crosspoint/reading_sessions.jsonl
// (format: src/sync/ReadingSessionLog.h). Plain C++ so it runs in host tests.
// Rules: planning/reading-stats.md "Definitions".
//
// The state has a fixed size (about 6 KB) and is meant to live on the heap only
// while Home or the stats page computes a Summary. It is also the on-card cache:
// see serialize()/deserialize().
namespace readingstats {

constexpr int DAY_WINDOW = 512;          // days of per-day history kept
constexpr int MAX_FINISHED = 1024;       // finished books remembered for de-duplication
constexpr int RECENT_BOOK_SLOTS = 5;          // books kept for the stats page
constexpr uint32_t STREAK_MIN_SECONDS = 60;
constexpr uint16_t FINISHED_PROGRESS_BP = 9800;
constexpr int TITLE_BYTES = 80;

struct Session {
  int64_t start = 0;      // Unix time
  uint32_t seconds = 0;   // active reading seconds
  int tzMinutes = 0;      // UTC offset at the start
  uint16_t fromBp = 0;    // whole-book progress, 0..10000
  uint16_t toBp = 0;
  const char* path = "";  // SD path; may be empty
  const char* title = "";
};

struct RecentBook {
  uint32_t pathHash = 0;
  uint32_t seconds = 0;   // time read while the book stayed in the recent list
  int64_t lastStart = 0;
  uint16_t progressBp = 0;
  char title[TITLE_BYTES + 1] = {};
};

struct Summary {
  bool hasData = false;
  uint32_t todaySeconds = 0;
  uint32_t weekSeconds = 0;   // Monday..Sunday week containing today
  uint32_t monthSeconds = 0;  // calendar month containing today
  uint64_t totalSeconds = 0;
  uint32_t sessions = 0;
  uint16_t currentStreak = 0;
  uint16_t longestStreak = 0;
  uint32_t booksFinished = 0;
  uint32_t last7[7] = {};     // last7[6] is today
};

// Local day number (days since 1970-01-01) of a Unix time at the given UTC offset.
int32_t localDay(int64_t unixTime, int tzMinutes);

class Stats {
 public:
  // Parses one log line (no newline needed) and folds it. `now` is the trusted
  // current Unix time or 0 when unknown; sessions ending in the future are skipped.
  // Returns true when the line was counted.
  bool foldLine(const char* line, size_t length, int64_t now);
  bool fold(const Session& session, int64_t now);

  Summary summarize(int64_t now, int tzMinutes) const;
  const RecentBook* recentBooks(int& count) const {
    count = recentCount;
    return recent;
  }

  // Cache: the state plus the log position it covers. `logOffset` is the byte
  // offset just past the last folded line; `logHead` fingerprints the start of
  // the log so a replaced log is detected.
  static constexpr size_t serializedSize();
  size_t serialize(uint8_t* out, size_t size, uint32_t logOffset, uint32_t logHead) const;
  bool deserialize(const uint8_t* in, size_t size, uint32_t& logOffset, uint32_t& logHead);

  static uint32_t hash(const char* data, size_t length);
  void reset();

 private:
  void addDay(int32_t day, uint32_t seconds);
  uint32_t secondsOn(int32_t day) const;
  uint16_t longestInWindow() const;
  void noteFinished(uint32_t pathHash);
  void noteRecent(const Session& session, uint32_t pathHash);

  // Plain data only: serialize() copies the object bytes.
  int32_t endDay = INT32_MIN;  // newest day held in daySeconds
  uint16_t daySeconds[DAY_WINDOW] = {};
  uint16_t longestBeforeWindow = 0;
  uint64_t totalSeconds = 0;
  uint32_t sessions = 0;
  uint32_t finishedOverflow = 0;  // finished books past MAX_FINISHED, not de-duplicated
  uint16_t finishedCount = 0;
  uint8_t recentCount = 0;
  uint32_t finished[MAX_FINISHED] = {};  // sorted path hashes
  RecentBook recent[RECENT_BOOK_SLOTS] = {};  // newest first
};

// magic, version, object size, log offset, log head
constexpr size_t CACHE_HEADER_BYTES = 20;
constexpr size_t Stats::serializedSize() { return CACHE_HEADER_BYTES + sizeof(Stats); }

}  // namespace readingstats
