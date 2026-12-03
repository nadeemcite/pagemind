// Reading stats engine: planning/reading-stats.md, Phase 1.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "stats/ReadingStats.h"

using readingstats::Session;
using readingstats::Stats;
using readingstats::Summary;

namespace {

// 2026-12-02 00:00:00 UTC, a Wednesday.
constexpr int64_t DAY0 = 1796169600;
constexpr int64_t DAY = 86400;

std::unique_ptr<Stats> fresh() { return std::make_unique<Stats>(); }

Session at(int64_t start, uint32_t secs, const char* path = "/a.epub", uint16_t to = 1000, int tz = 0) {
  Session s;
  s.start = start;
  s.seconds = secs;
  s.tzMinutes = tz;
  s.fromBp = 0;
  s.toBp = to;
  s.path = path;
  s.title = "Title";
  return s;
}

std::string line(int64_t start, uint32_t secs, int tz = 0, int to = 1000, const char* path = "/a.epub") {
  char buf[256];
  snprintf(buf, sizeof(buf),
           R"({"doc":"0123456789abcdef0123456789abcdef","start":%lld,"secs":%u,"tz":%d,"from":0,"to":%d,"title":"T","path":"%s"})",
           static_cast<long long>(start), secs, tz, to, path);
  return buf;
}

}  // namespace

TEST(ReadingStats, LocalDayUsesOffset) {
  EXPECT_EQ(readingstats::localDay(DAY0, 0), 20789);
  EXPECT_EQ(readingstats::localDay(DAY0 - 1, 0), 20788);
  EXPECT_EQ(readingstats::localDay(DAY0 - 1, 60), 20789);  // 00:59 local at UTC+1
  EXPECT_EQ(readingstats::localDay(DAY0, -60), 20788);     // 23:00 local at UTC-1
}

TEST(ReadingStats, EmptyHasNoData) {
  auto st = fresh();
  const Summary s = st->summarize(DAY0, 0);
  EXPECT_FALSE(s.hasData);
  EXPECT_EQ(s.currentStreak, 0);
  EXPECT_EQ(s.totalSeconds, 0u);
}

TEST(ReadingStats, SameDaySessionsAreSummed) {
  auto st = fresh();
  ASSERT_TRUE(st->fold(at(DAY0 + 3600, 600), 0));
  ASSERT_TRUE(st->fold(at(DAY0 + 7200, 900), 0));
  const Summary s = st->summarize(DAY0 + 10000, 0);
  EXPECT_TRUE(s.hasData);
  EXPECT_EQ(s.todaySeconds, 1500u);
  EXPECT_EQ(s.sessions, 2u);
  EXPECT_EQ(s.currentStreak, 1);
  EXPECT_EQ(s.last7[6], 1500u);
}

TEST(ReadingStats, StreakCountsConsecutiveDays) {
  auto st = fresh();
  for (int d = 0; d < 5; ++d) st->fold(at(DAY0 + d * DAY + 3600, 120), 0);
  EXPECT_EQ(st->summarize(DAY0 + 4 * DAY + 7200, 0).currentStreak, 5);
}

TEST(ReadingStats, StreakSurvivesUntilEndOfNextDay) {
  auto st = fresh();
  for (int d = 0; d < 3; ++d) st->fold(at(DAY0 + d * DAY + 3600, 120), 0);
  // Nothing read yet on day 3: the streak still shows.
  EXPECT_EQ(st->summarize(DAY0 + 3 * DAY + 3600, 0).currentStreak, 3);
  // Day 4 with nothing on day 3: broken.
  EXPECT_EQ(st->summarize(DAY0 + 4 * DAY + 3600, 0).currentStreak, 0);
}

TEST(ReadingStats, GapBreaksStreakButLongestIsKept) {
  auto st = fresh();
  for (int d = 0; d < 4; ++d) st->fold(at(DAY0 + d * DAY + 3600, 120), 0);
  for (int d = 6; d < 8; ++d) st->fold(at(DAY0 + d * DAY + 3600, 120), 0);
  const Summary s = st->summarize(DAY0 + 7 * DAY + 7200, 0);
  EXPECT_EQ(s.currentStreak, 2);
  EXPECT_EQ(s.longestStreak, 4);
}

TEST(ReadingStats, ShortDayDoesNotCount) {
  auto st = fresh();
  st->fold(at(DAY0 + 3600, 120), 0);
  st->fold(at(DAY0 + DAY + 3600, 30), 0);  // 30 s only
  st->fold(at(DAY0 + 2 * DAY + 3600, 120), 0);
  EXPECT_EQ(st->summarize(DAY0 + 2 * DAY + 7200, 0).currentStreak, 1);
}

