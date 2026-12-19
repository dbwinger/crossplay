// PAIRS' rules, checked without a panel.

#include <cstdio>

#include "PairsCore.h"

using namespace pairs;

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

constexpr int kPool = 20;

// The other card with the same face as `index`.
int partnerOf(const Game& game, const int index) {
  for (int i = 0; i < kCards; ++i) {
    if (i != index && game.face[i] == game.face[index]) return i;
  }
  return kNone;
}

// A card whose face differs from `index`'s.
int strangerTo(const Game& game, const int index) {
  for (int i = 0; i < kCards; ++i) {
    if (game.face[i] != game.face[index] && game.side[i] == Side::Down) return i;
  }
  return kNone;
}

void testADealHoldsTenDifferentFacesTwiceEach() {
  for (uint32_t seed = 1; seed < 200; ++seed) {
    Game game;
    deal(game, seed, kPool);
    int counts[kPool] = {};
    bool inPool = true;
    for (int i = 0; i < kCards; ++i) {
      if (game.face[i] >= kPool) {
        inPool = false;
        continue;
      }
      ++counts[game.face[i]];
    }
    CHECK(inPool);
    int pairs = 0;
    bool onlyPairs = true;
    for (int face = 0; face < kPool; ++face) {
      if (counts[face] == 2) ++pairs;
      if (counts[face] != 0 && counts[face] != 2) onlyPairs = false;
    }
    CHECK(onlyPairs);
    CHECK(pairs == kPairs);
    CHECK(game.moves == 0 && game.found == 0 && game.first == kNone && game.second == kNone);
  }
}

void testDifferentSeedsDealDifferentBoards() {
  Game a;
  Game b;
  deal(a, 1, kPool);
  deal(b, 2, kPool);
  bool differ = false;
  for (int i = 0; i < kCards; ++i) differ = differ || a.face[i] != b.face[i];
  CHECK(differ);
}

void testAMatchStaysUpAndCountsAMove() {
  Game game;
  deal(game, 7, kPool);
  const int other = partnerOf(game, 0);
  CHECK(flip(game, 0) == Flip::First);
  CHECK(game.side[0] == Side::Up);
  CHECK(game.moves == 0);
  CHECK(flip(game, other) == Flip::Match);
  CHECK(game.side[0] == Side::Matched && game.side[other] == Side::Matched);
  CHECK(game.moves == 1 && game.found == 1);
  CHECK(game.first == kNone && !missShowing(game));
}

void testAMissShowsUntilTheNextTapThenGoesDown() {
  Game game;
  deal(game, 11, kPool);
  const int other = strangerTo(game, 0);
  CHECK(flip(game, 0) == Flip::First);
  CHECK(flip(game, other) == Flip::Miss);
  CHECK(missShowing(game));
  CHECK(game.side[0] == Side::Up && game.side[other] == Side::Up);
  CHECK(game.moves == 1 && game.found == 0);

  CHECK(flip(game, kNone) == Flip::Hid);
  CHECK(game.side[0] == Side::Down && game.side[other] == Side::Down);
  CHECK(!missShowing(game) && game.first == kNone);
}

void testATapOnAFreshCardDuringAMissHidesItAndTurnsTheCard() {
  Game game;
  deal(game, 13, kPool);
  const int other = strangerTo(game, 0);
  flip(game, 0);
  flip(game, other);
  int third = kNone;
  for (int i = 1; i < kCards && third == kNone; ++i) {
    if (i != other) third = i;
  }
  CHECK(flip(game, third) == Flip::First);
  CHECK(game.side[0] == Side::Down && game.side[other] == Side::Down);
  CHECK(game.side[third] == Side::Up && game.first == third);
}

void testTappingAnOpenOrMatchedCardDoesNothing() {
  Game game;
  deal(game, 17, kPool);
  flip(game, 0);
  CHECK(flip(game, 0) == Flip::Ignored);
  CHECK(game.side[0] == Side::Up && game.moves == 0);
  flip(game, partnerOf(game, 0));
  CHECK(flip(game, 0) == Flip::Ignored);
  CHECK(game.side[0] == Side::Matched && game.moves == 1);
  CHECK(flip(game, -1) == Flip::Ignored);
  CHECK(flip(game, kCards) == Flip::Ignored);
}

void testAPerfectGameWinsInTenMovesAndThenStops() {
  Game game;
  deal(game, 23, kPool);
  for (int i = 0; i < kCards; ++i) {
    if (game.side[i] != Side::Down) continue;
    flip(game, i);
    flip(game, partnerOf(game, i));
  }
  CHECK(won(game));
  CHECK(game.moves == kPairs && game.found == kPairs);
  for (int i = 0; i < kCards; ++i) CHECK(game.side[i] == Side::Matched);
  CHECK(flip(game, 0) == Flip::Ignored);
  CHECK(game.moves == kPairs);
}

}  // namespace

int main() {
  testADealHoldsTenDifferentFacesTwiceEach();
  testDifferentSeedsDealDifferentBoards();
  testAMatchStaysUpAndCountsAMove();
  testAMissShowsUntilTheNextTapThenGoesDown();
  testATapOnAFreshCardDuringAMissHidesItAndTurnsTheCard();
  testTappingAnOpenOrMatchedCardDoesNothing();
  testAPerfectGameWinsInTenMovesAndThenStops();

  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
