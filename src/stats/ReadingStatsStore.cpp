#include "ReadingStatsStore.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <TrustedTime.h>

#include <algorithm>
#include <cstring>
#include <ctime>

namespace readingstats {
namespace {

constexpr const char* LOG_PATH = "/.crosspoint/reading_sessions.jsonl";
constexpr const char* CACHE_PATH = "/.crosspoint/reading_stats.bin";
constexpr const char* CACHE_TMP_PATH = "/.crosspoint/reading_stats.tmp";
// Same line limit as the log writer (src/sync/ReadingSessionLog.cpp); longer lines are skipped there too.
constexpr size_t MAX_LINE = 512;
// Bytes of the log's start that identify it in the cache: a replaced log is folded again from its start.
constexpr size_t HEAD_BYTES = 64;

bool readHead(uint32_t& head) {
  head = Stats::hash("", 0);
  HalFile file = Storage.open(LOG_PATH);
  if (!file) return false;
  uint8_t buf[HEAD_BYTES];
  const size_t got = file.read(buf, sizeof(buf));
  file.close();
  head = Stats::hash(reinterpret_cast<const char*>(buf), got);
  return true;
}

bool writeCache(const Stats& stats, const uint32_t offset, const uint32_t head) {
  const auto buffer = makeUniqueNoThrow<uint8_t[]>(Stats::serializedSize());
  if (!buffer) return false;
  if (stats.serialize(buffer.get(), Stats::serializedSize(), offset, head) == 0) return false;
  {
    HalFile file;
    if (!Storage.openFileForWrite("STATS", CACHE_TMP_PATH, file)) return false;
    const bool written = file.write(buffer.get(), Stats::serializedSize()) == Stats::serializedSize();
    file.flush();
    // A torn cache only costs a rebuild from the log.
    if (!written) return false;
  }
  Storage.remove(CACHE_PATH);
  return Storage.rename(CACHE_TMP_PATH, CACHE_PATH);
}

// Folds every complete line from `offset` to the end of the file.
// Returns the new offset: just past the last complete line, so a line cut by a power cut is read once it is finished.
size_t foldFrom(HalFile& file, Stats& stats, const size_t offset, const int64_t now) {
  const auto chunk = makeUniqueNoThrow<char[]>(MAX_LINE + 1);
  if (!chunk) return offset;
  char* const line = chunk.get();
  size_t length = 0;
  bool overlong = false;
  size_t at = offset;
  size_t complete = offset;

  const size_t size = file.size();
  while (at < size) {
    if (!file.seek(at)) break;
    // Read up to the end of the buffer, or one byte short of it: a full buffer without a newline means overlong.
    const int got = static_cast<int>(file.read(line + length, MAX_LINE - length));
    if (got <= 0) break;
    at += static_cast<size_t>(got);
    length += static_cast<size_t>(got);

    size_t start = 0;
    for (size_t i = 0; i < length; ++i) {
      if (line[i] != '\n') continue;
      if (!overlong) stats.foldLine(line + start, i - start, now);
      start = i + 1;
      complete = at - length + i + 1;  // file offset just past this newline
      overlong = false;
    }
    if (start > 0) {
      memmove(line, line + start, length - start);
      length -= start;
    }
    overlong = overlong || length >= MAX_LINE;
    if (length >= MAX_LINE) length = 0;
  }
  return complete;
}

}  // namespace

int localUtcOffsetMinutes(const int64_t at) {
  const time_t t = static_cast<time_t>(at);
  struct tm local;
  struct tm utc;
  localtime_r(&t, &local);
  gmtime_r(&t, &utc);
  utc.tm_isdst = local.tm_isdst;
  return static_cast<int>((t - mktime(&utc)) / 60);
}

bool refresh(Stats& stats, const int64_t now) {
  uint32_t offset = 0;
  uint32_t cachedHead = 0;
  uint32_t head = 0;
  bool fromCache = false;

  const bool haveHead = readHead(head);
  {
    HalFile file = Storage.open(CACHE_PATH);
    if (file) {
      const auto buffer = makeUniqueNoThrow<uint8_t[]>(Stats::serializedSize());
      if (buffer && file.read(buffer.get(), Stats::serializedSize()) == Stats::serializedSize() &&
          stats.deserialize(buffer.get(), Stats::serializedSize(), offset, cachedHead) && haveHead &&
          cachedHead == head) {
        fromCache = true;
      }
    }
  }

  HalFile file = Storage.open(LOG_PATH);
  if (!file) {
    if (!fromCache) stats.reset();
    return !Storage.exists(LOG_PATH);
  }
  if (!fromCache) {
    stats.reset();
    offset = 0;
  }
  if (offset > file.size()) {  // the log shrank: replaced by a shorter file with the same start
    stats.reset();
    offset = 0;
  }
  const size_t start = offset;
  const size_t folded = foldFrom(file, stats, offset, now);
  file.close();
  LOG_DBG("STATS", "%s; folded %u new log bytes", fromCache ? "From cache" : "Full rebuild",
          static_cast<unsigned>(folded - start));
  if (folded != start && !writeCache(stats, static_cast<uint32_t>(folded), head)) {
    LOG_DBG("STATS", "Cache not saved; the log will be folded again next time");
  }
  return true;
}

bool loadSummary(Summary& summary, RecentBook* books, int* bookCount) {
  summary = {};
  if (bookCount) *bookCount = 0;
  const int64_t now = trustedtime::trustedNow();
  if (now <= 0) return false;
  const auto stats = makeUniqueNoThrow<Stats>();
  if (!stats) {
    LOG_ERR("STATS", "OOM: reading stats (%u bytes)", static_cast<unsigned>(sizeof(Stats)));
    return false;
  }
  refresh(*stats, now);
  summary = stats->summarize(now, localUtcOffsetMinutes(now));
  if (books && bookCount) {
    int count = 0;
    const RecentBook* recent = stats->recentBooks(count);
    *bookCount = std::min(count, RECENT_BOOK_SLOTS);
    std::copy(recent, recent + *bookCount, books);
  }
  return true;
}

}  // namespace readingstats
