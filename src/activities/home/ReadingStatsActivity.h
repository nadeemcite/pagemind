#pragma once

#include "activities/Activity.h"
#include "stats/ReadingStats.h"

struct Rect;

// Full reading stats page, opened from the stats panel on the PageMind default Home.
class ReadingStatsActivity final : public Activity {
 public:
  explicit ReadingStatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("ReadingStats", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // Copied out of the ~6 KB Stats, which is freed in onEnter.
  readingstats::Summary summary;
  readingstats::RecentBook books[readingstats::RECENT_BOOK_SLOTS];
  int bookCount = 0;

  int drawTotals(const Rect& rect, int y) const;
  void drawRecentBooks(const Rect& rect, int y) const;
};
