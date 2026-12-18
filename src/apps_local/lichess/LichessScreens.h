#pragma once

// LICHESS's screens, as freestanding builders: a model in, a drawn frame out,
// no renderer and no Activity, so host-tests/lichess can assert what they drew
// and what they made tappable. The board's squares and pieces are the
// activity's to draw, in the rect the game screen hands back, with the
// geometry below shared by drawing and hit-testing.

#include <cstdint>

#include "../ui/ToyboxScreen.h"
#include "LichessCore.h"

namespace lichessui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionPlay = 900,
  ActionResume = 901,
  ActionTimeControl = 902,  // value: index into lichess::kTimeControls
  ActionRated = 903,        // value: 1 rated, 0 casual
  ActionForget = 904,
  ActionSignIn = 905,
  ActionCancel = 906,
  ActionResign = 907,
  ActionOfferDraw = 908,
  ActionAcceptDraw = 909,
  ActionDeclineDraw = 910,
  ActionAbort = 911,
  ActionClaimWin = 912,
  ActionNewGame = 913,
  ActionMenu = 914,
  ActionLeaveYes = 915,
  ActionLeaveNo = 916,
  ActionPromote = 917,  // value: chess piece type
  ActionKey = 918,      // the sign-in keyboard; value: the key
  ActionResignYes = 919,
  ActionResignNo = 920,
  ActionCancelPromotion = 921,
};

// --- Menu ---------------------------------------------------------------------

struct MenuModel {
  const char* username = "";
  uint8_t timeControl = 0;
  bool rated = true;
  bool resumeAvailable = false;
  // The games list is still being checked: PLAY waits, so a second game is
  // never sought while one is running.
  bool checking = false;
  // A rate limit is being waited out.
  bool playBlocked = false;
  const char* notice = nullptr;
};

void buildMenu(toybox::Screen& screen, const MenuModel& model);

// --- Sign in ------------------------------------------------------------------

struct SignInModel {
  const char* typed = "";
  const char* error = nullptr;
  bool checking = false;
};

// Returns the rect left below the field, which the keyboard covers.
fui::Rect buildSignIn(toybox::Screen& screen, const SignInModel& model);

// --- Seeking ------------------------------------------------------------------

struct SeekingModel {
  uint8_t timeControl = 0;
  bool rated = true;
  uint32_t waitedSeconds = 0;
};

void buildSeeking(toybox::Screen& screen, const SeekingModel& model);

// --- The game -----------------------------------------------------------------

struct GameModel {
  const char* title = "";  // "15+10 RATED"
  const char* topName = "";
  int topRating = 0;
  bool topProvisional = false;
  const char* bottomName = "";
  int bottomRating = 0;
  bool bottomProvisional = false;
  char topClock[8] = {};
  char bottomClock[8] = {};
  bool bottomToMove = false;
  const char* lastSan = "";
  bool connected = true;
  lichess::DrawState draw;
  // Before your first move ABORT replaces RESIGN, as on Lichess.
  bool canAbort = false;
  // -1 while the opponent is here; seconds until a win can be claimed once
  // they have left; 0 when it can be claimed now.
  int claimWinInSeconds = -1;
  bool pendingMove = false;
  // A passing message, such as a move Lichess refused. Takes the status line.
  const char* notice = nullptr;
  bool confirmLeave = false;
  bool confirmResign = false;
  bool choosingPromotion = false;
};

struct BuiltGame {
  fui::Rect board;  // the activity draws squares and pieces here
};

BuiltGame buildGame(toybox::Screen& screen, const GameModel& model);

// --- Result ---------------------------------------------------------------------

struct ResultModel {
  lichess::Result result;
  const char* opponent = "";
};

// Returns the rect left for the final position.
fui::Rect buildResult(toybox::Screen& screen, const ResultModel& model);

const char* outcomeText(const lichess::Result& result);
// The line under the outcome: "BY CHECKMATE", "ON TIME". "" for a status that
// is not an ending.
const char* reasonText(lichess::Status status);

// --- Board geometry ---------------------------------------------------------------

struct BoardGeometry {
  int originX = 0;
  int originY = 0;
  int squareSize = 0;
};

// The largest square board in `area`, centred.
BoardGeometry boardGeometryIn(const fui::Rect& area);
fui::Rect squareRect(const BoardGeometry& geometry, int square, bool whiteAtBottom);
// The square under (x, y), or -1 off the board.
int squareAt(const BoardGeometry& geometry, int x, int y, bool whiteAtBottom);

}  // namespace lichessui
