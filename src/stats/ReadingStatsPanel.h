#pragma once

#include <cstddef>

#include "stats/ReadingStats.h"

class GfxRenderer;
struct Rect;

namespace readingstats {

// Draws the Home stats panel (streak, today, this week, books finished, last 7 days) inside `rect`.
void drawPanel(GfxRenderer& renderer, const Rect& rect, const Summary& summary);

// Parts shared by the Home panel and the stats page.
void formatDuration(char* out, size_t size, uint32_t seconds);
// Big streak number, "day streak" and the best streak below; returns the y below it.
int drawStreak(GfxRenderer& renderer, int x, int y, const Summary& summary);
// One "label ........ value" row; returns the y of the next row.
int drawRow(GfxRenderer& renderer, const Rect& rect, int y, const char* label, const char* value);
// Seven bars, oldest first; today is solid black.
void drawBars(GfxRenderer& renderer, const Rect& rect, const Summary& summary);

}  // namespace readingstats
