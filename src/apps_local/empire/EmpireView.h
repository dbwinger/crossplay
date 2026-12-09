#pragma once

// The map, drawn: ground, plots to choose from while placing, roads, the
// buildings back to front with their signs and damage, and buses. Drawn
// through a FreeInkUI target, clipped to the map's rect, so it needs no
// renderer of its own.

#include <FreeInkUI.h>

#include "EmpireMap.h"
#include "EmpireRules.h"
#include "EmpireSprites.h"

namespace empire {

struct MapView {
  const City* city = nullptr;
  // Origin relative to `rect`'s top left: far enough in that the leftmost
  // tile and the tallest building on the top row are on the map.
  Iso iso{kTileW / 2, kTileW / 4, kMapH * kTileW / 2, kSpriteAnchorY};
  int16_t panX = 0;
  int16_t panY = 0;
  freeink::ui::Rect rect{};
  // While placing or moving: the type being placed, plots it fits are dotted.
  Type placing = Type::Count;
  int moving = -1;  // the building being moved, which may land on its own tiles
  int focusX = -1;  // the plot the buttons have selected
  int focusY = -1;
};

void drawMap(freeink::ui::DrawTarget& target, const MapView& view);

// The map rect's point over tile (tx, ty)'s center, in screen coordinates.
void tileCenter(const MapView& view, int tx, int ty, int& sx, int& sy);
// The tile under a screen point, or false.
bool tileAt(const MapView& view, int sx, int sy, int& tx, int& ty);

}  // namespace empire
