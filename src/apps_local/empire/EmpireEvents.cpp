#include "EmpireEvents.h"

namespace empire {
namespace {

constexpr int kMinTargets = 3;

uint64_t splitmix(uint64_t& state) {
  uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

bool everHit(const Type t) { return t != Type::Campfire && t != Type::Track; }

bool hitBy(const Building& b, const Cause cause) {
  if (b.damaged || !everHit(b.type)) return false;
  return b.type != Type::ShippingBoat || cause == Cause::Storm;
}

// Tile order, top row first, so the pick does not depend on build order.
bool before(const Building& a, const Building& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; }

}  // namespace

Event rollEvent(City& c, const int32_t today) {
  Event e;
  if (today < 0 || today <= c.lastEventDay) return e;
  c.lastEventDay = today;

  int targets = 0;
  for (int i = 0; i < c.count; ++i) targets += everHit(c.b[i].type) ? 1 : 0;
  if (targets < kMinTargets) return e;

  uint64_t state = static_cast<uint64_t>(today);
  const uint64_t chance = splitmix(state);
  const uint64_t causeRoll = splitmix(state);
  const uint64_t pickRoll = splitmix(state);
  const bool guarded = count(c, Type::Barracks) > 0;
  if (chance % (guarded ? 6 : 4) != 0) return e;
  e.cause = guarded ? static_cast<Cause>(1 + causeRoll % 2) : static_cast<Cause>(causeRoll % 3);

  int candidates = 0;
  for (int i = 0; i < c.count; ++i) candidates += hitBy(c.b[i], e.cause) ? 1 : 0;
  if (candidates == 0) return e;

  // The pick-th candidate in tile order: rank each by how many come before it.
  const int pick = static_cast<int>(pickRoll % static_cast<uint64_t>(candidates));
  for (int i = 0; i < c.count; ++i) {
    if (!hitBy(c.b[i], e.cause)) continue;
    int rank = 0;
    for (int j = 0; j < c.count; ++j) rank += (j != i && hitBy(c.b[j], e.cause) && before(c.b[j], c.b[i])) ? 1 : 0;
    if (rank == pick) {
      c.b[i].damaged = true;
      e.happened = true;
      e.index = i;
      return e;
    }
  }
  return e;
}

}  // namespace empire
