#pragma once

// CAMP TO EMPIRE's rules: the buildings, what they cost and give, when they
// unlock, how houses fill and what blocks a build. Every number is the
// design's (docs/superpowers/specs/2026-12-08-camp-to-empire-design.md).
//
// Freestanding: host-tests/empire drives it.

#include <cstdint>

namespace empire {

enum class Type : uint8_t {
  Campfire,
  Hut,
  House,
  Farm,
  Market,
  Shop,
  Barracks,
  Restaurant,
  Library,
  Mine,
  BusDepot,
  Harbor,
  ShippingBoat,
  TrainStation,
  Track,
  University,
  Airport,
  Count
};
constexpr int kTypes = static_cast<int>(Type::Count);

enum class Level : uint8_t { Camp, Village, Town, City, Kingdom, Empire };
constexpr int kLevels = 6;

enum class Site : uint8_t { Land, Coast, Water };

struct Spec {
  Type type;
  const char* name;
  int32_t cost;
  int16_t pop;  // a House's is its first resident; see population()
  Level unlock;
  Type needs;  // Type::Count: nothing
  uint8_t needCount;
  uint8_t limit;  // 0: no limit
  Site site;
  uint8_t footprint;  // tiles a side
};

const Spec& spec(Type t);
const char* levelName(Level l);

// Every building is offered; NotOffered remains for a type a save names that
// this version does not know.
bool offered(Type t);

// The map. Water and coast run along the bottom edge (see EmpireMap.h).
constexpr int kMapW = 24;
constexpr int kMapH = 18;
constexpr int kMaxBuildings = kMapW * kMapH;
constexpr int kCampfireX = 11;
constexpr int kCampfireY = 7;

struct Building {
  Type type = Type::Hut;
  uint8_t kind = 0;  // which shop, restaurant or boat
  int16_t x = 0;
  int16_t y = 0;
  int32_t studyDaysAtBuild = 0;
  bool damaged = false;
};

struct City {
  Building b[kMaxBuildings];
  int count = 0;
  uint16_t shopDraws = 0;
  uint16_t restaurantDraws = 0;
  uint16_t boatDraws = 0;
  uint8_t shopsFound = 0;  // bit k: kind k has been built
  uint8_t restaurantsFound = 0;
  Level highest = Level::Camp;  // latched: losing people never re-locks a level
  int16_t panX = 0;
  int16_t panY = 0;
  int32_t lastEventDay = -1;
  uint8_t achievements = 0;
};

void startCamp(City& c);

// Damaged buildings included.
int count(const City& c, Type t);
int houseCapacity(const City& c);
// Damaged buildings house nobody.
int population(const City& c, int32_t studyDaysNow);
Level levelFor(int population);
// The population a level starts at.
int threshold(Level l);
// Latches c.highest and returns it.
Level unlocked(City& c, int population);

enum class Block : uint8_t { Ok, NotOffered, Locked, Needs, Limit, Money };
struct Verdict {
  Block why = Block::Ok;
  Level at = Level::Camp;  // Locked: the level that unlocks it
  Type need = Type::Count;  // Needs: what is missing
  uint8_t needCount = 0;
  int64_t short_ = 0;  // Money: how much more
};
Verdict canBuild(const City& c, Type t, int64_t balance, Level unlocked);

// Half the price, a quarter with a Mine standing (damaged or not).
int64_t repairCost(const City& c, Type t);

constexpr int kKinds = 8;
constexpr const char* kShopKinds[kKinds] = {"Bakery",   "Cheese shop", "Tailor",      "Blacksmith",
                                            "Bookshop", "Toy shop",    "Flower shop", "Butcher"};
constexpr const char* kRestaurantKinds[kKinds] = {"Cafe",         "Pancake house", "Creperie",         "Pizzeria",
                                                  "Fish & chips", "Noodle bar",    "Ice cream parlor", "Bistro"};
// A kind not yet in `foundMask` while any is missing, then any of the eight;
// the same inputs always draw the same kind, so backing out cannot reroll.
uint8_t drawKind(uint8_t foundMask, uint16_t draws);

enum Achievement : uint8_t { kFlashcards100 = 1, kStreak7 = 2, kEarned10k = 4, kFirstUniversity = 8 };
// Latches into c.achievements and returns it.
uint8_t achievements(City& c, int32_t flip, int32_t streakDays, int64_t earned);

}  // namespace empire
