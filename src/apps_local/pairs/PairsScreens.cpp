#include "PairsScreens.h"

#include <FreeInkUIIcon.h>

#include <cstdio>

#include "PairsEmoji.h"

namespace pairsui {

namespace {

constexpr int kCardGap = 10;
constexpr uint8_t kCorner = 10;

fui::Paint ink() { return fui::Paint::solid(fui::Color::Black); }
fui::Paint paper() { return fui::Paint::solid(fui::Color::White); }

fui::Rect rect(const int x, const int y, const int width, const int height) {
  return fui::makeRect(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(width),
                       static_cast<int16_t>(height));
}

fui::TextStyle textStyle(const fui::FontId font, const fui::TextAlign align) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  return style;
}

// The back every card shares: black, with a dotted panel inside a white rule,
// so a face-down card is the darkest thing on the board and a turned one
// stands out from across the room.
void drawBack(fui::DrawTarget& target, const fui::Rect& box) {
  target.fill(box, ink(), kCorner);
  const fui::Rect panel = box.inset(fui::Insets{8, 8, 8, 8});
  target.fill(panel, fui::Paint::dither(fui::Color::DarkGray), 4);
  target.stroke(panel, paper(), 2, 4);
}

// A turned card: the emoji on white. The card of a move in progress gets a
// heavy frame; a pair already found gets a light one, so the eye goes to what
// is still in play.
void drawFace(fui::DrawTarget& target, const fui::Rect& box, const uint8_t face, const bool open) {
  target.fill(box, paper(), kCorner);
  target.stroke(box, ink(), open ? 4 : 1, kCorner);
  if (face >= pairs::kEmojiCount) return;
  int side = pairs::kEmojiSize;
  const int room = (box.width < box.height ? box.width : box.height) - 12;
  if (room < side) side = room;
  target.bitmap(rect(box.x + (box.width - side) / 2, box.y + (box.height - side) / 2, side, side),
                fui::bitmapFromIcon(pairs::kEmoji[face]), fui::BitmapMode::Stretch, ink());
}

void statusLine(toybox::Screen& screen, const PlayModel& model) {
  const pairs::Game& game = model.game;
  char text[64];
  if (pairs::won(game)) {
    std::snprintf(text, sizeof(text), model.newBest ? "%u MOVES. NEW BEST!" : "%u MOVES. BEST %u",
                  static_cast<unsigned>(game.moves), static_cast<unsigned>(model.best));
  } else if (pairs::missShowing(game)) {
    std::snprintf(text, sizeof(text), "NO MATCH. TAP TO GO ON");
  } else if (model.best > 0) {
    std::snprintf(text, sizeof(text), "MOVES %u   FOUND %u/%d   BEST %u", static_cast<unsigned>(game.moves),
                  static_cast<unsigned>(game.found), pairs::kPairs, static_cast<unsigned>(model.best));
  } else {
    std::snprintf(text, sizeof(text), "MOVES %u   FOUND %u/%d", static_cast<unsigned>(game.moves),
                  static_cast<unsigned>(game.found), pairs::kPairs);
  }
  const fui::Rect line = screen.takeTop(toybox::kTileCut.lineHeight + 4, toybox::kGutter);
  screen.target().text(line, text, textStyle(toybox::kTileFont, fui::TextAlign::Center));
}

}  // namespace

int faceCount() { return pairs::kEmojiCount; }

void buildPlay(toybox::Screen& screen, const PlayModel& model) {
  const pairs::Game& game = model.game;
  fui::HeaderProps header;
  header.title = pairs::won(game) ? "ALL PAIRS FOUND" : "PAIRS";
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  statusLine(screen, model);

  const fui::Rect strip = screen.takeBottom(toybox::kRowHeight, toybox::kGutter);
  fui::ButtonProps again;
  again.label = pairs::won(game) ? "PLAY AGAIN" : "NEW GAME";
  again.action = ActionNewGame;
  if (!pairs::won(game)) again.styles = toybox::rowStyles();
  screen.button(again, strip);

  const fui::Rect area = screen.body();
  const int cardWidth = (area.width - (pairs::kColumns - 1) * kCardGap) / pairs::kColumns;
  const int cardHeight = (area.height - (pairs::kRows - 1) * kCardGap) / pairs::kRows;
  const int boardWidth = cardWidth * pairs::kColumns + (pairs::kColumns - 1) * kCardGap;
  const int boardHeight = cardHeight * pairs::kRows + (pairs::kRows - 1) * kCardGap;
  const int left = area.x + (area.width - boardWidth) / 2;
  const int top = area.y + (area.height - boardHeight) / 2;

  auto& target = screen.target();
  for (int i = 0; i < pairs::kCards; ++i) {
    const int column = i % pairs::kColumns;
    const int row = i / pairs::kColumns;
    const fui::Rect box =
        rect(left + column * (cardWidth + kCardGap), top + row * (cardHeight + kCardGap), cardWidth, cardHeight);
    switch (game.side[i]) {
      case pairs::Side::Down:
        drawBack(target, box);
        break;
      case pairs::Side::Up:
        drawFace(target, box, game.face[i], true);
        break;
      case pairs::Side::Matched:
        drawFace(target, box, game.face[i], false);
        break;
    }
    screen.frame().hit(box, ActionCard, static_cast<int16_t>(i));
  }
}

}  // namespace pairsui