TEST(ReadingStats, ShortSessionsAddUpForADay) {
  auto st = fresh();
  st->fold(at(DAY0 + 3600, 35), 0);
  st->fold(at(DAY0 + 7200, 35), 0);
  EXPECT_EQ(st->summarize(DAY0 + 8000, 0).currentStreak, 1);
}

TEST(ReadingStats, LateEveningStaysOnLocalDay) {
  auto st = fresh();
  // 23:30 local at UTC+7 on day 0 is 16:30 UTC on day 0; at UTC-5 22:30 local day 0 is 03:30 UTC day 1.
  st->fold(at(DAY0 + DAY + 3 * 3600 + 1800, 300, "/a.epub", 1000, -300), 0);
  const Summary s = st->summarize(DAY0 + DAY + 4 * 3600, -300);  // 23:00 local, day 0
  EXPECT_EQ(s.todaySeconds, 300u);
}

TEST(ReadingStats, TimeZoneChangeBetweenSessions) {
  auto st = fresh();
  // Day 0 read in UTC+7 (Bangkok), day 1 read in UTC+5:30 (Lucknow).
  st->fold(at(DAY0 + 3600, 120, "/a.epub", 1000, 420), 0);
  st->fold(at(DAY0 + DAY + 3600, 120, "/a.epub", 1000, 330), 0);
  EXPECT_EQ(st->summarize(DAY0 + DAY + 7200, 330).currentStreak, 2);
}

TEST(ReadingStats, WeekStartsMonday) {
  auto st = fresh();
  // DAY0 is Wednesday: Monday is DAY0 - 2 days; Sunday before it is outside the week.
  st->fold(at(DAY0 - 3 * DAY + 3600, 100), 0);  // Sunday
  st->fold(at(DAY0 - 2 * DAY + 3600, 200), 0);  // Monday
  st->fold(at(DAY0 + 3600, 400), 0);            // Wednesday
  EXPECT_EQ(st->summarize(DAY0 + 7200, 0).weekSeconds, 600u);
}

TEST(ReadingStats, MonthIsCalendarMonth) {
  auto st = fresh();
  st->fold(at(DAY0 - 2 * DAY + 3600, 100), 0);  // 2026-11-30
  st->fold(at(DAY0 - DAY + 3600, 200), 0);      // 2026-12-01
  st->fold(at(DAY0 + 3600, 400), 0);            // 2026-12-02
  EXPECT_EQ(st->summarize(DAY0 + 7200, 0).monthSeconds, 600u);
}

TEST(ReadingStats, FinishedBookCountedOnce) {
  auto st = fresh();
  st->fold(at(DAY0, 100, "/a.epub", 9800), 0);
  st->fold(at(DAY0 + 600, 100, "/a.epub", 10000), 0);
  st->fold(at(DAY0 + 1200, 100, "/b.epub", 9799), 0);
  st->fold(at(DAY0 + 1800, 100, "/c.epub", 9900), 0);
  EXPECT_EQ(st->summarize(DAY0 + 3600, 0).booksFinished, 2u);
}

TEST(ReadingStats, FinishedNeedsPath) {
  auto st = fresh();
  st->fold(at(DAY0, 100, "", 10000), 0);
  EXPECT_EQ(st->summarize(DAY0 + 3600, 0).booksFinished, 0u);
}

TEST(ReadingStats, RecentBooksNewestFirstAndCapped) {
  auto st = fresh();
  const char* paths[] = {"/1", "/2", "/3", "/4", "/5", "/6"};
  for (int i = 0; i < 6; ++i) st->fold(at(DAY0 + i * 600, 100, paths[i], 100 * i), 0);
  st->fold(at(DAY0 + 6 * 600, 50, "/3", 5000), 0);
  int count = 0;
  const auto* books = st->recentBooks(count);
  ASSERT_EQ(count, readingstats::RECENT_BOOK_SLOTS);
  EXPECT_EQ(books[0].pathHash, Stats::hash("/3", 2));
  EXPECT_EQ(books[0].seconds, 150u);
  EXPECT_EQ(books[0].progressBp, 5000);
  EXPECT_EQ(books[1].pathHash, Stats::hash("/6", 2));
  for (int i = 0; i < count; ++i) EXPECT_NE(books[i].pathHash, Stats::hash("/1", 2));
}

