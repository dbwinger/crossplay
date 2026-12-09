// CAMP TO EMPIRE's map: where water and coast are, which tile a tap lands on
// (the same projection that draws it), what fits where, and how rails join.

#include <cstdio>
#include <memory>

#include "../../src/apps_local/empire/EmpireMap.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failures;
    std::printf("  FAIL: %s\n", what);
  }
}

using namespace empire;

constexpr Iso kIso{32, 16, 400, 20};

void add(City& c, const Type t, const int x, const int y) {
  c.b[c.count++] = Building{t, 0, static_cast<int16_t>(x), static_cast<int16_t>(y), 0, false};
}

void testSiteRows() {
  check(siteAt(0, kMapH - 1) == Site::Water && siteAt(5, kMapH - 3) == Site::Water, "the bottom three rows are water");
  check(siteAt(5, kMapH - 4) == Site::Coast, "the row above them is coast");
  check(siteAt(5, 0) == Site::Land && siteAt(kCampfireX, kCampfireY) == Site::Land, "the rest is land");
}

void testRoundTrip() {
  bool ok = true;
  const int pans[2][2] = {{0, 0}, {37, -12}};
  for (const auto& pan : pans) {
    for (int ty = 0; ty < kMapH; ++ty) {
      for (int tx = 0; tx < kMapW; ++tx) {
        int sx = 0, sy = 0, bx = -1, by = -1;
        toScreen(kIso, pan[0], pan[1], tx, ty, sx, sy);
        ok = ok && toTile(kIso, pan[0], pan[1], sx, sy + kIso.halfH, bx, by) && bx == tx && by == ty;
        // A point just inside each corner of the diamond is still this tile.
        ok = ok && toTile(kIso, pan[0], pan[1], sx, sy + 2, bx, by) && bx == tx && by == ty;
        ok = ok && toTile(kIso, pan[0], pan[1], sx + kIso.halfW - 4, sy + kIso.halfH, bx, by) && bx == tx && by == ty;
      }
    }
  }
  check(ok, "every tile's center and corners map back to it");
  int bx = 0, by = 0;
  check(!toTile(kIso, 0, 0, 0, 0, bx, by), "a point off the map is no tile");
}

void testOccupant2x2() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  add(*c, Type::Airport, 3, 3);
  check(occupantAt(*c, 4, 4) == 1, "a 2x2 airport covers its far corner");
  check(occupantAt(*c, 5, 3) == -1, "but not beyond it");
  check(occupantAt(*c, kCampfireX, kCampfireY) == 0, "the campfire is where it was put");
}

void testFitsRules() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  check(!fits(*c, Type::Hut, 2, kMapH - 1), "no hut on water");
  check(!fits(*c, Type::Harbor, 2, 2), "no harbor inland");
  check(fits(*c, Type::Harbor, 2, kMapH - 4), "a harbor on the coast");
  check(fits(*c, Type::ShippingBoat, 2, kMapH - 2), "a boat on water");
  check(!fits(*c, Type::Hut, kCampfireX, kCampfireY), "not on the campfire");
  check(!fits(*c, Type::Airport, kCampfireX - 1, kCampfireY - 1), "an airport may not straddle the campfire");
  check(!fits(*c, Type::Airport, kMapW - 1, 0), "nor hang off the map");
  check(!fits(*c, Type::Hut, -1, 0) && !fits(*c, Type::Hut, kMapW, 0), "nor anything off the map");
  check(fits(*c, Type::Campfire, kCampfireX, kCampfireY, 0), "a building may move onto its own tile");
}

void testClamp() {
  int16_t px = -5000, py = 9000;
  clampPan(kIso, 400, 300, px, py);
  int sx = 0, sy = 0;
  bool ok = true;
  // Every corner of the view still lands inside the map's bounding box.
  toScreen(kIso, px, py, 0, 0, sx, sy);
  ok = ok && sy <= 0;
  toScreen(kIso, px, py, kMapW - 1, kMapH - 1, sx, sy);
  ok = ok && sy + 2 * kIso.halfH >= 300;
  toScreen(kIso, px, py, 0, kMapH - 1, sx, sy);
  ok = ok && sx - kIso.halfW <= 0;
  toScreen(kIso, px, py, kMapW - 1, 0, sx, sy);
  ok = ok && sx + kIso.halfW >= 400;
  check(ok, "a pan far past the edges comes back to cover the view");
  int16_t qx = px, qy = py;
  clampPan(kIso, 400, 300, qx, qy);
  check(qx == px && qy == py, "a pan already inside is left alone");
}

void testTrackShape() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  add(*c, Type::Track, 3, 2);
  add(*c, Type::Track, 3, 3);
  add(*c, Type::Track, 3, 4);
  check(trackShape(*c, 3, 3) == 0b0101, "the middle of a north-south line joins north and south");
  add(*c, Type::TrainStation, 4, 4);
  check(trackShape(*c, 3, 4) == 0b0011, "the end by the station turns east to it");
  check(trackShape(*c, 9, 9) == 0, "a lone tile joins nothing");
}

void testFrontPaths() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  add(*c, Type::Hut, 3, 3);
  check(frontPaths(*c, 3, 3) == (kEast | kSouth), "a lone hut has a path along both front edges");
  add(*c, Type::Hut, 4, 3);
  check(frontPaths(*c, 3, 3) == kSouth, "no path where a building stands in front");
  add(*c, Type::Track, 3, 6);
  check(frontPaths(*c, 3, 6) == 0, "rails are not walked");
  check(frontPaths(*c, 5, 5) == 0, "an empty plot has no path");
  add(*c, Type::Hut, 2, kMapH - 5);
  check(frontPaths(*c, 2, kMapH - 5) == (kEast | kSouth), "a path may run onto the coast");
  add(*c, Type::Harbor, 6, kMapH - 4);
  check(frontPaths(*c, 6, kMapH - 4) == kEast, "but not into the water");
}

}  // namespace

int main() {
  testSiteRows();
  testRoundTrip();
  testOccupant2x2();
  testFitsRules();
  testClamp();
  testTrackShape();
  testFrontPaths();
  std::printf("%s  empire map: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
