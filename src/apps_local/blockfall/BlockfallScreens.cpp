#include "BlockfallScreens.h"

#include <FreeInkUIIcon.h>

#include <cstdio>

#include "../ui/ToyboxIcons.h"

namespace blockui {

namespace {

namespace bf = blockfall;

// The side column beside the well: NEXT, then the numbers. Wide enough for a
// six-digit score in the UI cut.
constexpr int16_t kSideMinWidth = 124;
constexpr int16_t kPreviewCell = 22;

fui::Paint ink() { return fui::Paint::solid(fui::Color::Black); }
fui::Paint paper() { return fui::Paint::solid(fui::Color::White); }

// One settled or falling cell. Each kind has its own texture, because a 1-bit
// panel has no colours to tell seven pieces apart and a well of identical black
// squares hides the shapes that made it.
void drawBlock(toybox::Screen& screen, const fui::Rect& cell, const uint8_t kind) {
  auto& target = screen.target();
  const fui::Rect box = cell.inset(fui::Insets{1, 1, 1, 1});
  const int16_t third = static_cast<int16_t>(box.width / 3);
  const fui::Rect centre = box.inset(fui::Insets{third, third, third, third});
  switch (kind) {
    case bf::I:
      target.fill(box, ink());
      break;
    case bf::O:
      target.fill(box, fui::Paint::dither(fui::Color::DarkGray));
      target.stroke(box, ink(), 2);
      break;
    case bf::T:
      target.fill(box, fui::Paint::dither(fui::Color::LightGray));
      target.stroke(box, ink(), 2);
      break;
    case bf::S:
      target.fill(box, paper());
      target.stroke(box, ink(), 2);
      target.fill(centre, ink());
      break;
    case bf::Z:
      target.fill(box, ink());
      target.fill(centre, paper());
      break;
    case bf::J:
      target.fill(box, fui::Paint::dither(fui::Color::DarkGray));
      target.stroke(box, ink(), 2);
      target.fill(centre, paper());
      break;
    default:  // L
      target.fill(box, paper());
      target.stroke(box, ink(), 2);
      target.stroke(box.inset(fui::Insets{5, 5, 5, 5}), ink(), 2);
      break;
  }
}

// Where the outline of the landing spot goes: a thin frame, so the eye reads it
// as a promise rather than a piece.
void drawGhost(toybox::Screen& screen, const fui::Rect& cell) {
  screen.target().stroke(cell.inset(fui::Insets{3, 3, 3, 3}), ink(), 1);
}

struct WellLayout {
  fui::Rect well;  // the cells, inside the frame
  int16_t cell = 0;
  fui::Rect side;
};

// The largest square cell that fits both the height and the width left after
// the side column, with the frame drawn outside the cells.
WellLayout layoutWell(const fui::Rect& area) {
  WellLayout layout;
  const int16_t byHeight = static_cast<int16_t>((area.height - 2 * toybox::kRule) / bf::kRows);
  const int16_t byWidth =
      static_cast<int16_t>((area.width - kSideMinWidth - toybox::kGutter - 2 * toybox::kRule) / bf::kColumns);
  layout.cell = byHeight < byWidth ? byHeight : byWidth;
  const int16_t wellWidth = static_cast<int16_t>(layout.cell * bf::kColumns);
  const int16_t wellHeight = static_cast<int16_t>(layout.cell * bf::kRows);
  layout.well = fui::makeRect(static_cast<int16_t>(area.x + toybox::kRule),
                              static_cast<int16_t>(area.y + toybox::kRule), wellWidth, wellHeight);
  const int16_t sideX = static_cast<int16_t>(layout.well.right() + toybox::kRule + toybox::kGutter);
  layout.side = fui::makeRect(sideX, area.y, static_cast<int16_t>(area.right() - sideX), wellHeight);
  return layout;
}

fui::Rect cellRect(const fui::Rect& well, const int16_t cell, const int column, const int row) {
  return fui::makeRect(static_cast<int16_t>(well.x + column * cell), static_cast<int16_t>(well.y + row * cell), cell,
                       cell);
}

void drawWell(toybox::Screen& screen, const fui::Rect& well, const int16_t cell,
              const uint8_t (&cells)[bf::kRows][bf::kColumns], const int frameWidth) {
  const fui::Rect frame = fui::makeRect(
      static_cast<int16_t>(well.x - frameWidth), static_cast<int16_t>(well.y - frameWidth),
      static_cast<int16_t>(well.width + 2 * frameWidth), static_cast<int16_t>(well.height + 2 * frameWidth));
  screen.target().stroke(frame, ink(), static_cast<uint8_t>(frameWidth));
  for (int row = 0; row < bf::kRows; ++row) {
    for (int column = 0; column < bf::kColumns; ++column) {
      const uint8_t value = cells[row][column];
      if (value != 0) drawBlock(screen, cellRect(well, cell, column, row), static_cast<uint8_t>(value - 1));
    }
  }
}

void drawPiece(toybox::Screen& screen, const fui::Rect& well, const int16_t cell, const bf::Piece& piece) {
  int xs[bf::kCellsPerPiece];
  int ys[bf::kCellsPerPiece];
  bf::cellsOf(piece.kind, piece.rotation, xs, ys);
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    const int row = piece.y + ys[i];
    if (row < 0) continue;
    drawBlock(screen, cellRect(well, cell, piece.x + xs[i], row), piece.kind);
  }
}

void drawGhostPiece(toybox::Screen& screen, const fui::Rect& well, const int16_t cell, const bf::Game& game) {
  const int ghost = bf::ghostY(game);
  if (ghost == game.current.y) return;
  int xs[bf::kCellsPerPiece];
  int ys[bf::kCellsPerPiece];
  bf::cellsOf(game.current.kind, game.current.rotation, xs, ys);
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    const int row = ghost + ys[i];
    if (row < 0) continue;
    drawGhost(screen, cellRect(well, cell, game.current.x + xs[i], row));
  }
}

