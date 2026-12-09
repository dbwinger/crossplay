#pragma once

// CAMP TO EMPIRE's map: a kMapW x kMapH isometric grid with three rows of
// water along the bottom edge and a row of coast above them. toScreen() and
// toTile() are the only projection: the activity draws and hit-tests through
// the same two functions, so a tap always lands on the tile drawn under it.
//
// Freestanding: host-tests/empire drives it.

#include <cstdint>

#include "EmpireRules.h"

namespace empire {

Site siteAt(int x, int y);

// Index into c.b of the building covering (x, y), or -1.
int occupantAt(const City& c, int x, int y);

// On the map, on the site its spec needs, with every footprint tile free.
// `ignore` is a building that is moving and may land on its own tiles.
bool fits(const City& c, Type t, int x, int y, int ignore = -1);

// halfW, halfH: half a tile's diamond. originX, originY: where tile (0, 0)'s
// top vertex sits at pan (0, 0).
struct Iso {
  int halfW;
  int halfH;
  int originX;
  int originY;
};

// The top vertex of tile (tx, ty)'s diamond.
void toScreen(const Iso& iso, int panX, int panY, int tx, int ty, int& sx, int& sy);
// False for a point on no tile.
bool toTile(const Iso& iso, int panX, int panY, int sx, int sy, int& tx, int& ty);
// Keeps a viewW x viewH view inside the map's bounding box (centered on an
// axis where the map is smaller than the view).
void clampPan(const Iso& iso, int viewW, int viewH, int16_t& panX, int16_t& panY);

constexpr uint8_t kNorth = 1, kEast = 2, kSouth = 4, kWest = 8;
// Which neighbors are Track or a TrainStation: the piece a track tile draws.
uint8_t trackShape(const City& c, int x, int y);

// Roads: the front edges (kEast: toward x+1, kSouth: toward y+1) of the
// building standing on (x, y) that face an empty plot of land or coast. Only a
// front edge with nothing in front of it can be seen; anything behind a
// building is covered by it.
uint8_t frontPaths(const City& c, int x, int y);

}  // namespace empire
