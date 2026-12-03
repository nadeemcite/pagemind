#pragma once

#include "components/themes/lyra/Lyra3CoversTheme.h"
#include "stats/ReadingStats.h"

// PageMind default: the three-covers look with one cover and the reading stats panel in columns two and three.
// Home loads one recent book for this theme and hands over the stats summary before drawing.
class PageMindTheme : public Lyra3CoversTheme {
 public:
  static void setStatsSummary(const readingstats::Summary& summary);
  // Hides the panel, e.g. when the clock is not trusted and days cannot be counted.
  static void clearStatsSummary();

  void drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                           const int selectorIndex, bool& coverRendered, bool& coverBufferStored, bool& bufferRestored,
                           std::function<bool()> storeCoverBuffer, int progress) const override;

 private:
  static readingstats::Summary statsSummary;
  static bool hasStatsSummary;
};
