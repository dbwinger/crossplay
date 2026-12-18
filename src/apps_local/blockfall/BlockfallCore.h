#pragma once

// BLOCKFALL, the rules. Freestanding: no renderer, no Activity, no storage, no
// clock. The activity owns time and hands the rules one gravity step at a time,
// which is what lets host-tests/blockfall play whole games deterministically.
//
// A ten by twenty well and the seven four-cell pieces, turned inside their own
// box (two, three or four cells square) the way the standard falling-block
// rotation does, with a short list of nudges tried when a turn would overlap.
// Pieces come out of a shuffled bag of all seven, so no piece is ever more
// than twelve pieces away.

#include <cstdint>

namespace blockfall {

constexpr int kColumns = 10;
constexpr int kRows = 20;
constexpr int kKinds = 7;
constexpr int kCellsPerPiece = 4;
constexpr int kLinesPerLevel = 10;
constexpr int kMaxLevel = 15;

enum Kind : uint8_t { I = 0, O, T, S, Z, J, L };

// The hold slot before anything has been set aside.
constexpr uint8_t kNoPiece = 0xFF;

enum class Status : uint8_t { Playing, Over };

struct Piece {
  uint8_t kind = I;
  uint8_t rotation = 0;
  // The top-left of the piece's box. y may be negative while a piece is still
  // entering: rows above the well are open air.
  int8_t x = 0;
  int8_t y = 0;
};

struct Game {
  // 0 is empty, otherwise the kind that settled there plus one, so a finished
  // well can still be drawn piece by piece.
  uint8_t well[kRows][kColumns] = {};
  Piece current{};
  uint8_t next = I;
  uint8_t bag[kKinds] = {};
  uint8_t bagLeft = 0;
  uint32_t rng = 1;
  uint32_t score = 0;
  uint16_t lines = 0;
  uint8_t level = 1;
  // Rows the most recent lock cleared, 0 to 4, and the points they scored.
  uint8_t lastCleared = 0;
  uint32_t lastPoints = 0;
  // The piece set aside, kNoPiece until the first hold. A hold is spent until
  // the piece it brought in settles, so it cannot be swapped back and forth.
  uint8_t hold = kNoPiece;
  bool holdUsed = false;
  Status status = Status::Playing;
};

namespace detail {

constexpr int8_t kBaseX[kKinds][kCellsPerPiece] = {
    {0, 1, 2, 3},  // I
    {0, 1, 0, 1},  // O
    {1, 0, 1, 2},  // T
    {1, 2, 0, 1},  // S
    {0, 1, 1, 2},  // Z
    {0, 0, 1, 2},  // J
    {2, 0, 1, 2},  // L
};
constexpr int8_t kBaseY[kKinds][kCellsPerPiece] = {
    {1, 1, 1, 1},  // I
    {0, 0, 1, 1},  // O
    {0, 1, 1, 1},  // T
    {0, 0, 1, 1},  // S
    {0, 0, 1, 1},  // Z
    {0, 1, 1, 1},  // J
    {0, 1, 1, 1},  // L
};

// Tried in order when a turn overlaps: in place, a step either way, up one
// (off the floor or a stack), then two either way for the long piece.
constexpr int8_t kKickX[] = {0, -1, 1, 0, -2, 2};
constexpr int8_t kKickY[] = {0, 0, 0, -1, 0, 0};
constexpr int kKicks = static_cast<int>(sizeof(kKickX) / sizeof(kKickX[0]));

inline uint32_t nextRandom(uint32_t& state) {
  // xorshift32. Zero is its one fixed point, so start() never seeds with it.
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

inline void refillBag(Game& game) {
  for (int i = 0; i < kKinds; ++i) game.bag[i] = static_cast<uint8_t>(i);
  for (int i = kKinds - 1; i > 0; --i) {
    const int j = static_cast<int>(nextRandom(game.rng) % static_cast<uint32_t>(i + 1));
    const uint8_t swap = game.bag[i];
    game.bag[i] = game.bag[j];
    game.bag[j] = swap;
  }
  game.bagLeft = kKinds;
}

inline uint8_t drawFromBag(Game& game) {
  if (game.bagLeft == 0) refillBag(game);
  return game.bag[--game.bagLeft];
}

}  // namespace detail

// The side of the square a kind turns inside.
constexpr int boxSize(const uint8_t kind) { return kind == I ? 4 : (kind == O ? 2 : 3); }

// The four cells of `kind` at `rotation`, relative to the box's top-left.
// Each quarter turn clockwise maps (x, y) to (size - 1 - y, x).
inline void cellsOf(const uint8_t kind, const uint8_t rotation, int xs[kCellsPerPiece], int ys[kCellsPerPiece]) {
  const int size = boxSize(kind);
  for (int i = 0; i < kCellsPerPiece; ++i) {
    int x = detail::kBaseX[kind][i];
    int y = detail::kBaseY[kind][i];
    for (int turn = 0; turn < (rotation & 3); ++turn) {
      const int turned = size - 1 - y;
      y = x;
      x = turned;
    }
    xs[i] = x;
    ys[i] = y;
  }
}

// Whether `piece` sits inside the walls and floor without overlapping the
// stack. Rows above the well are allowed.
inline bool fits(const Game& game, const Piece& piece) {
  int xs[kCellsPerPiece];
  int ys[kCellsPerPiece];
  cellsOf(piece.kind, piece.rotation, xs, ys);
  for (int i = 0; i < kCellsPerPiece; ++i) {
    const int x = piece.x + xs[i];
    const int y = piece.y + ys[i];
    if (x < 0 || x >= kColumns || y >= kRows) return false;
    if (y >= 0 && game.well[y][x] != 0) return false;
  }
  return true;
}

// Where a kind enters: centred, its top filled row on the well's top row.
inline Piece spawnPiece(const uint8_t kind) {
  Piece piece;
  piece.kind = kind;
  piece.rotation = 0;
  piece.x = static_cast<int8_t>((kColumns - boxSize(kind)) / 2);
  piece.y = static_cast<int8_t>(kind == I ? -1 : 0);
  return piece;
}

// Milliseconds between gravity steps. Level one is a second; each level takes
// 70ms off, and it stops at 400ms because a fast e-ink refresh is about 300ms
// and a step the panel cannot show is a step the player never saw.
constexpr uint32_t gravityMs(const int level) {
  const int ms = 1000 - (level - 1) * 70;
  return static_cast<uint32_t>(ms < 400 ? 400 : ms);
}

// Points for clearing `rows` at once, before the level multiplier.
constexpr uint32_t clearPoints(const int rows) {
  return rows == 1 ? 100u : rows == 2 ? 300u : rows == 3 ? 500u : rows == 4 ? 800u : 0u;
}

inline bool over(const Game& game) { return game.status == Status::Over; }

// The row the current piece would settle at if dropped now.
inline int ghostY(const Game& game) {
  Piece probe = game.current;
  while (true) {
    Piece lower = probe;
    lower.y = static_cast<int8_t>(lower.y + 1);
    if (!fits(game, lower)) return probe.y;
    probe = lower;
  }
}

inline void start(Game& game, const uint32_t seed) {
  game = Game{};
  game.rng = seed == 0 ? 0x9E3779B9u : seed;
  game.current = spawnPiece(detail::drawFromBag(game));
  game.next = detail::drawFromBag(game);
}

namespace detail {

inline int clearFullRows(Game& game) {
  int cleared = 0;
  for (int row = kRows - 1; row >= 0; --row) {
    bool full = true;
    for (int column = 0; column < kColumns && full; ++column) full = game.well[row][column] != 0;
    if (!full) continue;
    for (int above = row; above > 0; --above) {
      for (int column = 0; column < kColumns; ++column) game.well[above][column] = game.well[above - 1][column];
    }
    for (int column = 0; column < kColumns; ++column) game.well[0][column] = 0;
    ++cleared;
    ++row;  // the row that fell into this one has not been checked yet
  }
  return cleared;
}

// Settles the current piece, scores what it cleared, and brings in the next.
// The game ends when a piece settles with any part above the well, or when the
// next piece has no room to enter.
inline void lock(Game& game) {
  int xs[kCellsPerPiece];
  int ys[kCellsPerPiece];
  cellsOf(game.current.kind, game.current.rotation, xs, ys);
  bool above = false;
  for (int i = 0; i < kCellsPerPiece; ++i) {
    const int x = game.current.x + xs[i];
    const int y = game.current.y + ys[i];
    if (y < 0) {
      above = true;
      continue;
    }
    game.well[y][x] = static_cast<uint8_t>(game.current.kind + 1);
  }

  const int cleared = clearFullRows(game);
  game.lastCleared = static_cast<uint8_t>(cleared);
  game.lastPoints = clearPoints(cleared) * game.level;
  game.score += game.lastPoints;
  game.lines = static_cast<uint16_t>(game.lines + cleared);
  const int level = 1 + game.lines / kLinesPerLevel;
  game.level = static_cast<uint8_t>(level > kMaxLevel ? kMaxLevel : level);

  if (above) {
    game.status = Status::Over;
    return;
  }
  game.current = spawnPiece(game.next);
  game.next = drawFromBag(game);
  game.holdUsed = false;
  if (!fits(game, game.current)) game.status = Status::Over;
}

}  // namespace detail

// Sideways by `dx` columns. False when the wall or the stack is in the way.
inline bool shift(Game& game, const int dx) {
  if (over(game)) return false;
  Piece moved = game.current;
  moved.x = static_cast<int8_t>(moved.x + dx);
  if (!fits(game, moved)) return false;
  game.current = moved;
  return true;
}

// A quarter turn, clockwise for +1 and anticlockwise for -1, nudged if the
// turn would overlap. False when no nudge makes room.
inline bool rotate(Game& game, const int direction) {
  if (over(game)) return false;
  Piece turned = game.current;
  turned.rotation = static_cast<uint8_t>((turned.rotation + (direction < 0 ? 3 : 1)) & 3);
  for (int kick = 0; kick < detail::kKicks; ++kick) {
    Piece tried = turned;
    tried.x = static_cast<int8_t>(tried.x + detail::kKickX[kick]);
    tried.y = static_cast<int8_t>(tried.y + detail::kKickY[kick]);
    if (fits(game, tried)) {
      game.current = tried;
      return true;
    }
  }
  return false;
}

// One row down: gravity when `soft` is false, the player pushing it when true
// (a point a row). A piece that cannot fall settles. Returns true when the
// piece moved, false when it settled.
inline bool step(Game& game, const bool soft) {
  if (over(game)) return false;
  Piece lower = game.current;
  lower.y = static_cast<int8_t>(lower.y + 1);
  if (fits(game, lower)) {
    game.current = lower;
    if (soft) game.score += 1;
    return true;
  }
  detail::lock(game);
  return false;
}

// Sets the falling piece aside: the held one comes back in at the top, or the
// next piece if nothing was held yet. False once spent for this piece.
inline bool holdPiece(Game& game) {
  if (over(game) || game.holdUsed) return false;
  const uint8_t setAside = game.current.kind;
  if (game.hold == kNoPiece) {
    game.current = spawnPiece(game.next);
    game.next = detail::drawFromBag(game);
  } else {
    game.current = spawnPiece(game.hold);
  }
  game.hold = setAside;
  game.holdUsed = true;
  if (!fits(game, game.current)) game.status = Status::Over;
  return true;
}

// Straight to the floor and settle, two points a row. Returns the rows fallen.
inline int hardDrop(Game& game) {
  if (over(game)) return 0;
  const int landing = ghostY(game);
  const int fallen = landing - game.current.y;
  game.current.y = static_cast<int8_t>(landing);
  game.score += static_cast<uint32_t>(fallen) * 2u;
  detail::lock(game);
  return fallen;
}

}  // namespace blockfall
