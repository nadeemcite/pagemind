#include "ReadingStatsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "stats/ReadingStatsPanel.h"
#include "stats/ReadingStatsStore.h"

namespace {
constexpr int BAR_CHART_HEIGHT = 80;
constexpr int SECTION_GAP = 14;

int drawHeading(GfxRenderer& renderer, const int x, const int y, const char* text) {
  renderer.drawText(UI_12_FONT_ID, x, y, text, true, EpdFontFamily::BOLD);
  return y + renderer.getLineHeight(UI_12_FONT_ID) + 4;
}
}  // namespace

void ReadingStatsActivity::onEnter() {
  Activity::onEnter();
  // Without a clock or on OOM the summary stays empty and the page shows the empty hint.
  readingstats::loadSummary(summary, books, &bookCount);
  requestUpdate();
}

void ReadingStatsActivity::loop() {
  // A header back tap also arrives as Back.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) finish();
}

int ReadingStatsActivity::drawTotals(const Rect& rect, int y) const {
  char text[32];
  y = readingstats::drawStreak(renderer, rect.x, y, summary) + 6;
  renderer.drawLine(rect.x, y, rect.x + rect.width, y, true);
  y += 8;

  readingstats::formatDuration(text, sizeof(text), summary.todaySeconds);
  y = readingstats::drawRow(renderer, rect, y, tr(STR_STATS_TODAY), text);
  readingstats::formatDuration(text, sizeof(text), summary.weekSeconds);
  y = readingstats::drawRow(renderer, rect, y, tr(STR_STATS_WEEK), text);
  readingstats::formatDuration(text, sizeof(text), summary.monthSeconds);
  y = readingstats::drawRow(renderer, rect, y, tr(STR_STATS_MONTH), text);
  // All time can pass 2^32 s only after 136 years; clamp rather than wrap.
  readingstats::formatDuration(text, sizeof(text),
                               static_cast<uint32_t>(std::min<uint64_t>(summary.totalSeconds, UINT32_MAX)));
  y = readingstats::drawRow(renderer, rect, y, tr(STR_STATS_ALL_TIME), text);
  if (summary.booksFinished == 1) {
    snprintf(text, sizeof(text), "%s", tr(STR_STATS_ONE_BOOK));
  } else {
    snprintf(text, sizeof(text), tr(STR_STATS_BOOKS), static_cast<int>(summary.booksFinished));
  }
  y = readingstats::drawRow(renderer, rect, y, tr(STR_STATS_FINISHED), text);
  snprintf(text, sizeof(text), "%u", static_cast<unsigned>(summary.sessions));
  y = readingstats::drawRow(renderer, rect, y, tr(STR_STATS_SESSIONS), text);

  y = drawHeading(renderer, rect.x, y + SECTION_GAP, tr(STR_STATS_LAST_7));
  readingstats::drawBars(renderer, Rect{rect.x, y, rect.width, BAR_CHART_HEIGHT}, summary);
  return y + BAR_CHART_HEIGHT;
}

void ReadingStatsActivity::drawRecentBooks(const Rect& rect, int y) const {
  if (bookCount == 0) return;
  y = drawHeading(renderer, rect.x, y, tr(STR_STATS_RECENT));
  const int titleHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int detailHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int bottom = rect.y + rect.height;
  char duration[24];
  char detail[48];
  for (int i = 0; i < bookCount && y + titleHeight + detailHeight <= bottom; ++i) {
    const auto& book = books[i];
    const std::string title = renderer.truncatedText(UI_10_FONT_ID, book.title, rect.width, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, rect.x, y, title.c_str(), true, EpdFontFamily::BOLD);
    y += titleHeight;
    readingstats::formatDuration(duration, sizeof(duration), book.seconds);
    snprintf(detail, sizeof(detail), tr(STR_STATS_BOOK_LINE), duration, static_cast<int>(book.progressBp / 100));
    renderer.drawText(SMALL_FONT_ID, rect.x, y, detail, true);
    y += detailHeight + 8;
  }
}

void ReadingStatsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_STATS_TITLE), nullptr);

  const Rect content = UITheme::getInstance().getContentArea(renderer);
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int bottom = pageHeight - metrics.buttonHintsHeight - metrics.verticalSpacing;
  const Rect area{content.x + metrics.contentSidePadding, top, content.width - 2 * metrics.contentSidePadding,
                  bottom - top};

  if (!summary.hasData) {
    const auto lines = renderer.wrappedText(UI_12_FONT_ID, tr(STR_STATS_EMPTY), area.width, 4);
    int y = area.y;
    for (const auto& line : lines) {
      renderer.drawText(UI_12_FONT_ID, area.x, y, line.c_str(), true);
      y += renderer.getLineHeight(UI_12_FONT_ID);
    }
  } else {
    // Home and its pages are always portrait; the reader alone rotates.
    const int y = drawTotals(area, area.y);
    drawRecentBooks(area, y + SECTION_GAP);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
