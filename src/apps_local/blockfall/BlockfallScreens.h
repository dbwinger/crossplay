#pragma once

// BLOCKFALL on screen. Freestanding builders over plain models: FreeInkUI and
// Toybox tokens and nothing else, so host-tests/ui can build them against a
// fake draw target.

#include "../ui/ToyboxScreen.h"
#include "BlockfallCore.h"

namespace blockui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionLeft = 2,
  ActionRight = 3,
  ActionRotate = 4,
  ActionDrop = 5,
  ActionAgain = 6,
  ActionMenu = 7,
  ActionTurnLeft = 8,
  ActionHold = 9,
};

enum class MenuRow : int16_t { Resume = 0, Play };

struct Record {
  uint32_t best = 0;
  uint16_t bestLines = 0;
  // The well the last finished game left behind, drawn as the menu's ornament.
  bool hasLast = false;
  uint32_t lastScore = 0;
  uint8_t lastWell[blockfall::kRows][blockfall::kColumns] = {};
};

struct MenuModel {
  // A game is paused behind the menu, so RESUME leads and PLAY starts over.
  bool canResume = false;
  Record record{};
};

struct PlayModel {
  blockfall::Game game{};
  uint32_t best = 0;
};

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildPlay(toybox::Screen& screen, const PlayModel& model);

}  // namespace blockui
