#include "ReadingStats.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstring>

namespace readingstats {
namespace {

// Same limits as the session upload (src/sync/ReadingSessionLog.cpp).
constexpr int64_t MIN_START = 946684800;  // 2000-01-01
constexpr uint32_t MIN_SECONDS = 10;
constexpr uint32_t MAX_SECONDS = 7 * 86400;
constexpr int64_t MAX_FUTURE_SECONDS = 300;

constexpr uint32_t CACHE_MAGIC = 0x53545352;  // "RSTS"
// The cache is the raw object bytes: bump this whenever a member of Stats changes, even if its size does not.
constexpr uint32_t CACHE_VERSION = 1;

int64_t floorDiv(const int64_t a, const int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }

int posMod(const int64_t a, const int b) {
  const int r = static_cast<int>(a % b);
  return r < 0 ? r + b : r;
}

int ringIndex(const int32_t day) { return posMod(day, DAY_WINDOW); }

// Monday = 0. Day 0 (1970-01-01) was a Thursday.
int weekday(const int32_t day) { return posMod(static_cast<int64_t>(day) + 3, 7); }

// Howard Hinnant's civil_from_days: year and month of a day number.
void civilFromDays(const int32_t day, int& year, int& month) {
  const int64_t z = static_cast<int64_t>(day) + 719468;
  const int64_t era = floorDiv(z, 146097);
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe + era * 400 + (month <= 2));
}

void put32(uint8_t* out, const uint32_t value) { memcpy(out, &value, 4); }
uint32_t get32(const uint8_t* in) {
  uint32_t value;
  memcpy(&value, in, 4);
  return value;
}

}  // namespace

int32_t localDay(const int64_t unixTime, const int tzMinutes) {
  return static_cast<int32_t>(floorDiv(unixTime + static_cast<int64_t>(tzMinutes) * 60, 86400));
}

void Stats::reset() {
  endDay = INT32_MIN;
  memset(daySeconds, 0, sizeof(daySeconds));
  longestBeforeWindow = 0;
  totalSeconds = 0;
  sessions = 0;
  finishedOverflow = 0;
  finishedCount = 0;
  recentCount = 0;
  memset(finished, 0, sizeof(finished));
  memset(static_cast<void*>(recent), 0, sizeof(recent));
}

uint32_t Stats::hash(const char* data, const size_t length) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (size_t i = 0; i < length; ++i) {
    h ^= static_cast<uint8_t>(data[i]);
    h *= 16777619u;
  }
  return h;
}

bool Stats::foldLine(const char* line, const size_t length, const int64_t now) {
  // Fields are read straight from the parsed document; the filter keeps the pool small.
  JsonDocument filter;
  filter["start"] = true;
  filter["secs"] = true;
  filter["tz"] = true;
  filter["from"] = true;
  filter["to"] = true;
  filter["path"] = true;
  filter["title"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, line, length, DeserializationOption::Filter(filter)) != DeserializationError::Ok) {
    return false;
  }
  if (!doc.is<JsonObject>() || !doc["start"].is<int64_t>() || !doc["secs"].is<uint32_t>()) return false;
  Session session;
  session.start = doc["start"].as<int64_t>();
  session.seconds = doc["secs"].as<uint32_t>();
  session.tzMinutes = std::clamp(doc["tz"] | 0, -720, 840);
  session.fromBp = static_cast<uint16_t>(std::clamp(doc["from"] | 0, 0, 10000));
  session.toBp = static_cast<uint16_t>(std::clamp(doc["to"] | 0, 0, 10000));
  session.path = doc["path"] | "";
  session.title = doc["title"] | "";
  return fold(session, now);
}

bool Stats::fold(const Session& session, const int64_t now) {
  if (session.start < MIN_START || session.seconds < MIN_SECONDS || session.seconds > MAX_SECONDS) return false;
  if (now > 0 && session.start + session.seconds > now + MAX_FUTURE_SECONDS) return false;

  totalSeconds += session.seconds;
  ++sessions;
  addDay(localDay(session.start, session.tzMinutes), session.seconds);

  if (session.path && session.path[0]) {
    const uint32_t pathHash = hash(session.path, strlen(session.path));
    if (session.toBp >= FINISHED_PROGRESS_BP) noteFinished(pathHash);
    noteRecent(session, pathHash);
  }
  return true;
}

void Stats::addDay(const int32_t day, const uint32_t seconds) {
  if (endDay == INT32_MIN) {
    endDay = day;
  } else if (day > endDay) {
    // Days about to be reused leave the window: keep the longest streak seen so far.
    longestBeforeWindow = std::max(longestBeforeWindow, longestInWindow());
    if (static_cast<int64_t>(day) - endDay >= DAY_WINDOW) {
      memset(daySeconds, 0, sizeof(daySeconds));
    } else {
      for (int32_t d = endDay + 1; d <= day; ++d) daySeconds[ringIndex(d)] = 0;
    }
    endDay = day;
  } else if (static_cast<int64_t>(endDay) - day >= DAY_WINDOW) {
    return;  // older than the window: counted in the totals only
  }
  uint16_t& slot = daySeconds[ringIndex(day)];
  slot = static_cast<uint16_t>(std::min<uint32_t>(UINT16_MAX, slot + seconds));
}

