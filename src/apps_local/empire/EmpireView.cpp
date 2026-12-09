#include "EmpireView.h"

#include <FreeInkUIIcon.h>

#include "EmpireSprites.h"

namespace empire {
namespace {

namespace fui = freeink::ui;

constexpr int kMaxBuses = 3;

void tileTop(const MapView& v, const int tx, const int ty, int& sx, int& sy) {
  toScreen(v.iso, v.panX, v.panY, tx, ty, sx, sy);
  sx += v.rect.x;
  sy += v.rect.y;
}

bool onScreen(const MapView& v, const int sx, const int sy) {
  return sx + kSpriteSize > v.rect.x && sx < v.rect.right() && sy + kSpriteSize > v.rect.y && sy < v.rect.bottom();
}

void blit(fui::DrawTarget& t, const freeink::Icon* icon, const int x, const int y, const fui::Color color) {
  if (icon == nullptr) return;
  t.bitmap(fui::makeRect(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(icon->w),
                         static_cast<int16_t>(icon->h)),
           fui::bitmapFromIcon(*icon), fui::BitmapMode::Center, fui::Paint::solid(color));
}

// A sprite whose canvas anchor goes on (ax, ay): silhouette in white, then ink.
void stamp(fui::DrawTarget& t, const Sprite& s, const int ax, const int ay) {
  const int x = ax - s.anchorX;
  const int y = ay - s.anchorY;
  blit(t, s.mask, x, y, fui::Color::White);
  blit(t, s.art, x, y, fui::Color::Black);
}

void dashed(fui::DrawTarget& t, const int x0, const int y0, const int x1, const int y1) {
  constexpr int kSteps = 8;
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int i = 0; i < kSteps; i += 2) {
    const fui::Point a{static_cast<int16_t>(x0 + (x1 - x0) * i / kSteps), static_cast<int16_t>(y0 + (y1 - y0) * i / kSteps)};
    const fui::Point b{static_cast<int16_t>(x0 + (x1 - x0) * (i + 1) / kSteps),
                       static_cast<int16_t>(y0 + (y1 - y0) * (i + 1) / kSteps)};
    t.line(a, b, 2, ink);
  }
}

void diamond(fui::DrawTarget& t, const MapView& v, const int tx, const int ty, const bool solid) {
  int sx = 0, sy = 0;
  tileTop(v, tx, ty, sx, sy);
  const int w = v.iso.halfW - 3;
  const int h = v.iso.halfH - 2;
  const int cy = sy + v.iso.halfH;
  const int px[4] = {sx, sx + w, sx, sx - w};
  const int py[4] = {cy - h, cy, cy + h, cy};
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int i = 0; i < 4; ++i) {
    const int j = (i + 1) % 4;
    if (solid) {
      t.line(fui::Point{static_cast<int16_t>(px[i]), static_cast<int16_t>(py[i])},
             fui::Point{static_cast<int16_t>(px[j]), static_cast<int16_t>(py[j])}, 3, ink);
    } else {
      dashed(t, px[i], py[i], px[j], py[j]);
    }
  }
}

// Calls `f(ax, ay, bx, by)` with the ends of every road: each front edge of a
// building that faces an empty plot (frontPaths).
template <typename F>
void eachRoad(const MapView& v, F f) {
  const City& c = *v.city;
  for (int i = 0; i < c.count; ++i) {
    const Building& b = c.b[i];
    const uint8_t paths = frontPaths(c, b.x, b.y);
    int ax = 0, ay = 0, bx = 0, by = 0;
    if (paths & kEast) {
      tileTop(v, b.x + 1, b.y, ax, ay);
      tileTop(v, b.x + 1, b.y + 1, bx, by);
      f(ax, ay, bx, by);
    }
    if (paths & kSouth) {
      tileTop(v, b.x, b.y + 1, ax, ay);
      tileTop(v, b.x + 1, b.y + 1, bx, by);
      f(ax, ay, bx, by);
    }
  }
}

