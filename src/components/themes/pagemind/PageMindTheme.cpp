#include "PageMindTheme.h"

#include <GfxRenderer.h>

#include "RecentBooksStore.h"
#include "stats/ReadingStatsPanel.h"

readingstats::Summary PageMindTheme::statsSummary;
bool PageMindTheme::hasStatsSummary = false;

void PageMindTheme::setStatsSummary(const readingstats::Summary& summary) {
  statsSummary = summary;
  hasStatsSummary = true;
}

void PageMindTheme::clearStatsSummary() { hasStatsSummary = false; }

void PageMindTheme::drawRecentBookCover(GfxRenderer& renderer, const Rect rect,
                                        const std::vector<RecentBook>& recentBooks, const int selectorIndex,
                                        bool& coverRendered, bool& coverBufferStored, bool& bufferRestored,
                                        std::function<bool()> storeCoverBuffer, const int progress) const {
  // With one book loaded, the three-covers drawing fills only the first column.
  Lyra3CoversTheme::drawRecentBookCover(renderer, rect, recentBooks, selectorIndex, coverRendered, coverBufferStored,
                                        bufferRestored, std::move(storeCoverBuffer), progress);
  // Without a book the theme draws its empty message across the whole tile.
  if (!hasStatsSummary || recentBooks.empty()) return;

  constexpr int PANEL_INSET = 12;
  constexpr int SELECTION_RING = 8;  // Lyra3CoversTheme's cover selection padding
  constexpr int CORNER_RADIUS = 6;
  const int padding = Lyra3CoversMetrics::values.contentSidePadding;
  const int tileWidth = (rect.width - 2 * padding) / 3;  // same columns as Lyra3CoversTheme
  const int panelX = rect.x + padding + tileWidth + PANEL_INSET;
  // The panel is the selectable tile after the book (HomeActivity::tileCount).
  if (selectorIndex == static_cast<int>(recentBooks.size())) {
    const int ringX = rect.x + padding + tileWidth;
    const int ringW = rect.x + rect.width - padding - ringX;
    renderer.fillRoundedRect(ringX, rect.y, ringW, rect.height, CORNER_RADIUS, Color::LightGray);
    renderer.fillRect(ringX + SELECTION_RING, rect.y + SELECTION_RING, ringW - 2 * SELECTION_RING,
                      rect.height - 2 * SELECTION_RING, false);
  }
  readingstats::drawPanel(renderer,
                          Rect{panelX, rect.y + PANEL_INSET, rect.x + rect.width - padding - PANEL_INSET - panelX,
                               rect.height - 2 * PANEL_INSET},
                          statsSummary);
}
