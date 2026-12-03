#include "ReadingStatsPanel.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "components/themes/BaseTheme.h"
#include "fontIds.h"

namespace readingstats {
namespace {

constexpr int BAR_AREA_HEIGHT = 34;
constexpr int BAR_GAP = 6;

}  // namespace

void formatDuration(char* out, const size_t size, const uint32_t seconds) {
  const uint32_t minutes = seconds / 60;
  if (seconds == 0) {
    snprintf(out, size, "%s", tr(STR_STATS_NO_MIN));
  } else if (minutes == 0) {
    snprintf(out, size, "%s", tr(STR_STATS_UNDER_MIN));
  } else if (minutes < 60) {
    snprintf(out, size, tr(STR_STATS_MIN), static_cast<int>(minutes));
  } else if (minutes % 60 == 0) {
    snprintf(out, size, tr(STR_STATS_H), static_cast<int>(minutes / 60));
  } else {
    snprintf(out, size, tr(STR_STATS_H_MIN), static_cast<int>(minutes / 60), static_cast<int>(minutes % 60));
  }
}

int drawRow(GfxRenderer& renderer, const Rect& rect, const int y, const char* label, const char* value) {
  renderer.drawText(SMALL_FONT_ID, rect.x, y, label, true);
  const int valueWidth = renderer.getTextWidth(UI_10_FONT_ID, value, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, rect.x + rect.width - valueWidth, y, value, true, EpdFontFamily::BOLD);
  return y + std::max(renderer.getLineHeight(SMALL_FONT_ID), renderer.getLineHeight(UI_10_FONT_ID)) + 4;
}

void drawBars(GfxRenderer& renderer, const Rect& rect, const Summary& summary) {
  const uint32_t most = *std::max_element(summary.last7, summary.last7 + 7);
  const int barWidth = (rect.width - 6 * BAR_GAP) / 7;
  const int bottom = rect.y + rect.height;
  for (int i = 0; i < 7; ++i) {
    const int x = rect.x + i * (barWidth + BAR_GAP);
    const int height = most == 0 ? 0 : static_cast<int>(summary.last7[i] * static_cast<uint32_t>(rect.height) / most);
    renderer.fillRect(x, bottom - 2, barWidth, 2, true);  // baseline, so empty days still show
    if (height <= 2) continue;
    if (i == 6) {
      renderer.fillRect(x, bottom - height, barWidth, height, true);  // today
    } else {
      renderer.fillRectDither(x, bottom - height, barWidth, height, Color::DarkGray);
    }
  }
}

int drawStreak(GfxRenderer& renderer, const int x, int y, const Summary& summary) {
  char text[32];
  snprintf(text, sizeof(text), "%u", static_cast<unsigned>(summary.currentStreak));
  renderer.drawText(NOTOSANS_18_FONT_ID, x, y, text, true, EpdFontFamily::BOLD);
  const int bigHeight = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int numberWidth = renderer.getTextWidth(NOTOSANS_18_FONT_ID, text, EpdFontFamily::BOLD);
  const int labelHeight = renderer.getLineHeight(UI_12_FONT_ID);
  renderer.drawText(UI_12_FONT_ID, x + numberWidth + 8, y + (bigHeight - labelHeight) / 2, tr(STR_STATS_DAY_STREAK),
                    true);
  y += bigHeight;

  if (summary.longestStreak == 1) {
    snprintf(text, sizeof(text), "%s", tr(STR_STATS_BEST_ONE_DAY));
  } else {
    snprintf(text, sizeof(text), tr(STR_STATS_BEST_DAYS), static_cast<int>(summary.longestStreak));
  }
  renderer.drawText(SMALL_FONT_ID, x, y, text, true);
  return y + renderer.getLineHeight(SMALL_FONT_ID);
}

void drawPanel(GfxRenderer& renderer, const Rect& rect, const Summary& summary) {
  if (rect.width <= 0 || rect.height <= 0) return;

  if (!summary.hasData) {
    const auto lines = renderer.wrappedText(UI_10_FONT_ID, tr(STR_STATS_EMPTY), rect.width, 4);
    const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    int y = rect.y + (rect.height - static_cast<int>(lines.size()) * lineHeight) / 2;
    for (const auto& line : lines) {
      renderer.drawText(UI_10_FONT_ID, rect.x, y, line.c_str(), true);
      y += lineHeight;
    }
    return;
  }

  char text[32];
  int y = rect.y;

  y = drawStreak(renderer, rect.x, y, summary) + 6;

  renderer.drawLine(rect.x, y, rect.x + rect.width, y, true);
  y += 8;

  formatDuration(text, sizeof(text), summary.todaySeconds);
  y = drawRow(renderer, rect, y, tr(STR_STATS_TODAY), text);
  formatDuration(text, sizeof(text), summary.weekSeconds);
  y = drawRow(renderer, rect, y, tr(STR_STATS_WEEK), text);
  if (summary.booksFinished == 1) {
    snprintf(text, sizeof(text), "%s", tr(STR_STATS_ONE_BOOK));
  } else {
    snprintf(text, sizeof(text), tr(STR_STATS_BOOKS), static_cast<int>(summary.booksFinished));
  }
  y = drawRow(renderer, rect, y, tr(STR_STATS_FINISHED), text);

  // Bars take the space left at the bottom, if the rows left enough of it.
  const int barTop = std::max(y + 4, rect.y + rect.height - BAR_AREA_HEIGHT);
  if (rect.y + rect.height - barTop >= 12) {
    drawBars(renderer, Rect{rect.x, barTop, rect.width, rect.y + rect.height - barTop}, summary);
  }
}

}  // namespace readingstats
