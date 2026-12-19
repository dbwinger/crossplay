#pragma once

// PAIRS on screen. A freestanding builder over a plain model: FreeInkUI and
// Toybox tokens and nothing else, so host-tests/ui can build it against a fake
// draw target.

#include "../ui/ToyboxScreen.h"
#include "PairsCore.h"

namespace pairsui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionCard = 1,
  ActionNewGame = 2,
};

struct PlayModel {
  pairs::Game game{};
  // Fewest moves to clear a board; 0 until one has been cleared.
  uint16_t best = 0;
  // The game just finished beat the old best.
  bool newBest = false;
};

// How many different faces the deck can be dealt from.
int faceCount();

void buildPlay(toybox::Screen& screen, const PlayModel& model);

}  // namespace pairsui
