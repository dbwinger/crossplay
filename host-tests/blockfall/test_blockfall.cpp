// BLOCKFALL's rules, checked without a panel or a clock.

#include <cstdio>
#include <cstring>

#include "BlockfallCore.h"

using namespace blockfall;

static int checks = 0;
static int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

namespace {

int filledCells(const Game& game) {
  int count = 0;
  for (int row = 0; row < kRows; ++row) {
    for (int column = 0; column < kColumns; ++column) {
      if (game.well[row][column] != 0) ++count;
    }
  }
  return count;
}

void fillRow(Game& game, const int row, const int gapColumn) {
  for (int column = 0; column < kColumns; ++column) {
    game.well[row][column] = column == gapColumn ? 0 : static_cast<uint8_t>(O + 1);
  }
}

void testEveryRotationIsFourDistinctCellsInsideItsBox() {
  for (int kind = 0; kind < kKinds; ++kind) {
    for (int rotation = 0; rotation < 4; ++rotation) {
      int xs[kCellsPerPiece];
      int ys[kCellsPerPiece];
      cellsOf(static_cast<uint8_t>(kind), static_cast<uint8_t>(rotation), xs, ys);
      for (int i = 0; i < kCellsPerPiece; ++i) {
        CHECK(xs[i] >= 0 && xs[i] < boxSize(static_cast<uint8_t>(kind)));
        CHECK(ys[i] >= 0 && ys[i] < boxSize(static_cast<uint8_t>(kind)));
        for (int j = 0; j < i; ++j) CHECK(xs[i] != xs[j] || ys[i] != ys[j]);
      }
    }
  }
}

void testFourQuarterTurnsComeBackToTheStart() {
  for (int kind = 0; kind < kKinds; ++kind) {
    int x0[kCellsPerPiece];
    int y0[kCellsPerPiece];
    int x4[kCellsPerPiece];
    int y4[kCellsPerPiece];
    cellsOf(static_cast<uint8_t>(kind), 0, x0, y0);
    cellsOf(static_cast<uint8_t>(kind), 4, x4, y4);
    CHECK(std::memcmp(x0, x4, sizeof(x0)) == 0);
    CHECK(std::memcmp(y0, y4, sizeof(y0)) == 0);
  }
}

void testTheSquareDoesNotMoveWhenItTurns() {
  int x0[kCellsPerPiece];
  int y0[kCellsPerPiece];
  for (int rotation = 1; rotation < 4; ++rotation) {
    int xs[kCellsPerPiece];
    int ys[kCellsPerPiece];
    cellsOf(O, 0, x0, y0);
    cellsOf(O, static_cast<uint8_t>(rotation), xs, ys);
    int sumX0 = 0, sumY0 = 0, sumX = 0, sumY = 0;
    for (int i = 0; i < kCellsPerPiece; ++i) {
      sumX0 += x0[i];
      sumY0 += y0[i];
      sumX += xs[i];
      sumY += ys[i];
    }
    CHECK(sumX == sumX0 && sumY == sumY0);
  }
}

void testEveryKindEntersOnTheTopRowOfAnEmptyWell() {
  Game game;
  for (int kind = 0; kind < kKinds; ++kind) {
    const Piece piece = spawnPiece(static_cast<uint8_t>(kind));
    CHECK(fits(game, piece));
    int xs[kCellsPerPiece];
    int ys[kCellsPerPiece];
    cellsOf(piece.kind, piece.rotation, xs, ys);
    int top = 99;
    for (int i = 0; i < kCellsPerPiece; ++i) top = (piece.y + ys[i]) < top ? piece.y + ys[i] : top;
    CHECK(top == 0);
  }
}

void testEachBagDealsEveryKindOnce() {
  Game game;
  start(game, 12345);
  // start() has already dealt two: the current piece and the next one.
  int seen[kKinds] = {};
  ++seen[game.current.kind];
  ++seen[game.next];
  for (int i = 2; i < kKinds; ++i) ++seen[detail::drawFromBag(game)];
  for (int kind = 0; kind < kKinds; ++kind) CHECK(seen[kind] == 1);
}

void testTheSameSeedDealsTheSameGame() {
  Game a;
  Game b;
  start(a, 777);
  start(b, 777);
  for (int i = 0; i < 40; ++i) {
    CHECK(a.current.kind == b.current.kind);
    hardDrop(a);
    hardDrop(b);
  }
  CHECK(std::memcmp(a.well, b.well, sizeof(a.well)) == 0);
  CHECK(a.score == b.score);
}

void testWallsStopSidewaysMoves() {
  Game game;
  start(game, 1);
  int moves = 0;
  while (shift(game, -1)) ++moves;
  CHECK(moves <= kColumns);
  CHECK(!shift(game, -1));
  int xs[kCellsPerPiece];
  int ys[kCellsPerPiece];
  cellsOf(game.current.kind, game.current.rotation, xs, ys);
  int left = 99;
  for (int i = 0; i < kCellsPerPiece; ++i) left = (game.current.x + xs[i]) < left ? game.current.x + xs[i] : left;
  CHECK(left == 0);
}

void testATurnAgainstTheWallIsNudgedOffIt() {
  Game game;
  start(game, 1);
  game.current = spawnPiece(I);
  game.current.y = 5;
  CHECK(rotate(game, 1));  // vertical
  while (shift(game, 1)) {
  }
  // A vertical I hard against the right wall has no room to lie flat in place.
  CHECK(rotate(game, 1));
  CHECK(fits(game, game.current));
}

// The I stood up on its left-hand column and pushed into the right wall needs
// two columns of nudge to lie flat again; one is not enough.
void testTheLongPieceIsNudgedTwoColumnsWhenItMustBe() {
  Game game;
  start(game, 1);
  game.current = spawnPiece(I);
  game.current.y = 5;
  CHECK(rotate(game, -1));
  while (shift(game, 1)) {
  }
  CHECK(rotate(game, 1));
  CHECK(game.current.rotation == 0);
  CHECK(game.current.x == kColumns - 4);
}

void testAPieceThatSettlesAboveTheTopEndsTheGame() {
  Game game;
  start(game, 1);
  for (int row = 2; row < kRows; ++row) fillRow(game, row, 9);
  game.current = spawnPiece(I);
  game.current.rotation = 1;
  game.current.x = -2;
  game.current.y = -3;
  CHECK(fits(game, game.current));
  hardDrop(game);
  CHECK(over(game));
  CHECK(game.well[0][0] == I + 1);
  CHECK(game.well[1][0] == I + 1);
}

void testAHardDropLandsOnTheFloorAndScoresTwoARow() {
  Game game;
  start(game, 1);
  game.current = spawnPiece(O);
  const int fallen = hardDrop(game);
  CHECK(fallen == kRows - 2);
  CHECK(game.score == static_cast<uint32_t>(fallen) * 2u);
  CHECK(game.well[kRows - 1][4] == O + 1);
  CHECK(game.well[kRows - 2][5] == O + 1);
  CHECK(filledCells(game) == 4);
}

void testTheGhostIsWhereAHardDropLands() {
  Game game;
  start(game, 99);
  fillRow(game, kRows - 1, 0);
  fillRow(game, kRows - 2, 1);
  const int ghost = ghostY(game);
  Piece expected = game.current;
  expected.y = static_cast<int8_t>(ghost);
  CHECK(fits(game, expected));
  expected.y = static_cast<int8_t>(ghost + 1);
  CHECK(!fits(game, expected));
}

void testGravitySettlesAPieceThatCannotFall() {
  Game game;
  start(game, 5);
  const uint8_t following = game.next;
  int steps = 0;
  while (step(game, false)) ++steps;
  CHECK(steps > 0);
  CHECK(game.score == 0);
  CHECK(filledCells(game) == 4);
  CHECK(game.current.kind == following);
}

void testASoftDropScoresAPointARow() {
  Game game;
  start(game, 5);
  CHECK(step(game, true));
  CHECK(step(game, true));
  CHECK(game.score == 2);
}

void testOneRowClearedScoresAHundredAndFallsTheStack() {
  Game game;
  start(game, 1);
  // A row full but for columns 4 and 5, a marker above it, and an O to finish.
  fillRow(game, kRows - 1, 4);
  game.well[kRows - 1][5] = 0;
  game.well[kRows - 3][0] = T + 1;
  game.current = spawnPiece(O);
  game.score = 0;
  const int fallen = hardDrop(game);
  CHECK(game.lastCleared == 1);
  CHECK(game.lines == 1);
  CHECK(game.score == 100u + static_cast<uint32_t>(fallen) * 2u);
  // The O's top half and the marker each fell one row.
  CHECK(game.well[kRows - 1][4] == O + 1);
  CHECK(game.well[kRows - 1][5] == O + 1);
  CHECK(game.well[kRows - 2][0] == T + 1);
  CHECK(filledCells(game) == 3);
}

void testFourRowsAtOnceScoreEightHundred() {
  Game game;
  start(game, 1);
  for (int row = kRows - 4; row < kRows; ++row) fillRow(game, row, 9);
  game.current = spawnPiece(I);
  CHECK(rotate(game, 1));
  while (shift(game, 1)) {
  }
  game.score = 0;
  const int fallen = hardDrop(game);
  CHECK(game.lastCleared == 4);
  CHECK(game.score == 800u + static_cast<uint32_t>(fallen) * 2u);
  CHECK(filledCells(game) == 0);
}

void testTheLevelRisesEveryTenLinesAndScalesTheScore() {
  Game game;
  start(game, 1);
  game.lines = 9;
  fillRow(game, kRows - 1, 4);
  game.well[kRows - 1][5] = 0;
  game.current = spawnPiece(O);
  hardDrop(game);
  CHECK(game.lines == 10);
  CHECK(game.level == 2);

  const uint32_t before = game.score;
  fillRow(game, kRows - 1, 0);
  game.well[kRows - 1][1] = 0;
  for (int column = 0; column < kColumns; ++column) game.well[kRows - 2][column] = 0;
  game.current = spawnPiece(O);
  while (shift(game, -1)) {
  }
  const int fallen = hardDrop(game);
  CHECK(game.lastCleared == 1);
  CHECK(game.score - before == 200u + static_cast<uint32_t>(fallen) * 2u);
}

void testGravityQuickensAndStopsAtAFloor() {
  CHECK(gravityMs(1) == 1000);
  CHECK(gravityMs(2) < gravityMs(1));
  CHECK(gravityMs(kMaxLevel) >= 400);
  for (int level = 1; level < kMaxLevel; ++level) CHECK(gravityMs(level + 1) <= gravityMs(level));
}

void testAFullWellEndsTheGameAndThenNothingMoves() {
  Game game;
  start(game, 3);
  int pieces = 0;
  while (!over(game) && pieces < 500) {
    hardDrop(game);
    ++pieces;
  }
  CHECK(over(game));
  CHECK(pieces < 500);
  const Game settled = game;
  CHECK(!shift(game, 1));
  CHECK(!rotate(game, 1));
  CHECK(!step(game, true));
  CHECK(hardDrop(game) == 0);
  CHECK(std::memcmp(&settled, &game, sizeof(Game)) == 0);
}

void testTheFirstHoldTakesTheNextPieceAndSetsTheCurrentAside() {
  Game game;
  start(game, 5);
  const uint8_t falling = game.current.kind;
  const uint8_t coming = game.next;
  CHECK(game.hold == kNoPiece);
  CHECK(holdPiece(game));
  CHECK(game.hold == falling);
  CHECK(game.current.kind == coming);
  CHECK(game.current.y == spawnPiece(coming).y);
  CHECK(game.next != kNoPiece);
}

void testAHoldIsSpentUntilThePieceSettles() {
  Game game;
  start(game, 5);
  CHECK(holdPiece(game));
  const Game spent = game;
  CHECK(!holdPiece(game));
  CHECK(std::memcmp(&spent, &game, sizeof(Game)) == 0);

  const uint8_t held = game.hold;
  hardDrop(game);
  const uint8_t falling = game.current.kind;
  CHECK(holdPiece(game));
  CHECK(game.current.kind == held);
  CHECK(game.current.x == spawnPiece(held).x);
  CHECK(game.hold == falling);
}

void testAHeldPieceWithNoRoomToEnterEndsTheGame() {
  Game game;
  start(game, 5);
  CHECK(holdPiece(game));
  hardDrop(game);
  for (int row = 0; row < 2; ++row) {
    for (int column = 0; column < kColumns; ++column) game.well[row][column] = O + 1;
  }
  game.current = spawnPiece(I);
  game.current.y = -3;
  CHECK(holdPiece(game));
  CHECK(over(game));
}

void testAClearRemembersItsPoints() {
  Game game;
  start(game, 1);
  game.level = 3;
  fillRow(game, kRows - 1, 4);
  game.well[kRows - 1][5] = 0;
  game.current = spawnPiece(O);
  hardDrop(game);
  CHECK(game.lastPoints == 300u);
  game.current = spawnPiece(O);
  hardDrop(game);
  CHECK(game.lastCleared == 0);
  CHECK(game.lastPoints == 0u);
}

// Random play on many seeds: every well value stays a kind, every live piece
// fits, and every game ends.
void testRandomGamesKeepTheirInvariants() {
  for (uint32_t seed = 1; seed <= 200; ++seed) {
    Game game;
    start(game, seed * 2654435761u);
    uint32_t chooser = seed;
    int moves = 0;
    while (!over(game) && moves < 20000) {
      CHECK(fits(game, game.current));
      switch (detail::nextRandom(chooser) % 7) {
        case 6:
          holdPiece(game);
          break;
        case 0:
          shift(game, -1);
          break;
        case 1:
          shift(game, 1);
          break;
        case 2:
          rotate(game, 1);
          break;
        case 3:
          step(game, true);
          break;
        case 4:
          step(game, false);
          break;
        default:
          if (detail::nextRandom(chooser) % 8 == 0) hardDrop(game);
          break;
      }
      for (int row = 0; row < kRows; ++row) {
        for (int column = 0; column < kColumns; ++column) CHECK(game.well[row][column] <= kKinds);
      }
      CHECK(game.lastCleared <= 4);
      CHECK(game.level >= 1 && game.level <= kMaxLevel);
      ++moves;
    }
    CHECK(over(game));
  }
}

}  // namespace

