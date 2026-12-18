#include "BlockfallScreens.h"

#include <FreeInkUIIcon.h>

#include <cstdio>

#include "../ui/ToyboxIcons.h"

namespace blockui {

namespace {

namespace bf = blockfall;

fui::Paint ink() { return fui::Paint::solid(fui::Color::Black); }
fui::Paint paper() { return fui::Paint::solid(fui::Color::White); }

fui::Rect rect(const int x, const int y, const int width, const int height) {
  return fui::makeRect(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(width),
                       static_cast<int16_t>(height));
}

// One settled or falling cell: a bevelled tile, lit from the top left, whose
// face is the kind's own texture. A 1-bit panel has no colors to tell seven
// pieces apart, and a well of identical squares hides the shapes that made it.
void drawBlock(fui::DrawTarget& target, const fui::Rect& cell, const uint8_t kind) {
  const fui::Rect box = cell.inset(fui::Insets{1, 1, 1, 1});
  const int bevel = box.width >= 20 ? 3 : 2;
  const fui::Rect face = box.inset(fui::Insets{static_cast<int16_t>(bevel), static_cast<int16_t>(bevel),
                                               static_cast<int16_t>(bevel), static_cast<int16_t>(bevel)});
  const int16_t third = static_cast<int16_t>(face.width / 3);
  const fui::Rect centre = face.inset(fui::Insets{third, third, third, third});

  switch (kind) {
    case bf::I:
      target.fill(box, ink());
      break;
    case bf::O:
      target.fill(box, fui::Paint::dither(fui::Color::DarkGray));
      break;
    case bf::T:
      target.fill(box, fui::Paint::dither(fui::Color::LightGray));
      break;
    case bf::S:
      target.fill(box, paper());
      target.fill(centre, ink());
      break;
    case bf::Z:
      target.fill(box, ink());
      target.fill(centre, paper());
      break;
    case bf::J:
      target.fill(box, fui::Paint::dither(fui::Color::DarkGray));
      target.fill(centre, paper());
      break;
    default:  // L
      target.fill(box, paper());
      target.stroke(centre.inset(fui::Insets{-2, -2, -2, -2}), ink(), 2);
      break;
  }
  target.fill(rect(box.x, box.y, box.width - bevel, bevel), paper());
  target.fill(rect(box.x, box.y, bevel, box.height - bevel), paper());
  target.fill(rect(box.x + bevel, box.bottom() - bevel, box.width - bevel, bevel), ink());
  target.fill(rect(box.right() - bevel, box.y + bevel, bevel, box.height - bevel), ink());
  target.stroke(box, ink(), 1);
}

// The landing spot: four corner ticks per cell, read as a promise rather than a
// piece.
void drawGhost(fui::DrawTarget& target, const fui::Rect& cell) {
  const fui::Rect box = cell.inset(fui::Insets{3, 3, 3, 3});
  const int tick = box.width / 3;
  target.fill(rect(box.x, box.y, tick, 2), ink());
  target.fill(rect(box.x, box.y, 2, tick), ink());
  target.fill(rect(box.right() - tick, box.y, tick, 2), ink());
  target.fill(rect(box.right() - 2, box.y, 2, tick), ink());
  target.fill(rect(box.x, box.bottom() - 2, tick, 2), ink());
  target.fill(rect(box.x, box.bottom() - tick, 2, tick), ink());
  target.fill(rect(box.right() - tick, box.bottom() - 2, tick, 2), ink());
  target.fill(rect(box.right() - 2, box.bottom() - tick, 2, tick), ink());
}

fui::Rect cellRect(const fui::Rect& well, const int16_t cell, const int column, const int row) {
  return rect(well.x + column * cell, well.y + row * cell, cell, cell);
}

// The frame, a dot on every inner grid corner so the columns can be counted
// without lines that would fight the blocks, then what has settled.
void drawWell(fui::DrawTarget& target, const fui::Rect& well, const int16_t cell,
              const uint8_t (&cells)[bf::kRows][bf::kColumns], const int frameWidth, const bool dots) {
  target.stroke(
      rect(well.x - frameWidth, well.y - frameWidth, well.width + 2 * frameWidth, well.height + 2 * frameWidth), ink(),
      static_cast<uint8_t>(frameWidth));
  if (dots) {
    for (int row = 1; row < bf::kRows; ++row) {
      for (int column = 1; column < bf::kColumns; ++column) {
        target.fill(rect(well.x + column * cell - 1, well.y + row * cell - 1, 2, 2), ink());
      }
    }
  }
  for (int row = 0; row < bf::kRows; ++row) {
    for (int column = 0; column < bf::kColumns; ++column) {
      const uint8_t value = cells[row][column];
      if (value != 0) drawBlock(target, cellRect(well, cell, column, row), static_cast<uint8_t>(value - 1));
    }
  }
}

void drawPiece(fui::DrawTarget& target, const fui::Rect& well, const int16_t cell, const bf::Piece& piece) {
  int xs[bf::kCellsPerPiece];
  int ys[bf::kCellsPerPiece];
  bf::cellsOf(piece.kind, piece.rotation, xs, ys);
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    const int row = piece.y + ys[i];
    if (row < 0) continue;
    drawBlock(target, cellRect(well, cell, piece.x + xs[i], row), piece.kind);
  }
}

void drawGhostPiece(fui::DrawTarget& target, const fui::Rect& well, const int16_t cell, const bf::Game& game) {
  const int ghost = bf::ghostY(game);
  if (ghost == game.current.y) return;
  int xs[bf::kCellsPerPiece];
  int ys[bf::kCellsPerPiece];
  bf::cellsOf(game.current.kind, game.current.rotation, xs, ys);
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    const int row = ghost + ys[i];
    if (row < 0) continue;
    drawGhost(target, cellRect(well, cell, game.current.x + xs[i], row));
  }
}

