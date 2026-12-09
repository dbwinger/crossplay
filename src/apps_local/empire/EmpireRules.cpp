#include "EmpireRules.h"

namespace empire {
namespace {

constexpr Type kNone = Type::Count;
constexpr Spec kSpecs[kTypes] = {
    {Type::Campfire, "Campfire", 0, 2, Level::Camp, kNone, 0, 1, Site::Land, 1},
    {Type::Hut, "Hut", 100, 2, Level::Camp, kNone, 0, 0, Site::Land, 1},
    {Type::House, "House", 600, 1, Level::Camp, Type::Hut, 2, 0, Site::Land, 1},
    {Type::Farm, "Farm", 600, 4, Level::Village, Type::House, 3, 0, Site::Land, 1},
    {Type::Market, "Market", 700, 6, Level::Village, Type::Farm, 1, 0, Site::Land, 1},
    {Type::Shop, "Shop", 400, 3, Level::Village, Type::Market, 1, 0, Site::Land, 1},
    {Type::Barracks, "Barracks", 1200, 6, Level::Village, kNone, 0, 1, Site::Land, 1},
    {Type::Restaurant, "Restaurant", 800, 5, Level::Town, Type::Farm, 1, 0, Site::Land, 1},
    {Type::Library, "Library", 1000, 10, Level::Town, kNone, 0, 1, Site::Land, 1},
    {Type::Mine, "Mine", 1500, 8, Level::Town, kNone, 0, 1, Site::Land, 1},
    {Type::BusDepot, "Bus depot", 1500, 0, Level::Town, kNone, 0, 1, Site::Land, 1},
    {Type::Harbor, "Harbor", 2500, 15, Level::City, kNone, 0, 1, Site::Coast, 1},
    {Type::ShippingBoat, "Shipping boat", 800, 4, Level::City, Type::Harbor, 1, 8, Site::Water, 1},
    {Type::TrainStation, "Train station", 4000, 0, Level::City, Type::BusDepot, 1, 1, Site::Land, 1},
    {Type::Track, "Train track", 25, 0, Level::City, Type::TrainStation, 1, 0, Site::Land, 1},
    {Type::University, "University", 10000, 300, Level::City, Type::Library, 1, 1, Site::Land, 1},
    {Type::Airport, "Airport", 25000, 100, Level::Kingdom, Type::TrainStation, 1, 1, Site::Land, 2},
};

constexpr int kThresholds[kLevels] = {0, 15, 50, 120, 400, 1000};
constexpr const char* kLevelNames[kLevels] = {"Camp", "Village", "Town", "City", "Kingdom", "Empire"};

uint32_t mix(uint32_t x) {
  x += 0x9E3779B9u;
  x = (x ^ (x >> 16)) * 0x85EBCA6Bu;
  x = (x ^ (x >> 13)) * 0xC2B2AE35u;
  return x ^ (x >> 16);
}

}  // namespace

const Spec& spec(const Type t) { return kSpecs[static_cast<int>(t) < kTypes ? static_cast<int>(t) : 0]; }

const char* levelName(const Level l) { return kLevelNames[static_cast<int>(l)]; }

bool offered(const Type t) { return t != Type::Count; }

void startCamp(City& c) {
  c = City{};
  c.b[0] = Building{Type::Campfire, 0, kCampfireX, kCampfireY, 0, false};
  c.count = 1;
}

int count(const City& c, const Type t) {
  int n = 0;
  for (int i = 0; i < c.count; ++i) n += c.b[i].type == t ? 1 : 0;
  return n;
}

int houseCapacity(const City& c) {
  if (count(c, Type::TrainStation) > 0) return 20;
  if (count(c, Type::BusDepot) > 0) return 16;
  return 12;
}

int population(const City& c, const int32_t studyDaysNow) {
  const int capacity = houseCapacity(c);
  int total = 0;
  for (int i = 0; i < c.count; ++i) {
    const Building& b = c.b[i];
    if (b.damaged) continue;
    if (b.type == Type::House) {
      const int32_t grown = studyDaysNow > b.studyDaysAtBuild ? studyDaysNow - b.studyDaysAtBuild : 0;
      const int32_t residents = 1 + grown;
      total += residents < capacity ? residents : capacity;
    } else {
      total += spec(b.type).pop;
    }
  }
  return total;
}

Level levelFor(const int population) {
  int level = 0;
  for (int i = 0; i < kLevels; ++i) {
    if (population >= kThresholds[i]) level = i;
  }
  return static_cast<Level>(level);
}

int threshold(const Level l) { return kThresholds[static_cast<int>(l)]; }

Level unlocked(City& c, const int population) {
  const Level now = levelFor(population);
  if (now > c.highest) c.highest = now;
  return c.highest;
}

Verdict canBuild(const City& c, const Type t, const int64_t balance, const Level unlockedLevel) {
  Verdict v;
  if (!offered(t)) {
    v.why = Block::NotOffered;
    return v;
  }
  const Spec& s = spec(t);
  if (s.limit != 0 && count(c, t) >= s.limit) {
    v.why = Block::Limit;
    return v;
  }
  if (s.unlock > unlockedLevel) {
    v.why = Block::Locked;
    v.at = s.unlock;
    return v;
  }
  if (s.needs != Type::Count && count(c, s.needs) < s.needCount) {
    v.why = Block::Needs;
    v.need = s.needs;
    v.needCount = s.needCount;
    return v;
  }
  if (balance < s.cost) {
    v.why = Block::Money;
    v.short_ = s.cost - balance;
  }
  return v;
}

int64_t repairCost(const City& c, const Type t) {
  const int64_t cost = spec(t).cost;
  return count(c, Type::Mine) > 0 ? cost / 4 : cost / 2;
}

uint8_t drawKind(const uint8_t foundMask, const uint16_t draws) {
  const uint32_t h = mix(draws);
  int missing = 0;
  for (int k = 0; k < kKinds; ++k) missing += (foundMask & (1u << k)) ? 0 : 1;
  if (missing == 0) return static_cast<uint8_t>(h % kKinds);
  int pick = static_cast<int>(h % static_cast<uint32_t>(missing));
  for (int k = 0; k < kKinds; ++k) {
    if (foundMask & (1u << k)) continue;
    if (pick-- == 0) return static_cast<uint8_t>(k);
  }
  return 0;
}

uint8_t achievements(City& c, const int32_t flip, const int32_t streakDays, const int64_t earned) {
  if (flip >= 100) c.achievements |= kFlashcards100;
  if (streakDays >= 7) c.achievements |= kStreak7;
  if (earned >= 10000) c.achievements |= kEarned10k;
  if (count(c, Type::University) > 0) c.achievements |= kFirstUniversity;
  return c.achievements;
}

}  // namespace empire