uint32_t Stats::secondsOn(const int32_t day) const {
  if (endDay == INT32_MIN || day > endDay || static_cast<int64_t>(endDay) - day >= DAY_WINDOW) return 0;
  return daySeconds[ringIndex(day)];
}

uint16_t Stats::longestInWindow() const {
  if (endDay == INT32_MIN) return 0;
  uint16_t best = 0;
  uint16_t run = 0;
  for (int32_t d = endDay - DAY_WINDOW + 1; d <= endDay; ++d) {
    run = secondsOn(d) >= STREAK_MIN_SECONDS ? run + 1 : 0;
    best = std::max(best, run);
  }
  return best;
}

void Stats::noteFinished(const uint32_t pathHash) {
  uint32_t* const end = finished + finishedCount;
  uint32_t* const at = std::lower_bound(finished, end, pathHash);
  if (at != end && *at == pathHash) return;
  if (finishedCount == MAX_FINISHED) {
    ++finishedOverflow;
    return;
  }
  std::move_backward(at, end, end + 1);
  *at = pathHash;
  ++finishedCount;
}

void Stats::noteRecent(const Session& session, const uint32_t pathHash) {
  int index = -1;
  for (int i = 0; i < recentCount; ++i) {
    if (recent[i].pathHash == pathHash) index = i;
  }
  if (index < 0) {
    if (recentCount < RECENT_BOOK_SLOTS) {
      index = recentCount++;
    } else if (session.start > recent[RECENT_BOOK_SLOTS - 1].lastStart) {
      index = RECENT_BOOK_SLOTS - 1;  // replaces the oldest
    } else {
      return;
    }
    recent[index] = RecentBook{};
    recent[index].pathHash = pathHash;
  }
  RecentBook& book = recent[index];
  book.seconds += session.seconds;
  if (session.start >= book.lastStart) {
    book.lastStart = session.start;
    book.progressBp = session.toBp;
    strncpy(book.title, session.title ? session.title : "", TITLE_BYTES);
    book.title[TITLE_BYTES] = '\0';
  }
  // Keep newest first; only the touched entry can be out of place.
  while (index > 0 && recent[index - 1].lastStart < recent[index].lastStart) {
    std::swap(recent[index - 1], recent[index]);
    --index;
  }
}

Summary Stats::summarize(const int64_t now, const int tzMinutes) const {
  Summary s;
  s.hasData = sessions > 0;
  s.totalSeconds = totalSeconds;
  s.sessions = sessions;
  s.booksFinished = finishedCount + finishedOverflow;
  s.longestStreak = std::max(longestBeforeWindow, longestInWindow());
  if (now <= 0) return s;

  const int32_t today = localDay(now, tzMinutes);
  s.todaySeconds = secondsOn(today);
  for (int i = 0; i < 7; ++i) s.last7[i] = secondsOn(today - 6 + i);
  for (int32_t d = today - weekday(today); d <= today; ++d) s.weekSeconds += secondsOn(d);
  int year, month;
  civilFromDays(today, year, month);
  for (int32_t d = today;; --d) {
    int y, m;
    civilFromDays(d, y, m);
    if (y != year || m != month) break;
    s.monthSeconds += secondsOn(d);
  }

  // A streak still counts until the end of the day after the last reading day.
  int32_t d = secondsOn(today) >= STREAK_MIN_SECONDS ? today : today - 1;
  while (s.currentStreak < DAY_WINDOW && secondsOn(d) >= STREAK_MIN_SECONDS) {
    ++s.currentStreak;
    --d;
  }
  s.longestStreak = std::max(s.longestStreak, s.currentStreak);
  return s;
}

size_t Stats::serialize(uint8_t* out, const size_t size, const uint32_t logOffset, const uint32_t logHead) const {
  if (size < serializedSize()) return 0;
  put32(out, CACHE_MAGIC);
  put32(out + 4, CACHE_VERSION);
  put32(out + 8, static_cast<uint32_t>(sizeof(Stats)));
  put32(out + 12, logOffset);
  put32(out + 16, logHead);
  memcpy(out + CACHE_HEADER_BYTES, this, sizeof(Stats));
  return serializedSize();
}

bool Stats::deserialize(const uint8_t* in, const size_t size, uint32_t& logOffset, uint32_t& logHead) {
  if (size != serializedSize() || get32(in) != CACHE_MAGIC || get32(in + 4) != CACHE_VERSION ||
      get32(in + 8) != sizeof(Stats)) {
    return false;
  }
  // Copied in place: a second 6 KB object would not fit on the loop task stack.
  memcpy(static_cast<void*>(this), in + CACHE_HEADER_BYTES, sizeof(Stats));
  if (finishedCount > MAX_FINISHED || recentCount > RECENT_BOOK_SLOTS) {
    reset();
    return false;
  }
  for (int i = 0; i < recentCount; ++i) recent[i].title[TITLE_BYTES] = '\0';
  logOffset = get32(in + 12);
  logHead = get32(in + 16);
  return true;
}

}  // namespace readingstats