// A kind drawn small and centred in `box` by its own drawn extent rather than
// by its rotation box, so the long piece and the square both sit centred.
void drawPreview(fui::DrawTarget& target, const fui::Rect& box, const uint8_t kind, const int16_t cell) {
  if (kind == bf::kNoPiece) return;
  int xs[bf::kCellsPerPiece];
  int ys[bf::kCellsPerPiece];
  bf::cellsOf(kind, 0, xs, ys);
  int minX = 9, maxX = -1, minY = 9, maxY = -1;
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    minX = xs[i] < minX ? xs[i] : minX;
    maxX = xs[i] > maxX ? xs[i] : maxX;
    minY = ys[i] < minY ? ys[i] : minY;
    maxY = ys[i] > maxY ? ys[i] : maxY;
  }
  const int left = box.x + (box.width - (maxX - minX + 1) * cell) / 2;
  const int top = box.y + (box.height - (maxY - minY + 1) * cell) / 2;
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    drawBlock(target, rect(left + (xs[i] - minX) * cell, top + (ys[i] - minY) * cell, cell, cell), kind);
  }
}

fui::TextStyle textStyle(const fui::FontId font, const fui::TextAlign align) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  return style;
}

// A captioned box holding a small piece: NEXT, or HOLD crossed through while
// the hold is spent. Returns the box.
fui::Rect pieceBox(fui::DrawTarget& target, const int x, const int y, const int side, const char* caption,
                   const uint8_t kind, const int16_t cell, const bool spent) {
  target.text(rect(x, y, side, toybox::kTileCut.lineHeight), caption,
              textStyle(toybox::kTileFont, fui::TextAlign::Left));
  const fui::Rect box = rect(x, y + toybox::kTileCut.lineHeight + 4, side, side);
  target.stroke(box, ink(), 2);
  drawPreview(target, box, kind, cell);
  if (spent) {
    for (int i = 0; i < 3; ++i) {
      target.fill(rect(box.x + 4, box.y + box.height / 2 - 1 + i - 1, box.width - 8, 1), ink());
    }
  }
  return box;
}

