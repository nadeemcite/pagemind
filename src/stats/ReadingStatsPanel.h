#pragma once

#include "stats/ReadingStats.h"

class GfxRenderer;
struct Rect;

namespace readingstats {

// Draws the Home stats panel (streak, today, this week, books finished, last 7 days) inside `rect`.
void drawPanel(GfxRenderer& renderer, const Rect& rect, const Summary& summary);

}  // namespace readingstats
