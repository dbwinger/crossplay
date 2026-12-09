// /.crosspoint/empire.sav: a city written and read back, and what a torn,
// hand-edited or newer file does. It fails open: a bad line costs that
// building, never the city, and the campfire always comes back.

#include <cstdio>
#include <cstring>
#include <memory>

#include "../../src/apps_local/empire/EmpireStore.h"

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

bool sameCity(const City& a, const City& b) {
  if (a.count != b.count || a.shopDraws != b.shopDraws || a.restaurantDraws != b.restaurantDraws ||
      a.boatDraws != b.boatDraws || a.shopsFound != b.shopsFound || a.restaurantsFound != b.restaurantsFound ||
      a.highest != b.highest || a.panX != b.panX || a.panY != b.panY || a.lastEventDay != b.lastEventDay ||
      a.achievements != b.achievements) {
    return false;
  }
  for (int i = 0; i < a.count; ++i) {
    const Building& x = a.b[i];
    const Building& y = b.b[i];
    if (x.type != y.type || x.kind != y.kind || x.x != y.x || x.y != y.y || x.studyDaysAtBuild != y.studyDaysAtBuild ||
        x.damaged != y.damaged) {
      return false;
    }
  }
  return true;
}

std::unique_ptr<City> busyCity() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  const Type kinds[] = {Type::Hut, Type::House, Type::Shop, Type::Restaurant, Type::Farm, Type::Track};
  for (int i = 0; i < 30; ++i) {
    Building& b = c->b[c->count++];
    b.type = kinds[i % 6];
    b.kind = static_cast<uint8_t>(i % 8);
    b.x = static_cast<int16_t>(i % 10);
    b.y = static_cast<int16_t>(i / 10);
    b.studyDaysAtBuild = i * 3;
    b.damaged = i == 7;
  }
  c->shopDraws = 4;
  c->restaurantDraws = 2;
  c->boatDraws = 1;
  c->shopsFound = 0x0F;
  c->restaurantsFound = 0x03;
  c->highest = Level::Town;
  c->panX = -120;
  c->panY = 64;
  c->lastEventDay = 20795;
  c->achievements = kStreak7;
  return c;
}

void testRoundTrip() {
  auto c = busyCity();
  static char buf[empirestore::kMaxFileBytes];
  const size_t n = empirestore::write(*c, buf, sizeof(buf));
  check(n > 0, "a busy city writes");
  auto back = std::make_unique<City>();
  int version = 0;
  check(empirestore::parse(buf, n, *back, version) && version == empirestore::kVersion, "and reads back");
  check(sameCity(*c, *back), "unchanged");
}

void testBadLinesDroppedCampfireRestored() {
  const char* text =
      "EMPIRE 1\n"
      "B 1 0 2 2 0 0\n"     // a hut
      "B 99 0 3 3 0 0\n"    // no such type
      "B 1 0 400 3 0 0\n"   // off the map
      "B 1 0 2 2 5 0\n"     // on top of the first hut
      "B 1 0 4 4 0 0\n"     // another hut
      "junk\n";
  auto c = std::make_unique<City>();
  int version = 0;
  check(empirestore::parse(text, std::strlen(text), *c, version), "a damaged file still loads");
  check(count(*c, Type::Hut) == 2, "only the two good huts");
  check(count(*c, Type::Campfire) == 1, "and the campfire comes back");
}

void testCampfireNotDoubled() {
  const char* text = "EMPIRE 1\nB 0 0 11 7 0 0\nB 1 0 2 2 0 0\n";
  auto c = std::make_unique<City>();
  int version = 0;
  empirestore::parse(text, std::strlen(text), *c, version);
  check(count(*c, Type::Campfire) == 1 && c->count == 2, "a saved campfire is not doubled");
}

void testNewerVersionLoads() {
  const char* text = "EMPIRE 2\nB 1 0 2 2 0 0\n";
  auto c = std::make_unique<City>();
  int version = 0;
  check(empirestore::parse(text, std::strlen(text), *c, version) && version == 2, "a newer save loads");
  check(count(*c, Type::Hut) == 1, "with what this version understands");
}

void testBadHeaderStartsCamp() {
  auto c = std::make_unique<City>();
  int version = 0;
  check(!empirestore::parse("HELLO\n", 6, *c, version), "a foreign file is refused");
  check(c->count == 1 && c->b[0].type == Type::Campfire, "and the camp starts fresh");
}

void testTornLastLine() {
  const char* text = "EMPIRE 1\nB 1 0 2 2 0 0\nB 1 0 4 4 0";
  auto c = std::make_unique<City>();
  int version = 0;
  empirestore::parse(text, std::strlen(text), *c, version);
  check(count(*c, Type::Hut) == 1, "a torn last line costs only that building");
}

void testFullMapFits() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  c->count = 0;
  for (int y = 0; y < kMapH; ++y) {
    for (int x = 0; x < kMapW; ++x) {
      Building& b = c->b[c->count++];
      b.type = Type::House;
      b.kind = 7;
      b.x = static_cast<int16_t>(x);
      b.y = static_cast<int16_t>(y);
      b.studyDaysAtBuild = 99999;
      b.damaged = true;
    }
  }
  static char buf[empirestore::kMaxFileBytes];
  check(empirestore::write(*c, buf, sizeof(buf)) > 0, "a city on every tile fits the file cap");
}

// What the game may do with the city it found on the card. Money must never be
// spent on a city that will not be saved.
void testWhatTheCardAllows() {
  using empirestore::Load;
  check(empirestore::classify(false, 0, false, 0) == Load::Fresh, "no save: a fresh camp");
  check(empirestore::classify(true, 900, true, 1) == Load::Loaded, "a good save: loaded");
  check(empirestore::classify(true, 900, true, 2) == Load::Newer, "a newer version's save: played, not changed");
  check(empirestore::classify(true, 900, false, 1) == Load::NotASave, "not a save: set aside, a fresh camp");
  check(empirestore::classify(true, 0, false, 0) == Load::Unreadable, "the card would not read: change nothing");
  check(empirestore::canChange(Load::Fresh) && empirestore::canChange(Load::Loaded) &&
            empirestore::canChange(Load::NotASave),
        "a city that will be saved can be built on");
  check(!empirestore::canChange(Load::Newer) && !empirestore::canChange(Load::Unreadable),
        "one that will not be saved cannot take Money");
}

}  // namespace

int main() {
  testRoundTrip();
  testBadLinesDroppedCampfireRestored();
  testCampfireNotDoubled();
  testNewerVersionLoads();
  testBadHeaderStartsCamp();
  testTornLastLine();
  testFullMapFits();
  testWhatTheCardAllows();
  std::printf("%s  empire store: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