// A small caption over a number. Returns the y below.
int statBlock(fui::DrawTarget& target, const int x, const int y, const int width, const char* label,
              const char* value) {
  target.text(rect(x, y, width, toybox::kTileCut.lineHeight), label,
              textStyle(toybox::kTileFont, fui::TextAlign::Left));
  const int numberY = y + toybox::kTileCut.lineHeight;
  target.text(rect(x, numberY, width, toybox::kUiCut.lineHeight), value,
              textStyle(toybox::kUiFont, fui::TextAlign::Left));
  return numberY + toybox::kUiCut.lineHeight + toybox::kGutter;
}

void formatScore(char* out, const size_t size, uint32_t value) {
  char digits[16];
  std::snprintf(digits, sizeof(digits), "%lu", static_cast<unsigned long>(value));
  int length = 0;
  while (digits[length] != '\0') ++length;
  size_t used = 0;
  for (int i = 0; i < length && used + 1 < size; ++i) {
    if (i > 0 && (length - i) % 3 == 0 && used + 2 < size) out[used++] = ',';
    out[used++] = digits[i];
  }
  out[used] = '\0';
}

// What the last piece cleared, in a black tag, until the next piece settles.
void clearCallout(fui::DrawTarget& target, const fui::Rect& area, const bf::Game& game) {
  if (game.lastCleared == 0) return;
  static const char* const kNames[] = {"", "SINGLE", "DOUBLE", "TRIPLE", "FOUR LINES"};
  char text[32];
  std::snprintf(text, sizeof(text), "%s +%lu", kNames[game.lastCleared], static_cast<unsigned long>(game.lastPoints));
  target.fill(area, ink(), 6);
  fui::TextStyle style = textStyle(toybox::kTileFont, fui::TextAlign::Center);
  style.color = fui::Color::White;
  style.maxLines = 2;
  target.text(area.inset(fui::Insets{4, 4, 4, 4}), text, style);
}

void endStrip(toybox::Screen& screen) {
  const fui::Rect strip = screen.takeBottom(toybox::kRowHeight, toybox::kGutter);
  const int16_t gap = toybox::kGutter;
  const int16_t half = static_cast<int16_t>((strip.width - gap) / 2);

  fui::ButtonProps menu;
  menu.label = "MENU";
  menu.action = ActionMenu;
  menu.styles = toybox::rowStyles();
  screen.button(menu, fui::makeRect(strip.x, strip.y, half, strip.height));

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  screen.button(again, fui::makeRect(static_cast<int16_t>(strip.x + half + gap), strip.y, half, strip.height));
}

fui::Paint shade() { return fui::Paint::dither(fui::Color::DarkGray); }

// A control's icon, scaled to `size` and centred on (cx, cy).
void drawIcon(fui::DrawTarget& target, const int cx, const int cy, const freeink::Icon& icon, const int size,
              const fui::Paint& color) {
  target.bitmap(rect(cx - size / 2, cy - size / 2, size, size), fui::bitmapFromIcon(icon), fui::BitmapMode::Stretch,
                color);
}

void hit(toybox::Screen& screen, const fui::Rect& area, const fui::ActionId action) {
  screen.frame().hit(area, action);
}

// A filled circle, as a square with corners rounded all the way.
void disc(fui::DrawTarget& target, const int cx, const int cy, const int diameter, const fui::Paint& paint) {
  target.fill(rect(cx - diameter / 2, cy - diameter / 2, diameter, diameter), paint,
              static_cast<uint8_t>(diameter / 2));
}

