// CAMP TO EMPIRE's rules: what each building costs and gives, when it unlocks,
// how houses fill, and what blocks a build. The numbers are the design's
// (docs/superpowers/specs/2026-12-08-camp-to-empire-design.md).

#include <cstdio>
#include <memory>

#include "../../src/apps_local/empire/EmpireRules.h"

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

std::unique_ptr<City> camp() {
  auto c = std::make_unique<City>();
  startCamp(*c);
  return c;
}

void add(City& c, const Type t, const int x, const int y, const int32_t studyDays = 0, const bool damaged = false) {
  c.b[c.count++] = Building{t, 0, static_cast<int16_t>(x), static_cast<int16_t>(y), studyDays, damaged};
}

void testStartCamp() {
  auto c = camp();
  check(c->count == 1 && c->b[0].type == Type::Campfire, "a camp is one campfire");
  check(c->b[0].x == kCampfireX && c->b[0].y == kCampfireY, "on its fixed plot");
  check(population(*c, 0) == 2, "of two people");
  check(levelFor(2) == Level::Camp, "which is a Camp");
}

void testHouseFills() {
  auto c = camp();
  add(*c, Type::House, 1, 1, 10);
  check(population(*c, 10) == 2 + 1, "a new house holds one");
  check(population(*c, 15) == 2 + 6, "and one more per study day");
  check(population(*c, 40) == 2 + 12, "up to twelve");
  check(houseCapacity(*c) == 12, "capacity 12");
  add(*c, Type::BusDepot, 2, 1);
  check(houseCapacity(*c) == 16 && population(*c, 40) == 2 + 16, "a bus depot makes it 16");
  add(*c, Type::TrainStation, 3, 1);
  check(houseCapacity(*c) == 20 && population(*c, 40) == 2 + 20, "a train station makes it 20");
}

void testDamagedCountsZeroButMeetsNeeds() {
  auto c = camp();
  add(*c, Type::Hut, 1, 1);
  add(*c, Type::Hut, 2, 1, 0, true);
  check(population(*c, 0) == 2 + 2, "a damaged hut houses nobody");
  check(count(*c, Type::Hut) == 2, "but still counts as a hut");
  check(canBuild(*c, Type::House, 10000, Level::Camp).why == Block::Ok, "so two huts unlock a house");
}

void testLevels() {
  check(levelFor(14) == Level::Camp, "14 is a camp");
  check(levelFor(15) == Level::Village, "15 a village");
  check(levelFor(50) == Level::Town, "50 a town");
  check(levelFor(120) == Level::City, "120 a city");
  check(levelFor(400) == Level::Kingdom, "400 a kingdom");
  check(levelFor(1000) == Level::Empire, "1000 an empire");
  check(threshold(Level::Village) == 15 && threshold(Level::Empire) == 1000, "each level's threshold");
  auto c = camp();
  check(unlocked(*c, 60) == Level::Town, "reaching a town unlocks it");
  check(unlocked(*c, 10) == Level::Town && c->highest == Level::Town, "and losing people never re-locks it");
}

void testVerdicts() {
  auto c = camp();
  Verdict v = canBuild(*c, Type::Shop, 10000, Level::Village);
  check(v.why == Block::Needs && v.need == Type::Market && v.needCount == 1, "a shop needs a market");
  v = canBuild(*c, Type::Barracks, 10000, Level::Camp);
  check(v.why == Block::Locked && v.at == Level::Village, "barracks unlock at Village");
  add(*c, Type::Library, 4, 4);
  check(canBuild(*c, Type::Library, 10000, Level::Town).why == Block::Limit, "one library only");
  v = canBuild(*c, Type::Hut, 40, Level::Camp);
  check(v.why == Block::Money && v.short_ == 60, "a hut with $40 is $60 short");
  check(canBuild(*c, Type::Hut, 100, Level::Camp).why == Block::Ok, "exactly enough is enough");
  check(canBuild(*camp(), Type::University, 100000, Level::City).why == Block::Needs, "a university needs the library");
  check(canBuild(*c, Type::Campfire, 100000, Level::Empire).why == Block::Limit, "a second campfire never");
  check(canBuild(*c, Type::House, 10000, Level::Camp).why == Block::Needs, "a house needs two huts");
}