TEST(ReadingStats, BadLinesAreSkipped) {
  auto st = fresh();
  const std::vector<std::string> bad = {
      "",
      "not json",
      R"({"doc":"x","start":1796169600)",                  // truncated
      R"({"start":1796169600})",                            // no secs
      R"({"secs":100})",                                    // no start
      R"({"start":"1796169600","secs":100})",               // wrong type
      line(900000000, 100),                                 // before 2000
      line(DAY0, 5),                                        // under 10 s
      line(DAY0, 8 * 86400),                                // over 7 days
      R"([1,2,3])",
  };
  for (const auto& l : bad) EXPECT_FALSE(st->foldLine(l.data(), l.size(), 0)) << l;
  EXPECT_FALSE(st->summarize(DAY0, 0).hasData);
}

TEST(ReadingStats, FutureSessionSkippedWhenClockKnown) {
  auto st = fresh();
  const std::string l = line(DAY0 + 3600, 100);
  EXPECT_FALSE(st->foldLine(l.data(), l.size(), DAY0));
  EXPECT_TRUE(st->foldLine(l.data(), l.size(), 0));  // unknown clock: accepted
}

TEST(ReadingStats, LineFieldsAreParsed) {
  auto st = fresh();
  const std::string l = line(DAY0 + 3600, 300, 420, 9900, "/books/x.epub");
  ASSERT_TRUE(st->foldLine(l.data(), l.size(), 0));
  const Summary s = st->summarize(DAY0 + 7200, 420);
  EXPECT_EQ(s.todaySeconds, 300u);
  EXPECT_EQ(s.booksFinished, 1u);
}

TEST(ReadingStats, WindowWrapsAndKeepsOldStreak) {
  auto st = fresh();
  for (int d = 0; d < 10; ++d) st->fold(at(DAY0 + d * DAY, 120), 0);
  // 600 days later, a 2-day streak: the 10-day run left the window but stays the longest.
  for (int d = 610; d < 612; ++d) st->fold(at(DAY0 + d * DAY, 120), 0);
  const Summary s = st->summarize(DAY0 + 611 * DAY + 3600, 0);
  EXPECT_EQ(s.currentStreak, 2);
  EXPECT_EQ(s.longestStreak, 10);
  EXPECT_EQ(s.totalSeconds, 12u * 120u);
}

TEST(ReadingStats, OldSessionOutsideWindowCountsInTotalOnly) {
  auto st = fresh();
  st->fold(at(DAY0 + 600 * DAY, 120), 0);
  ASSERT_TRUE(st->fold(at(DAY0, 500), 0));
  const Summary s = st->summarize(DAY0 + 600 * DAY + 3600, 0);
  EXPECT_EQ(s.totalSeconds, 620u);
  EXPECT_EQ(s.currentStreak, 1);
}

TEST(ReadingStats, OutOfOrderSessionsInsideWindow) {
  auto st = fresh();
  st->fold(at(DAY0 + 2 * DAY, 120), 0);
  st->fold(at(DAY0, 120), 0);
  st->fold(at(DAY0 + DAY, 120), 0);
  EXPECT_EQ(st->summarize(DAY0 + 2 * DAY + 3600, 0).currentStreak, 3);
}

TEST(ReadingStats, UnknownClockGivesTotalsOnly) {
  auto st = fresh();
  st->fold(at(DAY0, 120), 0);
  const Summary s = st->summarize(0, 0);
  EXPECT_TRUE(s.hasData);
  EXPECT_EQ(s.totalSeconds, 120u);
  EXPECT_EQ(s.todaySeconds, 0u);
  EXPECT_EQ(s.currentStreak, 0);
}

TEST(ReadingStats, CacheRoundTrip) {
  auto st = fresh();
  for (int d = 0; d < 20; ++d) st->fold(at(DAY0 + d * DAY, 100 + d, d % 3 ? "/a" : "/b", d * 500), 0);
  std::vector<uint8_t> buf(Stats::serializedSize());
  ASSERT_EQ(st->serialize(buf.data(), buf.size(), 1234, 0xabcd), buf.size());
  auto back = fresh();
  uint32_t off = 0, head = 0;
  ASSERT_TRUE(back->deserialize(buf.data(), buf.size(), off, head));
  EXPECT_EQ(off, 1234u);
  EXPECT_EQ(head, 0xabcdu);
  const Summary a = st->summarize(DAY0 + 19 * DAY + 3600, 0);
  const Summary b = back->summarize(DAY0 + 19 * DAY + 3600, 0);
  EXPECT_EQ(a.totalSeconds, b.totalSeconds);
  EXPECT_EQ(a.currentStreak, b.currentStreak);
  EXPECT_EQ(a.booksFinished, b.booksFinished);
  EXPECT_EQ(a.monthSeconds, b.monthSeconds);
}

