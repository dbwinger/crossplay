// CAMP TO EMPIRE's events: at most one roll a day, never with the clock
// unset, never on the campfire or a rail, raiders kept away by barracks.

#include <cstdio>
#include <cstring>
#include <memory>

#include "../../src/apps_local/empire/EmpireEvents.h"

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

void add(City& c, const Type t, const int x, const int y) {
  c.b[c.count++] = Building{t, 0, static_cast<int16_t>(x), static_cast<int16_t>(y), 0, false};
}

std::unique_ptr<City> village(const int huts) {
  auto c = std::make_unique<City>();
  startCamp(*c);
  for (int i = 0; i < huts; ++i) add(*c, Type::Hut, i, 1);
  return c;
}

void heal(City& c) {
  for (int i = 0; i < c.count; ++i) c.b[i].damaged = false;
}

void testNoEventWithUnsetClock() {
  auto c = village(5);
  check(!rollEvent(*c, -1).happened && c->lastEventDay == -1, "an unset clock rolls nothing and stamps nothing");
}

void testNoRerollSameDay() {
  auto c = village(5);
  rollEvent(*c, 300);
  check(c->lastEventDay == 300, "the day is stamped hit or miss");
  add(*c, Type::Hut, 9, 1);
  bool again = false;
  for (int i = 0; i < 5; ++i) again = again || rollEvent(*c, 300).happened;
  check(!again, "the same day never rolls again, even after building");
  check(!rollEvent(*c, 299).happened, "nor an earlier day");
}

void testNeedsThree() {
  bool any = false;
  for (int day = 1; day < 200; ++day) {
    auto c = village(2);
    any = any || rollEvent(*c, day).happened;
  }
  check(!any, "two buildings besides the campfire are never hit");
}

void testRate() {
  auto c = village(5);
  int hits = 0;
  for (int day = 1; day <= 4000; ++day) {
    heal(*c);
    hits += rollEvent(*c, day).happened ? 1 : 0;
  }
  check(hits >= 850 && hits <= 1150, "about one day in four");

  auto b = village(5);
  add(*b, Type::Barracks, 8, 2);
  int guarded = 0;
  bool raided = false;
  for (int day = 1; day <= 4000; ++day) {
    heal(*b);
    const Event e = rollEvent(*b, day);
    guarded += e.happened ? 1 : 0;
    raided = raided || (e.happened && e.cause == Cause::Raid);
  }
  check(guarded >= 550 && guarded <= 800, "about one day in six with barracks");
  check(!raided, "and never raiders");
}

void testNeverCampfireOrTrack() {
  auto c = village(3);
  for (int i = 0; i < 6; ++i) add(*c, Type::Track, i, 5);
  bool ok = true;
  for (int day = 1; day <= 2000; ++day) {
    heal(*c);
    const Event e = rollEvent(*c, day);
    if (e.happened) ok = ok && c->b[e.index].type == Type::Hut && c->b[e.index].damaged;
  }
  check(ok, "only huts are ever hit, and the hit one is marked damaged");
}

void testBoatsOnlyByStorm() {
  auto c = village(3);
  for (int i = 0; i < 6; ++i) add(*c, Type::ShippingBoat, i, kMapH - 2);
  bool ok = true;
  bool boatHit = false;
  for (int day = 1; day <= 3000; ++day) {
    heal(*c);
    const Event e = rollEvent(*c, day);
    if (e.happened && c->b[e.index].type == Type::ShippingBoat) {
      boatHit = true;
      ok = ok && e.cause == Cause::Storm;
    }
  }
  check(boatHit && ok, "boats are hit, and only by storms");
}

void testAllDamagedNothingHappens() {
  auto c = village(4);
  for (int i = 1; i < c->count; ++i) c->b[i].damaged = true;
  bool any = false;
  for (int day = 1; day <= 200; ++day) any = any || rollEvent(*c, day).happened;
  check(!any, "nothing more to damage, nothing happens");
}

void testDeterministic() {
  auto a = village(6);
  auto b = village(6);
  bool same = true;
  for (int day = 1; day <= 500; ++day) {
    const Event x = rollEvent(*a, day);
    const Event y = rollEvent(*b, day);
    same = same && x.happened == y.happened && x.index == y.index && x.cause == y.cause;
  }
  check(same, "the same city rolls the same way on the same day");
}

}  // namespace

int main() {
  testNoEventWithUnsetClock();
  testNoRerollSameDay();
  testNeedsThree();
  testRate();
  testNeverCampfireOrTrack();
  testBoatsOnlyByStorm();
  testAllDamagedNothingHappens();
  testDeterministic();
  std::printf("%s  empire events: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
