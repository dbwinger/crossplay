#include "LichessScreens.h"

#include <cstdio>
#include <cstring>

namespace lichessui {
namespace {

constexpr int16_t kRowHeight = 52;
constexpr int16_t kPlayHeight = 72;
constexpr int16_t kLineHeight = 30;
constexpr int16_t kGap = 8;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);

fui::TextStyle styleOf(const fui::FontId font, const fui::TextAlign align, const fui::Color color = fui::Color::Black) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  style.color = color;
  return style;
}

void chromeBand(toybox::Screen& screen, const char* title) {
  fui::HeaderProps header;
  header.title = title;
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

void appButton(toybox::Screen& screen, const char* label, const fui::ActionId action, const fui::Rect& rect,
               const fui::StyleSet& styles, const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  button.styles = styles;
  button.text = toybox::buttonText(screen.theme());
  screen.button(button, rect);
}

// A control that is there but cannot be used now: dithered, and not tappable.
void spentButton(toybox::Screen& screen, const char* label, const fui::Rect& rect) {
  appButton(screen, label, fui::NO_ACTION, rect, toybox::disabledButtonStyles());
}

int16_t widthOf(toybox::Screen& screen, const char* text, const fui::FontId font) {
  return screen.target().measureText(font, text, styleOf(font, fui::TextAlign::Left)).width;
}

// `text`, or as much as fits `width` behind "...".
const char* fitTo(toybox::Screen& screen, const char* text, const fui::FontId font, const int16_t width, char* buf,
                  const size_t size) {
  if (text == nullptr || widthOf(screen, text, font) <= width) return text;
  std::snprintf(buf, size, "%s", text);
  for (size_t n = std::strlen(buf); n > 0; --n) {
    if (n + 3 >= size) continue;
    std::memcpy(buf + n, "...", 4);
    if (widthOf(screen, buf, font) <= width) return buf;
  }
  return "";
}

void textIn(toybox::Screen& screen, const fui::Rect& box, const char* text, const fui::FontId font,
            const toybox::CutMetrics& cut, const fui::TextAlign align, const fui::Color color = fui::Color::Black) {
  if (text == nullptr || text[0] == '\0') return;
  char fitted[64];
  const char* shown = fitTo(screen, text, font, box.width, fitted, sizeof(fitted));
  if (shown == nullptr || shown[0] == '\0') return;
  screen.target().text(toybox::inkCentred(box, cut), shown, styleOf(font, align, color));
}

void outline(toybox::Screen& screen, const fui::Rect& r, const int16_t weight) {
  screen.target().fill(fui::makeRect(r.x, r.y, r.width, weight), kInk);
  screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.bottom() - weight), r.width, weight), kInk);
  screen.target().fill(fui::makeRect(r.x, r.y, weight, r.height), kInk);
  screen.target().fill(fui::makeRect(static_cast<int16_t>(r.right() - weight), r.y, weight, r.height), kInk);
}

// Equal buttons across `row`, `count` of them, kGap apart.
fui::Rect cell(const fui::Rect& row, const int index, const int count) {
  const int16_t w = static_cast<int16_t>((row.width - kGap * (count - 1)) / count);
  return fui::makeRect(static_cast<int16_t>(row.x + index * (w + kGap)), row.y, w, row.height);
}

fui::Rect take(int16_t& y, const fui::Rect& body, const int16_t height) {
  const fui::Rect r = fui::makeRect(body.x, y, body.width, height);
  y = static_cast<int16_t>(y + height + kGap);
  return r;
}

void timeControlText(const uint8_t index, char out[8]) {
  const lichess::TimeControl& tc = lichess::kTimeControls[index < lichess::kTimeControlCount ? index : 0];
  std::snprintf(out, 8, "%u+%u", static_cast<unsigned>(tc.minutes), static_cast<unsigned>(tc.increment));
}

// --- The game's parts ---------------------------------------------------------