void testStage2Offered() {
  auto c = camp();
  for (int t = 0; t < kTypes; ++t) check(offered(static_cast<Type>(t)), "every building is offered");
  Verdict v = canBuild(*c, Type::Airport, 100000, Level::City);
  check(v.why == Block::Locked && v.at == Level::Kingdom, "the airport unlocks at Kingdom");
  v = canBuild(*c, Type::Airport, 100000, Level::Kingdom);
  check(v.why == Block::Needs && v.need == Type::TrainStation, "and needs a train station");
  check(canBuild(*c, Type::ShippingBoat, 100000, Level::City).why == Block::Needs, "a boat needs a harbor");
}

void testCosts() {
  check(spec(Type::Hut).cost == 100 && spec(Type::House).cost == 600 && spec(Type::Farm).cost == 600,
        "hut 100, house 600, farm 600");
  check(spec(Type::Market).cost == 700 && spec(Type::Shop).cost == 400 && spec(Type::Barracks).cost == 1200,
        "market 700, shop 400, barracks 1200");
  check(spec(Type::Restaurant).cost == 800 && spec(Type::Library).cost == 1000 && spec(Type::Mine).cost == 1500,
        "restaurant 800, library 1000, mine 1500");
  check(spec(Type::BusDepot).cost == 1500 && spec(Type::Harbor).cost == 2500 && spec(Type::ShippingBoat).cost == 800,
        "bus depot 1500, harbor 2500, boat 800");
  check(spec(Type::TrainStation).cost == 4000 && spec(Type::Track).cost == 25 &&
            spec(Type::University).cost == 10000 && spec(Type::Airport).cost == 25000,
        "station 4000, track 25, university 10000, airport 25000");
  check(spec(Type::Airport).footprint == 2 && spec(Type::Harbor).site == Site::Coast &&
            spec(Type::ShippingBoat).site == Site::Water,
        "airport 2x2, harbor on the coast, boats on water");
}

void testRepairCosts() {
  auto c = camp();
  check(repairCost(*c, Type::House) == 300, "a house repairs for half");
  add(*c, Type::Mine, 5, 5, 0, true);
  check(repairCost(*c, Type::House) == 150, "a quarter with a mine, even a damaged one");
}

void testDrawKindFindsAllFirst() {
  uint8_t found = 0;
  bool distinct = true;
  for (uint16_t draw = 0; draw < 8; ++draw) {
    const uint8_t k = drawKind(found, draw);
    if (k > 7 || (found & (1u << k))) distinct = false;
    found = static_cast<uint8_t>(found | (1u << k));
  }
  check(distinct && found == 0xFF, "the first eight draws find all eight kinds");
  bool inRange = true;
  for (uint16_t draw = 8; draw < 40; ++draw) inRange = inRange && drawKind(0xFF, draw) < 8;
  check(inRange, "after that any kind may repeat");
  check(drawKind(0x0F, 3) == drawKind(0x0F, 3), "a draw is deterministic");
}

void testAchievementsLatch() {
  auto c = camp();
  check(achievements(*c, 0, 7, 0) == kStreak7, "a 7-day streak earns its badge");
  check(achievements(*c, 0, 0, 0) == kStreak7, "and keeps it when the streak breaks");
  check((achievements(*c, 100, 0, 10000) & (kFlashcards100 | kEarned10k)) == (kFlashcards100 | kEarned10k),
        "100 flashcards and $10,000 earned");
  add(*c, Type::University, 6, 6);
  check(achievements(*c, 0, 0, 0) & kFirstUniversity, "a university");
}

}  // namespace

int main() {
  testStartCamp();
  testHouseFills();
  testDamagedCountsZeroButMeetsNeeds();
  testLevels();
  testVerdicts();
  testStage2Offered();
  testCosts();
  testRepairCosts();
  testDrawKindFindsAllFirst();
  testAchievementsLatch();
  std::printf("%s  empire rules: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