// The next piece, centred in a four-cell box by its own drawn extent rather
// than by its rotation box, so the long piece and the square both sit centred.
void drawPreview(toybox::Screen& screen, const fui::Rect& box, const uint8_t kind) {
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
  const int16_t width = static_cast<int16_t>((maxX - minX + 1) * kPreviewCell);
  const int16_t height = static_cast<int16_t>((maxY - minY + 1) * kPreviewCell);
  const int16_t left = static_cast<int16_t>(box.x + (box.width - width) / 2);
  const int16_t top = static_cast<int16_t>(box.y + (box.height - height) / 2);
  for (int i = 0; i < bf::kCellsPerPiece; ++i) {
    drawBlock(screen,
              fui::makeRect(static_cast<int16_t>(left + (xs[i] - minX) * kPreviewCell),
                            static_cast<int16_t>(top + (ys[i] - minY) * kPreviewCell), kPreviewCell, kPreviewCell),
              kind);
  }
}

// A small caption over a number, the two stacked at `y`. Returns the y below.
int16_t statBlock(toybox::Screen& screen, const fui::Rect& side, const int16_t y, const char* label,
                  const char* value) {
  fui::TextStyle caption;
  caption.font = toybox::kTileFont;
  caption.align = fui::TextAlign::Left;
  screen.target().text(fui::makeRect(side.x, y, side.width, toybox::kTileCut.lineHeight), label, caption);
  fui::TextStyle number;
  number.font = toybox::kUiFont;
  number.align = fui::TextAlign::Left;
  const int16_t numberY = static_cast<int16_t>(y + toybox::kTileCut.lineHeight);
  screen.target().text(fui::makeRect(side.x, numberY, side.width, toybox::kUiCut.lineHeight), value, number);
  return static_cast<int16_t>(numberY + toybox::kUiCut.lineHeight + toybox::kGutter);
}

void drawSide(toybox::Screen& screen, const fui::Rect& side, const PlayModel& model) {
  fui::TextStyle caption;
  caption.font = toybox::kTileFont;
  caption.align = fui::TextAlign::Left;
  screen.target().text(fui::makeRect(side.x, side.y, side.width, toybox::kTileCut.lineHeight), "NEXT", caption);
  const int16_t boxSide = static_cast<int16_t>(kPreviewCell * 4 + 12);
  const fui::Rect box =
      fui::makeRect(side.x, static_cast<int16_t>(side.y + toybox::kTileCut.lineHeight + 4), boxSide, boxSide);
  screen.target().stroke(box, ink(), 2);
  drawPreview(screen, box, model.game.next);

  char value[16];
  int16_t y = static_cast<int16_t>(box.bottom() + toybox::kGutter * 2);
  std::snprintf(value, sizeof(value), "%lu", static_cast<unsigned long>(model.game.score));
  y = statBlock(screen, side, y, "SCORE", value);
  std::snprintf(value, sizeof(value), "%u", static_cast<unsigned>(model.game.lines));
  y = statBlock(screen, side, y, "LINES", value);
  std::snprintf(value, sizeof(value), "%u", static_cast<unsigned>(model.game.level));
  y = statBlock(screen, side, y, "LEVEL", value);
  const uint32_t best = model.game.score > model.best ? model.game.score : model.best;
  std::snprintf(value, sizeof(value), "%lu", static_cast<unsigned long>(best));
  statBlock(screen, side, y, "BEST", value);
}