// A handheld's face: a cross pad on the left (moves, the drop below and the
// hold above) and two round turn buttons on the right, set on a diagonal.
void controlDeck(toybox::Screen& screen, const bool holdSpent) {
  const fui::Rect deck = screen.takeBottom(136, toybox::kGutter);
  auto& target = screen.target();
  constexpr int kArm = 44;
  const int cx = deck.x + kArm * 3 / 2 + 6;
  const int cy = deck.y + deck.height / 2;

  for (int pass = 0; pass < 2; ++pass) {
    const int o = pass == 0 ? 5 : 0;
    const fui::Paint paint = pass == 0 ? shade() : ink();
    target.fill(rect(cx - kArm * 3 / 2 + o, cy - kArm / 2 + o, kArm * 3, kArm), paint, 8);
    target.fill(rect(cx - kArm / 2 + o, cy - kArm * 3 / 2 + o, kArm, kArm * 3), paint, 8);
  }
  disc(target, cx, cy, 16, shade());
  drawIcon(target, cx - kArm, cy, icon_blockfall_left_32, 30, paper());
  drawIcon(target, cx + kArm, cy, icon_blockfall_right_32, 30, paper());
  drawIcon(target, cx, cy + kArm, icon_blockfall_drop_32, 28, paper());
  drawIcon(target, cx, cy - kArm, icon_blockfall_hold_32, 26, paper());
  if (holdSpent) target.fill(rect(cx - 16, cy - kArm - 1, 32, 3), paper());
  constexpr int kPad = 14;
  hit(screen, rect(cx - kArm * 3 / 2 - kPad, cy - kArm / 2 - kPad, kArm + kPad, kArm + 2 * kPad), ActionLeft);
  hit(screen, rect(cx + kArm / 2, cy - kArm / 2 - kPad, kArm + kPad, kArm + 2 * kPad), ActionRight);
  hit(screen, rect(cx - kArm / 2 - kPad, cy + kArm / 2, kArm + 2 * kPad, kArm + kPad), ActionDrop);
  hit(screen, rect(cx - kArm / 2 - kPad, cy - kArm * 3 / 2 - kPad, kArm + 2 * kPad, kArm + kPad), ActionHold);

  constexpr int kRound = 70;
  const int rightX = deck.right() - kRound / 2 - 6;
  const int leftX = rightX - kRound - 26;
  const struct {
    int x;
    int y;
    fui::ActionId action;
    const freeink::Icon* icon;
  } turns[] = {{leftX, cy + 18, ActionTurnLeft, &icon_blockfall_rotate_left_32},
               {rightX, cy - 18, ActionRotate, &icon_blockfall_rotate_32}};
  for (const auto& turn : turns) {
    disc(target, turn.x + 5, turn.y + 5, kRound, shade());
    disc(target, turn.x, turn.y, kRound, ink());
    target.stroke(rect(turn.x - kRound / 2 + 5, turn.y - kRound / 2 + 5, kRound - 10, kRound - 10), paper(), 2,
                  static_cast<uint8_t>((kRound - 10) / 2));
    drawIcon(target, turn.x, turn.y, *turn.icon, 32, paper());
    hit(screen, rect(turn.x - kRound / 2 - 10, turn.y - kRound / 2 - 10, kRound + 20, kRound + 20), turn.action);
  }
}

}  // namespace

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  fui::HeaderProps header;
  header.title = "BLOCKFALL";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kBodyGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  char best[24];
  formatScore(best, sizeof(best), model.record.best);
  char record[48];
  std::snprintf(record, sizeof(record), "BEST %s   %u LINES", best, static_cast<unsigned>(model.record.bestLines));
  const fui::Rect line = screen.takeTop(26);
  screen.target().text(line, record, textStyle(toybox::kTileFont, fui::TextAlign::Left));
  screen.target().fill(fui::makeRect(line.x, static_cast<int16_t>(line.bottom() + 6), line.width, toybox::kRule),
                       ink());

  fui::ListItem rows[2] = {};
  int count = 0;
  if (model.canResume) {
    rows[count].label = "RESUME";
    rows[count].actionValue = static_cast<int16_t>(MenuRow::Resume);
    ++count;
  }
  rows[count].label = model.canResume ? "NEW GAME" : "PLAY";
  rows[count].actionValue = static_cast<int16_t>(MenuRow::Play);
  ++count;

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = static_cast<int16_t>(content.bottom() - listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  // Between the rule and the doors: the last game's well, or how to play.
  const int16_t areaTop = static_cast<int16_t>(line.bottom() + 6 + toybox::kRule + toybox::kGutter);
  const fui::Rect room =
      fui::makeRect(content.x, areaTop, content.width, static_cast<int16_t>(listTop - areaTop - toybox::kGutter));

  fui::TextStyle caption = textStyle(toybox::kTileFont, fui::TextAlign::Center);
  caption.maxLines = 3;
  const int16_t captionHeight = static_cast<int16_t>(toybox::kTileCut.lineHeight * 3);

  if (!model.record.hasLast) {
    fui::TextStyle body = textStyle(toybox::kBodyFont, fui::TextAlign::Center);
    body.maxLines = 7;
    const char* how =
        "FILL A ROW AND IT CLEARS. THE PAD'S SIDES MOVE, ITS FOOT DROPS AND ITS TOP SETS A PIECE ASIDE. THE ROUND "
        "BUTTONS TURN.";
    screen.target().text(room, how, body);
    return;
  }

  const int16_t wellRoom = static_cast<int16_t>(room.height - captionHeight - toybox::kGutter - 2 * toybox::kRule);
  int16_t cell = static_cast<int16_t>(wellRoom / bf::kRows);
  if (cell > 20) cell = 20;
  const int16_t width = static_cast<int16_t>(cell * bf::kColumns);
  const int16_t height = static_cast<int16_t>(cell * bf::kRows);
  const fui::Rect well = fui::makeRect(static_cast<int16_t>(room.x + (room.width - width) / 2),
                                       static_cast<int16_t>(room.y + toybox::kRule), width, height);
  drawWell(screen.target(), well, cell, model.record.lastWell, 2, false);

  char score[24];
  formatScore(score, sizeof(score), model.record.lastScore);
  char last[40];
  std::snprintf(last, sizeof(last), "LAST GAME: %s", score);
  screen.target().text(fui::makeRect(room.x, static_cast<int16_t>(well.bottom() + toybox::kRule + toybox::kGutter),
                                     room.width, toybox::kTileCut.lineHeight),
                       last, caption);
}