int main() {
  testEveryRotationIsFourDistinctCellsInsideItsBox();
  testFourQuarterTurnsComeBackToTheStart();
  testTheSquareDoesNotMoveWhenItTurns();
  testEveryKindEntersOnTheTopRowOfAnEmptyWell();
  testEachBagDealsEveryKindOnce();
  testTheSameSeedDealsTheSameGame();
  testWallsStopSidewaysMoves();
  testATurnAgainstTheWallIsNudgedOffIt();
  testTheLongPieceIsNudgedTwoColumnsWhenItMustBe();
  testAPieceThatSettlesAboveTheTopEndsTheGame();
  testAHardDropLandsOnTheFloorAndScoresTwoARow();
  testTheGhostIsWhereAHardDropLands();
  testGravitySettlesAPieceThatCannotFall();
  testASoftDropScoresAPointARow();
  testOneRowClearedScoresAHundredAndFallsTheStack();
  testFourRowsAtOnceScoreEightHundred();
  testTheLevelRisesEveryTenLinesAndScalesTheScore();
  testGravityQuickensAndStopsAtAFloor();
  testAFullWellEndsTheGameAndThenNothingMoves();
  testTheFirstHoldTakesTheNextPieceAndSetsTheCurrentAside();
  testAHoldIsSpentUntilThePieceSettles();
  testAHeldPieceWithNoRoomToEnterEndsTheGame();
  testAClearRemembersItsPoints();
  testRandomGamesKeepTheirInvariants();

  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