// Four controls across the bottom, each a quarter of the width, their hit
// bands meeting in the middle of each gap so no tap between two falls dead.
void controlStrip(toybox::Screen& screen) {
  const fui::Rect strip = screen.takeBottom(toybox::kRowHeight, toybox::kGutter);
  struct Control {
    fui::ActionId action;
    const freeink::Icon* icon;
  };
  const Control controls[] = {
      {ActionLeft, &icon_blockfall_left_32},
      {ActionRotate, &icon_blockfall_rotate_32},
      {ActionRight, &icon_blockfall_right_32},
      {ActionDrop, &icon_blockfall_drop_32},
  };
  constexpr int kCount = static_cast<int>(sizeof(controls) / sizeof(controls[0]));
  const int16_t gap = toybox::kGutter;
  const int16_t width = static_cast<int16_t>((strip.width - gap * (kCount - 1)) / kCount);
  for (int i = 0; i < kCount; ++i) {
    fui::ButtonProps button;
    button.icon = fui::bitmapFromIcon(*controls[i].icon);
    button.iconSize = 40;
    button.action = controls[i].action;
    const int16_t half = static_cast<int16_t>(gap / 2);
    button.hitPadding = fui::Insets{toybox::kGutter, i == kCount - 1 ? int16_t{0} : half, 0,
                                    i == 0 ? int16_t{0} : static_cast<int16_t>(gap - half)};
    screen.button(button,
                  fui::makeRect(static_cast<int16_t>(strip.x + i * (width + gap)), strip.y, width, strip.height));
  }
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

}  // namespace

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  fui::HeaderProps header;
  header.title = "BLOCKFALL";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kBodyGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  char record[48];
  std::snprintf(record, sizeof(record), "BEST %lu   %u LINES", static_cast<unsigned long>(model.record.best),
                static_cast<unsigned>(model.record.bestLines));
  const fui::Rect line = screen.takeTop(26);
  fui::TextStyle small;
  small.font = toybox::kTileFont;
  small.align = fui::TextAlign::Left;
  screen.target().text(line, record, small);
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

  fui::TextStyle caption;
  caption.font = toybox::kTileFont;
  caption.align = fui::TextAlign::Center;
  caption.maxLines = 3;
  const int16_t captionHeight = static_cast<int16_t>(toybox::kTileCut.lineHeight * 3);

  if (!model.record.hasLast) {
    fui::TextStyle body;
    body.font = toybox::kBodyFont;
    body.align = fui::TextAlign::Center;
    body.maxLines = 6;
    screen.target().text(room,
                         "FILL A ROW AND IT CLEARS. LET THE STACK REACH THE TOP AND IT IS OVER. "
                         "THE ARROWS MOVE, THE CIRCLE TURNS, THE BAR DROPS.",
                         body);
    return;
  }

  const int16_t wellRoom = static_cast<int16_t>(room.height - captionHeight - toybox::kGutter - 2 * toybox::kRule);
  int16_t cell = static_cast<int16_t>(wellRoom / bf::kRows);
  if (cell > 20) cell = 20;
  const int16_t width = static_cast<int16_t>(cell * bf::kColumns);
  const int16_t height = static_cast<int16_t>(cell * bf::kRows);
  const fui::Rect well = fui::makeRect(static_cast<int16_t>(room.x + (room.width - width) / 2),
                                       static_cast<int16_t>(room.y + toybox::kRule), width, height);
  drawWell(screen, well, cell, model.record.lastWell, 2);

  char last[40];
  std::snprintf(last, sizeof(last), "LAST GAME: %lu", static_cast<unsigned long>(model.record.lastScore));
  screen.target().text(fui::makeRect(room.x, static_cast<int16_t>(well.bottom() + toybox::kRule + toybox::kGutter),
                                     room.width, toybox::kTileCut.lineHeight),
                       last, caption);
}

void buildPlay(toybox::Screen& screen, const PlayModel& model) {
  const bool finished = bf::over(model.game);
  fui::HeaderProps header;
  header.title = finished ? "GAME OVER" : "BLOCKFALL";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  if (finished) {
    endStrip(screen);
  } else {
    controlStrip(screen);
  }

  const WellLayout layout = layoutWell(screen.body());
  drawWell(screen, layout.well, layout.cell, model.game.well, toybox::kRule);
  if (!finished) {
    drawGhostPiece(screen, layout.well, layout.cell, model.game);
    drawPiece(screen, layout.well, layout.cell, model.game.current);
  }
  drawSide(screen, layout.side, model);
}

}  // namespace blockui