void buildPlay(toybox::Screen& screen, const PlayModel& model) {
  const bool finished = bf::over(model.game);
  fui::HeaderProps header;
  header.title = finished ? "GAME OVER" : "BLOCKFALL";
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});
  if (finished) {
    endStrip(screen);
  } else {
    controlDeck(screen, model.game.holdUsed);
  }

  auto& target = screen.target();
  const fui::Rect area = screen.body();
  constexpr int kSide = 112;
  const int byHeight = (area.height - 2 * toybox::kRule) / bf::kRows;
  const int byWidth = (area.width - kSide - toybox::kGutter - 2 * toybox::kRule) / bf::kColumns;
  const int16_t cell = static_cast<int16_t>(byHeight < byWidth ? byHeight : byWidth);
  const fui::Rect well = rect(area.x + toybox::kRule, area.y + toybox::kRule, cell * bf::kColumns, cell * bf::kRows);
  drawWell(target, well, cell, model.game.well, toybox::kRule, true);
  if (!finished) {
    drawGhostPiece(target, well, cell, model.game);
    drawPiece(target, well, cell, model.game.current);
  }

  const int sideX = well.right() + toybox::kRule + toybox::kGutter;
  const int sideWidth = area.right() - sideX;
  const int boxSide = sideWidth < 92 ? sideWidth : 92;
  fui::Rect box = pieceBox(target, sideX, area.y, boxSide, "NEXT", model.game.next, 18, false);
  box = pieceBox(target, sideX, box.bottom() + toybox::kGutter, boxSide, "HOLD", model.game.hold, 18,
                 model.game.holdUsed);
  char value[24];
  int y = box.bottom() + toybox::kGutter;
  formatScore(value, sizeof(value), model.game.score);
  y = statBlock(target, sideX, y, sideWidth, "SCORE", value);
  std::snprintf(value, sizeof(value), "%u", static_cast<unsigned>(model.game.level));
  y = statBlock(target, sideX, y, sideWidth, "LEVEL", value);
  std::snprintf(value, sizeof(value), "%u", static_cast<unsigned>(model.game.lines));
  y = statBlock(target, sideX, y, sideWidth, "LINES", value);
  clearCallout(target, rect(sideX, y, sideWidth, 56), model.game);
}

}  // namespace blockui
