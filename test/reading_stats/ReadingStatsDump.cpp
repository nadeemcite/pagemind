// Prints the stats summary of a reading_sessions.jsonl as JSON, for the
// comparison against scripts/reading_stats_ref.py.
// Usage: ReadingStatsDump <log.jsonl> <now-unix> <tz-minutes>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "stats/ReadingStats.h"

int main(int argc, char** argv) {
  if (argc != 4) {
    fprintf(stderr, "usage: %s <log.jsonl> <now> <tz-minutes>\n", argv[0]);
    return 2;
  }
  FILE* f = fopen(argv[1], "rb");
  if (!f) return 2;
  auto stats = std::make_unique<readingstats::Stats>();
  char line[1024];
  while (fgets(line, sizeof(line), f)) {
    size_t n = strlen(line);
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) --n;
    stats->foldLine(line, n, 0);
  }
  fclose(f);
  const int64_t now = strtoll(argv[2], nullptr, 10);
  const int tz = atoi(argv[3]);
  const readingstats::Summary s = stats->summarize(now, tz);
  printf("{\"sessions\":%" PRIu32 ",\"total\":%" PRIu64 ",\"today\":%" PRIu32 ",\"week\":%" PRIu32
         ",\"month\":%" PRIu32 ",\"streak\":%u,\"longest\":%u,\"finished\":%" PRIu32 ",\"last7\":[",
         s.sessions, s.totalSeconds, s.todaySeconds, s.weekSeconds, s.monthSeconds, s.currentStreak, s.longestStreak,
         s.booksFinished);
  for (int i = 0; i < 7; ++i) printf("%s%" PRIu32, i ? "," : "", s.last7[i]);
  printf("]}\n");
  return 0;
}
