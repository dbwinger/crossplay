#pragma once

// CAMP TO EMPIRE's daily events: when the game opens on a new day, one roll
// that may damage one building. Seeded by the day, and the day is stamped
// before anything else, so reopening or building first cannot reroll it.
//
// Freestanding: host-tests/empire drives it.

#include <cstdint>

#include "EmpireRules.h"

namespace empire {

enum class Cause : uint8_t { Raid, Fire, Storm };

struct Event {
  bool happened = false;
  Cause cause = Cause::Fire;
  int index = -1;  // into c.b
};

// Marks the building damaged and stamps c.lastEventDay. `today` < 0 (clock
// unset) rolls nothing and stamps nothing.
Event rollEvent(City& c, int32_t today);

}  // namespace empire