TEST(ReadingStats, CacheRejectsBadInput) {
  auto st = fresh();
  std::vector<uint8_t> buf(Stats::serializedSize());
  st->serialize(buf.data(), buf.size(), 0, 0);
  uint32_t off, head;
  EXPECT_FALSE(st->deserialize(buf.data(), buf.size() - 1, off, head));  // wrong size
  auto wrongVersion = buf;
  wrongVersion[4] ^= 0xff;
  EXPECT_FALSE(st->deserialize(wrongVersion.data(), wrongVersion.size(), off, head));
  auto wrongMagic = buf;
  wrongMagic[0] ^= 0xff;
  EXPECT_FALSE(st->deserialize(wrongMagic.data(), wrongMagic.size(), off, head));
  EXPECT_EQ(st->serialize(buf.data(), buf.size() - 1, 0, 0), 0u);  // buffer too small
}

TEST(ReadingStats, IncrementalFoldEqualsRebuild) {
  std::vector<std::string> lines;
  for (int i = 0; i < 300; ++i) {
    char path[16];
    snprintf(path, sizeof(path), "/b%d", i % 17);
    lines.push_back(line(DAY0 + (i / 3) * DAY + (i % 3) * 3600, 30 + (i * 37) % 900, 420, (i * 311) % 10001, path));
  }
  auto full = fresh();
  for (const auto& l : lines) full->foldLine(l.data(), l.size(), 0);

  auto inc = fresh();
  std::vector<uint8_t> buf(Stats::serializedSize());
  for (size_t i = 0; i < lines.size(); ++i) {
    inc->foldLine(lines[i].data(), lines[i].size(), 0);
    if (i % 50 == 0) {  // save and reload the cache now and then
      inc->serialize(buf.data(), buf.size(), 0, 0);
      inc = fresh();
      uint32_t off, head;
      ASSERT_TRUE(inc->deserialize(buf.data(), buf.size(), off, head));
    }
  }
  const int64_t now = DAY0 + 99 * DAY + 7200;
  const Summary a = full->summarize(now, 420);
  const Summary b = inc->summarize(now, 420);
  EXPECT_EQ(a.totalSeconds, b.totalSeconds);
  EXPECT_EQ(a.sessions, b.sessions);
  EXPECT_EQ(a.currentStreak, b.currentStreak);
  EXPECT_EQ(a.longestStreak, b.longestStreak);
  EXPECT_EQ(a.booksFinished, b.booksFinished);
  EXPECT_EQ(a.weekSeconds, b.weekSeconds);
  for (int i = 0; i < 7; ++i) EXPECT_EQ(a.last7[i], b.last7[i]);
}

TEST(ReadingStats, FinishedOverflowStillCounts) {
  auto st = fresh();
  char path[16];
  for (int i = 0; i < readingstats::MAX_FINISHED + 10; ++i) {
    snprintf(path, sizeof(path), "/f%d", i);
    st->fold(at(DAY0 + i, 20, path, 10000), 0);
  }
  EXPECT_EQ(st->summarize(DAY0 + DAY, 0).booksFinished, static_cast<uint32_t>(readingstats::MAX_FINISHED + 10));
}

TEST(ReadingStats, StateSizeIsBounded) {
  // The state lives on the heap while Home computes; keep it small (plan: about 6 KB).
  EXPECT_LE(sizeof(Stats), 7u * 1024u);
}

TEST(ReadingStats, TenThousandLineRebuildIsFast) {
  std::vector<std::string> lines;
  lines.reserve(10000);
  for (int i = 0; i < 10000; ++i) lines.push_back(line(DAY0 - 500 * DAY + i * 4000, 600, 420, i % 10001));
  auto st = fresh();
  const auto t0 = std::chrono::steady_clock::now();
  for (const auto& l : lines) st->foldLine(l.data(), l.size(), 0);
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  RecordProperty("rebuild_ms", static_cast<int>(ms));
  EXPECT_EQ(st->summarize(0, 0).sessions, 10000u);
  EXPECT_LT(ms, 2000);
}