// The train stands on the track tile touching the station, lengthwise along
// the rails there; with no track yet, at the platform.
void drawTrain(fui::DrawTarget& t, const MapView& v) {
  const City& c = *v.city;
  for (int i = 0; i < c.count; ++i) {
    const Building& st = c.b[i];
    if (st.type != Type::TrainStation) continue;
    const int nx[4] = {st.x, st.x + 1, st.x, st.x - 1};
    const int ny[4] = {st.y - 1, st.y, st.y + 1, st.y};
    for (int k = 0; k < 4; ++k) {
      const int j = occupantAt(c, nx[k], ny[k]);
      if (j < 0 || c.b[j].type != Type::Track) continue;
      const uint8_t shape = trackShape(c, nx[k], ny[k]);
      int sx = 0, sy = 0;
      tileTop(v, nx[k], ny[k], sx, sy);
      stamp(t, trainSprite((shape & (kEast | kWest)) != 0 && (shape & (kNorth | kSouth)) == 0), sx, sy);
      return;
    }
    int sx = 0, sy = 0;
    tileTop(v, st.x, st.y, sx, sy);
    stamp(t, trainSprite(true), sx, sy + v.iso.halfH / 2);
    return;
  }
}

}  // namespace

void tileCenter(const MapView& v, const int tx, const int ty, int& sx, int& sy) {
  tileTop(v, tx, ty, sx, sy);
  sy += v.iso.halfH;
}

bool tileAt(const MapView& v, const int sx, const int sy, int& tx, int& ty) {
  if (sx < v.rect.x || sy < v.rect.y || sx >= v.rect.right() || sy >= v.rect.bottom()) return false;
  return toTile(v.iso, v.panX, v.panY, sx - v.rect.x, sy - v.rect.y, tx, ty);
}

void drawMap(fui::DrawTarget& t, const MapView& v) {
  if (v.city == nullptr) return;
  const City& c = *v.city;
  const fui::Rect oldClip = t.clipRect();
  t.setClipRect(v.rect);
  t.fill(v.rect, fui::Paint::solid(fui::Color::White));

  for (int ty = 0; ty < kMapH; ++ty) {
    for (int tx = 0; tx < kMapW; ++tx) {
      const Site site = siteAt(tx, ty);
      if (site == Site::Land) continue;
      int sx = 0, sy = 0;
      tileTop(v, tx, ty, sx, sy);
      if (!onScreen(v, sx - kSpriteAnchorX, sy - kSpriteAnchorY)) continue;
      blit(t, site == Site::Water ? &waterArt() : &coastArt(), sx - kSpriteAnchorX, sy - kSpriteAnchorY,
           fui::Color::Black);
    }
  }

  if (v.placing != Type::Count) {
    for (int ty = 0; ty < kMapH; ++ty) {
      for (int tx = 0; tx < kMapW; ++tx) {
        if (fits(c, v.placing, tx, ty, v.moving)) diamond(t, v, tx, ty, false);
      }
    }
  }

  eachRoad(v, [&](const int ax, const int ay, const int bx, const int by) { dashed(t, ax, ay, bx, by); });

  // Back to front: a building's depth is its front corner's x + y.
  for (int depth = 0; depth <= kMapW + kMapH; ++depth) {
    for (int i = 0; i < c.count; ++i) {
      const Building& b = c.b[i];
      if (b.x + b.y + spec(b.type).footprint - 1 != depth) continue;
      int sx = 0, sy = 0;
      tileTop(v, b.x, b.y, sx, sy);
      if (!onScreen(v, sx - kSpriteAnchorX, sy - kSpriteAnchorY)) continue;
      if (b.type == Type::Track) {
        blit(t, &trackArt(trackShape(c, b.x, b.y)), sx - kSpriteAnchorX, sy - kSpriteAnchorY, fui::Color::Black);
        continue;
      }
      stamp(t, spriteFor(b.type, b.kind), sx, sy);
      if (b.type == Type::Harbor && b.y + 1 < kMapH && occupantAt(c, b.x, b.y + 1) < 0) {
        int bx = 0, by = 0;
        tileTop(v, b.x, b.y + 1, bx, by);
        stamp(t, mooredBoat(), bx, by);
      }
      blit(t, signFor(b.type, b.kind), sx - kSpriteAnchorX, sy - kSpriteAnchorY, fui::Color::Black);
      if (b.damaged) blit(t, &damageArt(), sx - kSpriteAnchorX, sy - kSpriteAnchorY, fui::Color::Black);
    }
  }

  if (count(c, Type::BusDepot) > 0) {
    int buses = 0;
    eachRoad(v, [&](const int ax, const int ay, const int bx, const int by) {
      if (buses >= kMaxBuses) return;
      ++buses;
      // The bus's canvas puts its wheels on the tile's center, (48, 80).
      stamp(t, busSprite(), (ax + bx) / 2, (ay + by) / 2 - v.iso.halfH);
    });
  }

  drawTrain(t, v);
  if (v.focusX >= 0 && v.focusY >= 0) diamond(t, v, v.focusX, v.focusY, true);
  t.setClipRect(oldClip);
}

}  // namespace empire
