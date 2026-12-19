#pragma once

// PAIRS' rules: a face-down grid of emoji cards, two turned at a time, a match
// stays up. Freestanding C++17 with no device headers, so host-tests/pairs can
// run it as it is.
//
// A miss stays face up until the next tap rather than on a timer: a panel that
// takes most of a second to repaint has no good moment to hide them, and the
// player decides when they have looked long enough.

#include <cstdint>

namespace pairs {

constexpr int kColumns = 4;
constexpr int kRows = 5;
constexpr int kCards = kColumns * kRows;
constexpr int kPairs = kCards / 2;
constexpr int8_t kNone = -1;

enum class Side : uint8_t { Down, Up, Matched };

struct Game {
  uint8_t face[kCards] = {};
  Side side[kCards] = {};
  int8_t first = kNone;
  int8_t second = kNone;
  uint16_t moves = 0;
  uint8_t found = 0;
};

enum class Flip : uint8_t {
  Ignored,  // a matched or already-open card, or no card at all
  First,    // the first card of a move is up
  Match,    // the second card matched the first; both stay up
  Miss,     // the second card did not match; both show until the next tap
  Hid,      // the tap only turned a shown miss back down
};

inline uint32_t nextRandom(uint32_t& state) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

// Picks kPairs different faces out of `poolSize`, lays each down twice and
// shuffles. `poolSize` must be at least kPairs.
inline void deal(Game& game, uint32_t seed, const int poolSize) {
  game = Game{};
  uint32_t state = seed != 0 ? seed : 0x9E3779B9u;
  uint8_t pool[256];
  const int size = poolSize > 256 ? 256 : poolSize;
  for (int i = 0; i < size; ++i) pool[i] = static_cast<uint8_t>(i);
  for (int i = 0; i < kPairs && i < size; ++i) {
    const int j = i + static_cast<int>(nextRandom(state) % static_cast<uint32_t>(size - i));
    const uint8_t picked = pool[j];
    pool[j] = pool[i];
    pool[i] = picked;
    game.face[2 * i] = picked;
    game.face[2 * i + 1] = picked;
  }
  for (int i = kCards - 1; i > 0; --i) {
    const int j = static_cast<int>(nextRandom(state) % static_cast<uint32_t>(i + 1));
    const uint8_t swap = game.face[i];
    game.face[i] = game.face[j];
    game.face[j] = swap;
  }
}

inline bool won(const Game& game) { return game.found == kPairs; }

inline bool missShowing(const Game& game) { return game.second != kNone; }

inline Flip flip(Game& game, const int index) {
  bool hid = false;
  if (missShowing(game)) {
    game.side[game.first] = Side::Down;
    game.side[game.second] = Side::Down;
    game.first = kNone;
    game.second = kNone;
    hid = true;
  }
  if (index < 0 || index >= kCards || game.side[index] != Side::Down || won(game)) {
    return hid ? Flip::Hid : Flip::Ignored;
  }

  game.side[index] = Side::Up;
  if (game.first == kNone) {
    game.first = static_cast<int8_t>(index);
    return Flip::First;
  }

  ++game.moves;
  if (game.face[index] == game.face[game.first]) {
    game.side[index] = Side::Matched;
    game.side[game.first] = Side::Matched;
    game.first = kNone;
    ++game.found;
    return Flip::Match;
  }
  game.second = static_cast<int8_t>(index);
  return Flip::Miss;
}

}  // namespace pairs