// The line under the board: the last move on the left, the connection or the
// opponent's absence on the right.
void statusLine(toybox::Screen& screen, const fui::Rect& line, const GameModel& model) {
  const fui::Rect half = fui::makeRect(line.x, line.y, static_cast<int16_t>(line.width / 2), line.height);
  const fui::Rect right = fui::makeRect(static_cast<int16_t>(line.x + line.width / 2), line.y,
                                        static_cast<int16_t>(line.width / 2), line.height);
  if (model.confirmLeave) {
    textIn(screen, line, "LEAVE? YOUR CLOCK KEEPS RUNNING", toybox::kSmallFont, toybox::kButtonCut,
           fui::TextAlign::Left);
    return;
  }
  if (model.confirmResign) {
    textIn(screen, line, "RESIGN THIS GAME?", toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
    return;
  }
  if (model.choosingPromotion) {
    textIn(screen, half, "PROMOTE TO", toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
    appButton(screen, "BACK", ActionCancelPromotion, right, toybox::rowStyles());
    return;
  }
  if (model.draw.opponentOffers) {
    textIn(screen, line, "YOUR OPPONENT OFFERS A DRAW", toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
    return;
  }
  if (model.notice != nullptr) {
    textIn(screen, line, model.notice, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
    return;
  }
  if (model.lastSan != nullptr && model.lastSan[0] != '\0') {
    char last[24];
    std::snprintf(last, sizeof(last), "LAST %s", model.lastSan);
    textIn(screen, half, last, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
  }
  char marker[32] = "";
  if (!model.connected) {
    std::snprintf(marker, sizeof(marker), "RECONNECTING...");
  } else if (model.claimWinInSeconds > 0) {
    std::snprintf(marker, sizeof(marker), "OPPONENT LEFT %ds", model.claimWinInSeconds);
  } else if (model.claimWinInSeconds == 0) {
    std::snprintf(marker, sizeof(marker), "OPPONENT LEFT");
  } else if (model.pendingMove) {
    std::snprintf(marker, sizeof(marker), "SENDING...");
  }
  textIn(screen, right, marker, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Right);
}

// The buttons. Only one question is asked at a time: leaving, then promotion,
// then a draw offer; otherwise the game's own actions.
void actionRow(toybox::Screen& screen, const fui::Rect& row, const GameModel& model) {
  if (model.confirmLeave) {
    appButton(screen, "LEAVE", ActionLeaveYes, cell(row, 0, 2), toybox::rowStyles());
    appButton(screen, "STAY", ActionLeaveNo, cell(row, 1, 2), toybox::invertedStyles());
    return;
  }
  if (model.confirmResign) {
    appButton(screen, "RESIGN", ActionResignYes, cell(row, 0, 2), toybox::rowStyles());
    appButton(screen, "KEEP PLAYING", ActionResignNo, cell(row, 1, 2), toybox::invertedStyles());
    return;
  }
  if (model.choosingPromotion) {
    struct Choice {
      const char* label;
      uint8_t piece;
    };
    const Choice choices[] = {
        {"QUEEN", chess::Queen}, {"ROOK", chess::Rook}, {"BISHOP", chess::Bishop}, {"KNIGHT", chess::Knight}};
    for (int i = 0; i < 4; ++i) {
      appButton(screen, choices[i].label, ActionPromote, cell(row, i, 4),
                i == 0 ? toybox::invertedStyles() : toybox::rowStyles(), static_cast<int16_t>(choices[i].piece));
    }
    return;
  }
  if (model.draw.opponentOffers) {
    appButton(screen, "ACCEPT", ActionAcceptDraw, cell(row, 0, 2), toybox::invertedStyles());
    appButton(screen, "DECLINE", ActionDeclineDraw, cell(row, 1, 2), toybox::rowStyles());
    return;
  }
  const int count = model.claimWinInSeconds == 0 ? 3 : 2;
  if (model.canAbort) {
    appButton(screen, "ABORT", ActionAbort, cell(row, 0, count), toybox::rowStyles());
  } else {
    appButton(screen, "RESIGN", ActionResign, cell(row, 0, count), toybox::rowStyles());
  }
  if (model.draw.youOffered) {
    spentButton(screen, "DRAW OFFERED", cell(row, 1, count));
  } else {
    appButton(screen, count == 3 ? "DRAW" : "OFFER DRAW", ActionOfferDraw, cell(row, 1, count), toybox::rowStyles());
  }
  if (count == 3) appButton(screen, "CLAIM WIN", ActionClaimWin, cell(row, 2, count), toybox::invertedStyles());
}

// The largest board that leaves `reserved` pixels of the body for the rest.
fui::Rect boardRect(const fui::Rect& body, const int16_t y, const int16_t reserved) {
  int16_t size = body.width;
  const int16_t room = static_cast<int16_t>(body.bottom() - y - reserved);
  if (room < size) size = room;
  size = static_cast<int16_t>(size / 8 * 8);
  return fui::makeRect(static_cast<int16_t>(body.x + (body.width - size) / 2), y, size, size);
}

// A name with its clock large beside it; the running clock is underlined.
void bigClockRow(toybox::Screen& screen, const fui::Rect& row, const char* name, const int rating,
                 const bool provisional, const char* clock, const bool toMove) {
  // The clock takes what it needs and the name the rest; a long name is cut
  // before its rating is.
  const int16_t clockWidth = static_cast<int16_t>(widthOf(screen, clock, toybox::kDisplayFont) + kGap);
  const fui::Rect nameBox =
      fui::makeRect(row.x, row.y, static_cast<int16_t>(row.width - clockWidth - kGap), row.height);
  char ratingText[16] = "";
  if (rating > 0) std::snprintf(ratingText, sizeof(ratingText), "  %d%s", rating, provisional ? "?" : "");
  char fitted[48];
  const int16_t nameRoom = static_cast<int16_t>(nameBox.width - widthOf(screen, ratingText, toybox::kSmallFont));
  char label[64];
  std::snprintf(label, sizeof(label), "%s%s", fitTo(screen, name, toybox::kSmallFont, nameRoom, fitted, sizeof(fitted)),
                ratingText);
  textIn(screen, nameBox, label, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
  const fui::Rect box = fui::makeRect(static_cast<int16_t>(row.right() - clockWidth), row.y, clockWidth, row.height);
  textIn(screen, box, clock, toybox::kDisplayFont, toybox::kDisplayCut, fui::TextAlign::Right);
  if (toMove) {
    screen.target().fill(fui::makeRect(box.x, static_cast<int16_t>(box.bottom() - 4), box.width, 4), kInk);
  }
}

}  // namespace

// --- Menu ---------------------------------------------------------------------

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  chromeBand(screen, "LICHESS");
  const fui::Rect body = screen.body();
  int16_t y = body.y;
  if (model.username != nullptr && model.username[0] != '\0') {
    textIn(screen, take(y, body, kLineHeight), model.username, toybox::kSmallFont, toybox::kButtonCut,
           fui::TextAlign::Left);
  }
  y = static_cast<int16_t>(y + kGap);
  const fui::Rect tcRow = take(y, body, kRowHeight);
  for (int i = 0; i < lichess::kTimeControlCount; ++i) {
    char label[8];
    timeControlText(static_cast<uint8_t>(i), label);
    appButton(screen, label, ActionTimeControl, cell(tcRow, i, lichess::kTimeControlCount),
              i == model.timeControl ? toybox::invertedStyles() : toybox::rowStyles(), static_cast<int16_t>(i));
  }
  const fui::Rect ratedRow = take(y, body, kRowHeight);
  appButton(screen, "RATED", ActionRated, cell(ratedRow, 0, 2),
            model.rated ? toybox::invertedStyles() : toybox::rowStyles(), 1);
  appButton(screen, "CASUAL", ActionRated, cell(ratedRow, 1, 2),
            model.rated ? toybox::rowStyles() : toybox::invertedStyles(), 0);
  y = static_cast<int16_t>(y + kGap * 2);
  const fui::Rect play = take(y, body, kPlayHeight);
  if (model.checking) {
    spentButton(screen, "CHECKING...", play);
  } else if (model.playBlocked) {
    spentButton(screen, "WAIT A MINUTE", play);
  } else {
    appButton(screen, "PLAY", ActionPlay, play, toybox::invertedStyles());
  }
  if (model.resumeAvailable)
    appButton(screen, "RESUME GAME", ActionResume, take(y, body, kRowHeight), toybox::rowStyles());
  if (model.notice != nullptr) {
    textIn(screen, take(y, body, kLineHeight), model.notice, toybox::kSmallFont, toybox::kButtonCut,
           fui::TextAlign::Left);
  }
  appButton(screen, "FORGET TOKEN", ActionForget,
            fui::makeRect(body.x, static_cast<int16_t>(body.bottom() - kRowHeight), body.width, kRowHeight),
            toybox::rowStyles());
}

// --- Sign in ------------------------------------------------------------------

fui::Rect buildSignIn(toybox::Screen& screen, const SignInModel& model) {
  chromeBand(screen, "SIGN IN");
  const fui::Rect body = screen.body();
  int16_t y = body.y;
  constexpr const char* kSteps[] = {"ON LICHESS.ORG OPEN PREFERENCES,", "API ACCESS TOKENS, NEW TOKEN.",
                                    "TICK \"PLAY GAMES WITH THE BOARD", "API\", CREATE IT, TYPE IT HERE:"};
  for (const char* step : kSteps) {
    textIn(screen, take(y, body, kLineHeight), step, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
  }
  y = static_cast<int16_t>(y + kGap);
  const fui::Rect field = take(y, body, kRowHeight);
  outline(screen, field, 2);
  const fui::Rect inner =
      fui::makeRect(static_cast<int16_t>(field.x + 10), field.y, static_cast<int16_t>(field.width - 20), field.height);
  textIn(screen, inner, model.typed, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
  const char* line = model.checking ? "CHECKING WITH LICHESS..." : model.error;
  if (line != nullptr) {
    textIn(screen, take(y, body, kLineHeight), line, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
  }
  return fui::makeRect(body.x, y, body.width, static_cast<int16_t>(body.bottom() - y));
}

// --- Seeking ------------------------------------------------------------------

void buildSeeking(toybox::Screen& screen, const SeekingModel& model) {
  chromeBand(screen, "LICHESS");
  const fui::Rect body = screen.body();
  int16_t y = static_cast<int16_t>(body.y + body.height / 4);
  textIn(screen, take(y, body, 44), "LOOKING FOR", toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Center);
  textIn(screen, take(y, body, 44), "AN OPPONENT", toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Center);
  char tc[8];
  timeControlText(model.timeControl, tc);
  char detail[48];
  std::snprintf(detail, sizeof(detail), "%s %s  %u:%02u", tc, model.rated ? "RATED" : "CASUAL",
                static_cast<unsigned>(model.waitedSeconds / 60 % 1000),
                static_cast<unsigned>(model.waitedSeconds % 60));
  textIn(screen, take(y, body, kLineHeight), detail, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Center);
  appButton(screen, "CANCEL", ActionCancel,
            fui::makeRect(body.x, static_cast<int16_t>(body.bottom() - kRowHeight), body.width, kRowHeight),
            toybox::rowStyles());
}

// --- The game -----------------------------------------------------------------

BuiltGame buildGame(toybox::Screen& screen, const GameModel& model) {
  chromeBand(screen, model.title);
  const fui::Rect body = screen.body();
  int16_t y = body.y;
  BuiltGame built;
  constexpr int16_t kBigRow = 58;
  bigClockRow(screen, take(y, body, kBigRow), model.topName, model.topRating, model.topProvisional, model.topClock,
              !model.bottomToMove);
  built.board = boardRect(body, y, kBigRow + kLineHeight + kRowHeight + kGap * 3);
  y = static_cast<int16_t>(built.board.bottom() + kGap);
  bigClockRow(screen, take(y, body, kBigRow), model.bottomName, model.bottomRating, model.bottomProvisional,
              model.bottomClock, model.bottomToMove);
  actionRow(screen, take(y, body, kRowHeight), model);
  statusLine(screen, take(y, body, kLineHeight), model);
  return built;
}

// --- Result ---------------------------------------------------------------------

const char* outcomeText(const lichess::Result& result) {
  switch (result.outcome) {
    case lichess::Outcome::Won:
      return "YOU WON";
    case lichess::Outcome::Lost:
      return "YOU LOST";
    case lichess::Outcome::Drawn:
      return "DRAW";
    case lichess::Outcome::Aborted:
      return "GAME ABORTED";
  }
  return "";
}

const char* reasonText(const lichess::Status status) {
  switch (status) {
    case lichess::Status::Mate:
      return "BY CHECKMATE";
    case lichess::Status::Resign:
      return "BY RESIGNATION";
    case lichess::Status::Stalemate:
      return "BY STALEMATE";
    case lichess::Status::Timeout:
      return "OPPONENT LEFT THE GAME";
    case lichess::Status::Draw:
      return "BY AGREEMENT";
    case lichess::Status::OutOfTime:
      return "ON TIME";
    case lichess::Status::Cheat:
      return "CHEAT DETECTED";
    case lichess::Status::NoStart:
      return "NOBODY MOVED IN TIME";
    case lichess::Status::InsufficientMaterialClaim:
      return "INSUFFICIENT MATERIAL";
    case lichess::Status::VariantEnd:
      return "BY THE VARIANT'S RULES";
    case lichess::Status::Created:
    case lichess::Status::Started:
    case lichess::Status::Aborted:
    case lichess::Status::UnknownFinish:
      return "";
  }
  return "";
}

fui::Rect buildResult(toybox::Screen& screen, const ResultModel& model) {
  chromeBand(screen, "LICHESS");
  const fui::Rect body = screen.body();
  int16_t y = body.y;
  textIn(screen, take(y, body, 64), outcomeText(model.result), toybox::kDisplayFont, toybox::kDisplayCut,
         fui::TextAlign::Center);
  textIn(screen, take(y, body, kLineHeight), reasonText(model.result.status), toybox::kSmallFont, toybox::kButtonCut,
         fui::TextAlign::Center);
  if (model.opponent != nullptr && model.opponent[0] != '\0') {
    char against[64];
    std::snprintf(against, sizeof(against), "AGAINST %s", model.opponent);
    textIn(screen, take(y, body, kLineHeight), against, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Center);
  }
  const fui::Rect buttons =
      fui::makeRect(body.x, static_cast<int16_t>(body.bottom() - kRowHeight), body.width, kRowHeight);
  appButton(screen, "NEW GAME", ActionNewGame, cell(buttons, 0, 2), toybox::invertedStyles());
  appButton(screen, "MENU", ActionMenu, cell(buttons, 1, 2), toybox::rowStyles());
  return fui::makeRect(body.x, y, body.width, static_cast<int16_t>(buttons.y - kGap - y));
}

// --- Board geometry ---------------------------------------------------------------

BoardGeometry boardGeometryIn(const fui::Rect& area) {
  BoardGeometry geometry;
  const int side = area.width < area.height ? area.width : area.height;
  geometry.squareSize = side / 8;
  geometry.originX = area.x + (area.width - geometry.squareSize * 8) / 2;
  geometry.originY = area.y + (area.height - geometry.squareSize * 8) / 2;
  return geometry;
}

fui::Rect squareRect(const BoardGeometry& geometry, const int square, const bool whiteAtBottom) {
  const int file = square & 7;
  const int rank = square >> 3;
  const int column = whiteAtBottom ? file : 7 - file;
  const int row = whiteAtBottom ? 7 - rank : rank;
  return fui::makeRect(static_cast<int16_t>(geometry.originX + column * geometry.squareSize),
                       static_cast<int16_t>(geometry.originY + row * geometry.squareSize),
                       static_cast<int16_t>(geometry.squareSize), static_cast<int16_t>(geometry.squareSize));
}

int squareAt(const BoardGeometry& geometry, const int x, const int y, const bool whiteAtBottom) {
  const int size = geometry.squareSize * 8;
  if (geometry.squareSize <= 0 || x < geometry.originX || x >= geometry.originX + size || y < geometry.originY ||
      y >= geometry.originY + size) {
    return -1;
  }
  const int column = (x - geometry.originX) / geometry.squareSize;
  const int row = (y - geometry.originY) / geometry.squareSize;
  const int file = whiteAtBottom ? column : 7 - column;
  const int rank = whiteAtBottom ? 7 - row : row;
  return rank * 8 + file;
}

}  // namespace lichessui
