#include "EmpireMap.h"

namespace empire {
namespace {

constexpr int kWaterRows = 3;

bool onMap(const int x, const int y) { return x >= 0 && y >= 0 && x < kMapW && y < kMapH; }

int floorDiv(const int64_t a, const int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return static_cast<int>(q);
}

void clampAxis(int16_t& pan, const int lo, const int hi, const int view) {
  if (hi - lo <= view) {
    pan = static_cast<int16_t>(lo - (view - (hi - lo)) / 2);
    return;
  }
  if (pan < lo) pan = static_cast<int16_t>(lo);
  if (pan > hi - view) pan = static_cast<int16_t>(hi - view);
}

bool isRail(const City& c, const int x, const int y) {
  const int i = occupantAt(c, x, y);
  return i >= 0 && (c.b[i].type == Type::Track || c.b[i].type == Type::TrainStation);
}

}  // namespace

Site siteAt(const int x, const int y) {
  (void)x;
  if (y >= kMapH - kWaterRows) return Site::Water;
  if (y == kMapH - kWaterRows - 1) return Site::Coast;
  return Site::Land;
}

int occupantAt(const City& c, const int x, const int y) {
  for (int i = 0; i < c.count; ++i) {
    const Building& b = c.b[i];
    const int f = spec(b.type).footprint;
    if (x >= b.x && x < b.x + f && y >= b.y && y < b.y + f) return i;
  }
  return -1;
}

bool fits(const City& c, const Type t, const int x, const int y, const int ignore) {
  const Spec& s = spec(t);
  for (int dy = 0; dy < s.footprint; ++dy) {
    for (int dx = 0; dx < s.footprint; ++dx) {
      const int tx = x + dx;
      const int ty = y + dy;
      if (!onMap(tx, ty) || siteAt(tx, ty) != s.site) return false;
      const int occupant = occupantAt(c, tx, ty);
      if (occupant >= 0 && occupant != ignore) return false;
    }
  }
  return true;
}

void toScreen(const Iso& iso, const int panX, const int panY, const int tx, const int ty, int& sx, int& sy) {
  sx = iso.originX + (tx - ty) * iso.halfW - panX;
  sy = iso.originY + (tx + ty) * iso.halfH - panY;
}

bool toTile(const Iso& iso, const int panX, const int panY, const int sx, const int sy, int& tx, int& ty) {
  const int64_t x = sx + panX - iso.originX;
  const int64_t y = sy + panY - iso.originY;
  // Inverse of toScreen: x/halfW = tx - ty, y/halfH = tx + ty (+1 at the center).
  const int64_t a = x * iso.halfH;
  const int64_t b = y * iso.halfW;
  const int64_t d = 2LL * iso.halfW * iso.halfH;
  tx = floorDiv(b + a, d);
  ty = floorDiv(b - a, d);
  return onMap(tx, ty);
}

void clampPan(const Iso& iso, const int viewW, const int viewH, int16_t& panX, int16_t& panY) {
  const int left = iso.originX - kMapH * iso.halfW;
  const int right = iso.originX + kMapW * iso.halfW;
  const int top = iso.originY;
  const int bottom = iso.originY + (kMapW + kMapH) * iso.halfH;
  clampAxis(panX, left, right, viewW);
  clampAxis(panY, top, bottom, viewH);
}

uint8_t trackShape(const City& c, const int x, const int y) {
  uint8_t shape = 0;
  if (isRail(c, x, y - 1)) shape |= kNorth;
  if (isRail(c, x + 1, y)) shape |= kEast;
  if (isRail(c, x, y + 1)) shape |= kSouth;
  if (isRail(c, x - 1, y)) shape |= kWest;
  return shape;
}

uint8_t frontPaths(const City& c, const int x, const int y) {
  const int i = occupantAt(c, x, y);
  if (i < 0) return 0;
  const Building& b = c.b[i];
  if (b.x != x || b.y != y || spec(b.type).footprint != 1 || b.type == Type::Track || b.type == Type::ShippingBoat) {
    return 0;
  }
  const auto open = [&c](const int nx, const int ny) {
    return onMap(nx, ny) && siteAt(nx, ny) != Site::Water && occupantAt(c, nx, ny) < 0;
  };
  uint8_t paths = 0;
  if (open(x + 1, y)) paths |= kEast;
  if (open(x, y + 1)) paths |= kSouth;
  return paths;
}

}  // namespace empire
