#pragma once

// /.crosspoint/empire.sav, as text: an `EMPIRE <version>` header, then
//
//   L <highest level>
//   P <panX> <panY>
//   E <last event day>
//   D <shopDraws> <restaurantDraws> <boatDraws> <shopsFound> <restaurantsFound>
//   A <achievements>
//   B <type> <kind> <x> <y> <studyDaysAtBuild> <damaged>      one per building
//
// It fails open. A line that is malformed, out of range, on the wrong site,
// overlapping an earlier building, or not ended by a newline (a torn write) is
// dropped; every other line still loads, and a missing campfire is put back.
//
// Freestanding: host-tests/empire drives it.

#include <cstddef>
#include <cstdint>

#include "EmpireRules.h"

namespace empirestore {

constexpr const char* kPath = "/.crosspoint/empire.sav";
constexpr int kVersion = 1;
constexpr size_t kMaxFileBytes = 24 * 1024;

// False, with `out` a fresh camp, on a bad header. `version` is the file's:
// a newer one is played but must not be written back.
bool parse(const char* text, size_t len, empire::City& out, int& version);

// Bytes written to `buf`, or 0 when `cap` cannot hold all of it.
size_t write(const empire::City& c, char* buf, size_t cap);

// What a city found on the card allows. Only a city that will be saved may
// take Money: Newer is played as it is, Unreadable (the card would not give
// its bytes) is not shown as a camp to be built into.
enum class Load : uint8_t {
  Fresh,       // no save: a new camp
  Loaded,
  Newer,       // written by a newer version: read, never written
  NotASave,    // no EMPIRE header: set aside as .bad, a new camp
  Unreadable,  // there, but no bytes came back
};
Load classify(bool exists, size_t bytesRead, bool parsed, int version);
bool canChange(Load load);

}  // namespace empirestore
