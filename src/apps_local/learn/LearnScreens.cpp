#include "LearnScreens.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace learnui {
namespace {

constexpr int16_t kLabelHeight = 30;
constexpr int16_t kLineHeight = 40;
constexpr int16_t kFieldHeight = 60;
constexpr int16_t kBarHeight = 8;
constexpr int16_t kBorder = 2;
constexpr int16_t kCardPad = 14;
constexpr int16_t kRecapTitleHeight = 66;

void toyboxChrome(toybox::Screen& screen, const char* title) {
  fui::HeaderProps header;
  header.title = title;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

fui::TextStyle labelStyle(const fui::TextAlign align = fui::TextAlign::Left) {
  fui::TextStyle style;
  style.font = toybox::kSmallFont;
  style.align = align;
  return style;
}

fui::TextStyle readingStyle(const int16_t height, const fui::TextAlign align = fui::TextAlign::Left) {
  fui::TextStyle style;
  style.font = toybox::kBodyFont;
  style.align = align;
  const int lines = height / kLineHeight;
  style.maxLines = static_cast<uint8_t>(lines < 1 ? 1 : lines);
  return style;
}

void outline(toybox::Screen& screen, const fui::Rect& r, const int16_t w) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  screen.target().fill(fui::makeRect(r.x, r.y, r.width, w), ink);
  screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.bottom() - w), r.width, w), ink);
  screen.target().fill(fui::makeRect(r.x, r.y, w, r.height), ink);
  screen.target().fill(fui::makeRect(static_cast<int16_t>(r.right() - w), r.y, w, r.height), ink);
}

fui::Rect inset(const fui::Rect& r, const int16_t pad) {
  return fui::makeRect(static_cast<int16_t>(r.x + pad), static_cast<int16_t>(r.y + pad),
                       static_cast<int16_t>(r.width - pad * 2), static_cast<int16_t>(r.height - pad * 2));
}

void bindRung(const FitLadder& ladder, const int font) {
  if (ladder.binder.bind != nullptr) ladder.binder.bind(ladder.binder.ctx, font);
}

// Whole lines of the bound BODY cut that fit `height`; 0 when not even one does.
int linesIn(const fui::DrawTarget& target, const int16_t height) {
  constexpr int kMaxLines = 16;  // the SDK's own layout cap
  const int16_t line = target.lineHeight(fui::FONT_SLOT_BODY);
  const int lines = line > 0 ? height / line : 1;
  return lines > kMaxLines ? kMaxLines : lines;
}

int atLeastOne(const int lines) { return lines < 1 ? 1 : lines; }

// Every space-separated word is no wider than `width`. fitLines lets a word
// that is too wide sit alone on a line and still reports the whole text as
// laid out; the SDK then breaks that word mid-word, so a cut has to check.
bool wordsFit(const fui::DrawTarget& target, const char* text, const int16_t width, const fui::TextStyle& style) {
  std::string word;
  for (const char* p = text;; ++p) {
    if (*p == ' ' || *p == '\0') {
      if (!word.empty() && target.measureText(style.font, word.c_str(), style).width > width) return false;
      word.clear();
      if (*p == '\0') return true;
    } else {
      word += *p;
    }
  }
}

// The whole of `text` lays out in `lines` lines of `width`, no word broken.
bool holdsWhole(const fui::DrawTarget& target, const char* text, const int16_t width, const int lines,
                const fui::TextStyle& style) {
  return lines > 0 && toybox::fitLines(target, text, width, lines, style) == text &&
         wordsFit(target, text, width, style);
}

// fitLines cuts a single long token byte by byte; never leave half a
// character in front of the ellipsis.
std::string wholeCharacters(std::string fitted, const char* original) {
  static constexpr char kDots[] = "...";
  constexpr size_t kDotsLen = sizeof(kDots) - 1;
  if (fitted == original || fitted.size() < kDotsLen ||
      fitted.compare(fitted.size() - kDotsLen, kDotsLen, kDots) != 0) {
    return fitted;
  }
  std::string kept = fitted.substr(0, fitted.size() - kDotsLen);
  size_t lead = kept.size();
  while (lead > 0 && (static_cast<unsigned char>(kept[lead - 1]) & 0xC0) == 0x80) --lead;
  if (lead > 0) {
    const auto c = static_cast<unsigned char>(kept[lead - 1]);
    const size_t need = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
    if (kept.size() - (lead - 1) < need) kept.resize(lead - 1);
  }
  return kept + kDots;
}

}  // namespace

int fitText(fui::DrawTarget& target, const FitLadder& ladder, const fui::Rect box, const char* text,
            const fui::TextAlign align) {
  fui::TextStyle style;
  style.font = fui::FONT_SLOT_BODY;
  style.align = align;
  if (text == nullptr) text = "";
  int chosen = ladder.count > 0 ? ladder.count - 1 : 0;
  std::string shown = text;
  for (int i = 0; i < ladder.count; ++i) {
    bindRung(ladder, ladder.fonts[i]);
    const int lines = linesIn(target, box.height);
    const bool last = i == ladder.count - 1;
    if (lines == 0 && !last) continue;
    style.maxLines = static_cast<uint8_t>(atLeastOne(lines));
    const std::string fitted = toybox::fitLines(target, text, box.width, style.maxLines, style);
    if (holdsWhole(target, text, box.width, lines, style) || last) {
      chosen = i;
      shown = wholeCharacters(fitted, text);
      break;
    }
  }
  if (ladder.count == 0) style.maxLines = static_cast<uint8_t>(atLeastOne(linesIn(target, box.height)));
  const fui::Size size = fui::measureWrappedText(target, shown.c_str(), style, box.width);
  const int16_t height = size.height < box.height ? size.height : box.height;
  const fui::Rect block{box.x, static_cast<int16_t>(box.y + (box.height - height) / 2), box.width, height};
  target.text(block, shown.c_str(), style);
  bindRung(ladder, ladder.restore);
  return chosen;
}

int fitAll(fui::DrawTarget& target, const FitLadder& ladder, const char* const* texts, const int count,
           const int16_t width, const int maxLines) {
  fui::TextStyle style;
  style.font = fui::FONT_SLOT_BODY;
  style.maxLines = static_cast<uint8_t>(maxLines < 1 ? 1 : maxLines);
  int chosen = ladder.count > 0 ? ladder.count - 1 : 0;
  for (int i = 0; i < ladder.count; ++i) {
    bindRung(ladder, ladder.fonts[i]);
    bool all = true;
    for (int k = 0; k < count && all; ++k) {
      const char* t = texts[k] == nullptr ? "" : texts[k];
      all = holdsWhole(target, t, width, style.maxLines, style);
    }
    if (all) {
      chosen = i;
      break;
    }
  }
  bindRung(ladder, ladder.restore);
  return chosen;
}

namespace {

constexpr int16_t kMarkSize = 44;
constexpr int kMaxMarks = 9;
constexpr int16_t kCardRowHeight = 72;

fui::ButtonProps controlButton(toybox::Screen& screen, const char* label, const fui::ActionId action,
                               const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  button.text = toybox::buttonText(screen.theme());
  return button;
}

void stackedButton(toybox::Screen& screen, const char* label, const fui::ActionId action) {
  screen.button(controlButton(screen, label, action), screen.takeTop(toybox::kPillHeight, toybox::kGutter));
}

// Two buttons side by side across `band`, each registering the rect it draws.
void buttonPair(toybox::Screen& screen, const fui::Rect& band, const fui::ButtonProps& left,
                const fui::ButtonProps& right) {
  const int16_t half = static_cast<int16_t>((band.width - toybox::kGutter) / 2);
  screen.button(left, fui::makeRect(band.x, band.y, half, band.height));
  screen.button(right, fui::makeRect(static_cast<int16_t>(band.right() - half), band.y, half, band.height));
}

// Numbered page marks, the shelf's way: the page you are on drawn as an
// outline, the others as buttons that go straight to their page. Past
// kMaxMarks, a back/forward pair around "page/count" instead.
void pageMarks(toybox::Screen& screen, const int page, const int pageCount) {
  if (pageCount <= 1) return;
  const fui::Rect band = screen.takeBottom(kMarkSize, toybox::kGutter);
  char label[12];
  if (pageCount > kMaxMarks) {
    const int16_t w = static_cast<int16_t>(kMarkSize * 2);
    const int16_t x = static_cast<int16_t>(band.x + (band.width - w * 3) / 2);
    if (page > 0) {
      screen.button(controlButton(screen, "<", ActionPage, static_cast<int16_t>(page - 1)),
                    fui::makeRect(x, band.y, w, band.height));
    }
    snprintf(label, sizeof(label), "%d/%d", page + 1, pageCount);
    screen.target().text(fui::makeRect(static_cast<int16_t>(x + w), band.y, w, band.height), label,
                         labelStyle(fui::TextAlign::Center));
    if (page + 1 < pageCount) {
      screen.button(controlButton(screen, ">", ActionPage, static_cast<int16_t>(page + 1)),
                    fui::makeRect(static_cast<int16_t>(x + w * 2), band.y, w, band.height));
    }
    return;
  }
  const int16_t step = static_cast<int16_t>(kMarkSize + toybox::kGutter / 2);
  int16_t x = static_cast<int16_t>(band.x + (band.width - (step * pageCount - toybox::kGutter / 2)) / 2);
  for (int p = 0; p < pageCount; ++p, x = static_cast<int16_t>(x + step)) {
    const fui::Rect mark = fui::makeRect(x, band.y, kMarkSize, kMarkSize);
    snprintf(label, sizeof(label), "%d", p + 1);
    if (p == page) {
      outline(screen, mark, kBorder);
      screen.target().text(inset(mark, 6), label, labelStyle(fui::TextAlign::Center));
    } else {
      screen.button(controlButton(screen, label, ActionPage, static_cast<int16_t>(p)), mark);
    }
  }
}

// A text field: an outlined box, heavier when it has the cursor, which is
// drawn as a trailing underscore. Tapping it reports `action`.
void textField(toybox::Screen& screen, const fui::Rect& box, const char* text, const bool focused,
               const fui::ActionId action) {
  outline(screen, box, focused ? toybox::kFrame : kBorder);
  char shown[learn::kMaxDefinitionBytes + 2];
  snprintf(shown, sizeof(shown), focused ? "%s_" : "%s", text);
  const fui::Rect inner = inset(box, 10);
  screen.target().text(inner, shown, readingStyle(inner.height));
  if (action != fui::NO_ACTION) screen.frame().hit(box, action);
}

// Ends the page above the keyboard.
void reserveKeyboard(toybox::Screen& screen, const int16_t keyboardTop) {
  if (keyboardTop <= 0) return;
  const int16_t below = static_cast<int16_t>(screen.body().bottom() - keyboardTop);
  if (below > 0) screen.takeBottom(below, toybox::kGutter);
}

void lineOfText(toybox::Screen& screen, const char* text, const fui::TextStyle& style, const int16_t height) {
  screen.target().text(screen.takeTop(height, toybox::kGutter / 2), text, style);
}

}  // namespace

namespace {

// Options are sized to fit in three lines where they can, and may take a
// fourth before anything is cut.
constexpr int kOptionLines = 3;
constexpr int kMaxOptionLines = 4;
constexpr int16_t kMinPrompt = 100;
constexpr int16_t kOptionPad = 8;
constexpr int16_t kOptionGap = 6;
constexpr int16_t kAnswerHeight = 70;
constexpr int16_t kTypedHeight = 100;
constexpr int16_t kRecapRowMax = 44;
constexpr int16_t kRecapCountWidth = 112;
constexpr int kBurstRays = 16;

void bindAt(const FitLadder& ladder, const int rung) {
  if (rung >= 0 && rung < ladder.count) bindRung(ladder, ladder.fonts[rung]);
}

fui::TextStyle cardStyle(const fui::TextAlign align, const fui::Color color, const int lines) {
  fui::TextStyle style;
  style.font = fui::FONT_SLOT_BODY;
  style.align = align;
  style.color = color;
  style.maxLines = static_cast<uint8_t>(lines < 1 ? 1 : lines);
  return style;
}

// Card text at a rung already chosen (for options that must share one size),
// wrapped to at most `maxLines`, centered vertically in `box`.
// True when it had to cut the text short.
bool drawAtRung(fui::DrawTarget& target, const FitLadder& ladder, const int rung, const fui::Rect box, const char* text,
                const fui::TextAlign align, const fui::Color color, const int maxLines) {
  bindAt(ladder, rung);
  const int fit = atLeastOne(linesIn(target, box.height));
  fui::TextStyle style = cardStyle(align, color, fit < maxLines ? fit : maxLines);
  const std::string shown = wholeCharacters(toybox::fitLines(target, text, box.width, style.maxLines, style), text);
  const fui::Size size = fui::measureWrappedText(target, shown.c_str(), style, box.width);
  const int16_t height = size.height < box.height ? size.height : box.height;
  target.text(fui::Rect{box.x, static_cast<int16_t>(box.y + (box.height - height) / 2), box.width, height},
              shown.c_str(), style);
  const bool cut = shown != text || !wordsFit(target, text, box.width, style);
  bindRung(ladder, ladder.restore);
  return cut;
}

int16_t wrappedHeight(fui::DrawTarget& target, const FitLadder& ladder, const int rung, const char* text,
                      const int16_t width, const int maxLines) {
  bindAt(ladder, rung);
  const fui::TextStyle style = cardStyle(fui::TextAlign::Center, fui::Color::Black, maxLines);
  const int16_t height = fui::measureWrappedText(target, text, style, width).height;
  bindRung(ladder, ladder.restore);
  return height;
}

// What is being typed. It starts a size down from the largest, so the first
// few letters do not shrink under the finger as a word grows; once even the
// smallest cannot hold it, the start gives way so the end (where the cursor
// is) stays in view.
void drawTyped(fui::DrawTarget& target, const FitLadder& ladder, const fui::Rect box, const std::string& text) {
  for (int i = ladder.count > 1 ? 1 : 0; i < ladder.count; ++i) {
    bindRung(ladder, ladder.fonts[i]);
    const int lines = linesIn(target, box.height);
    const fui::TextStyle style = cardStyle(fui::TextAlign::Left, fui::Color::Black, lines);
    if (holdsWhole(target, text.c_str(), box.width, lines, style)) {
      bindRung(ladder, ladder.restore);
      drawAtRung(target, ladder, i, box, text.c_str(), fui::TextAlign::Left, fui::Color::Black, style.maxLines);
      return;
    }
  }
  const int last = ladder.count - 1;
  bindAt(ladder, last);
  const fui::TextStyle style =
      cardStyle(fui::TextAlign::Left, fui::Color::Black, atLeastOne(linesIn(target, box.height)));
  std::string tail = text;
  while (!tail.empty()) {
    const std::string shown = "..." + tail;
    if (toybox::fitLines(target, shown.c_str(), box.width, style.maxLines, style) == shown) break;
    const size_t space = tail.find(' ');
    tail = space == std::string::npos ? tail.substr(1) : tail.substr(space + 1);
    while (!tail.empty() && (static_cast<unsigned char>(tail[0]) & 0xC0) == 0x80) tail.erase(0, 1);
  }
  bindRung(ladder, ladder.restore);
  drawAtRung(target, ladder, last, box, ("..." + tail).c_str(), fui::TextAlign::Left, fui::Color::Black,
             style.maxLines);
}

void footerButton(toybox::Screen& screen, const char* label, const fui::ActionId action) {
  screen.button(controlButton(screen, label, action), screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
}

void footerPair(toybox::Screen& screen, const char* left, const fui::ActionId leftAction, const char* right,
                const fui::ActionId rightAction) {
  buttonPair(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), controlButton(screen, left, leftAction),
             controlButton(screen, right, rightAction));
}

void deckBar(toybox::Screen& screen, const int learned, const int total, const int16_t space) {
  const fui::Rect bar = screen.takeTop(kBarHeight, space);
  outline(screen, bar, 1);
  if (total > 0 && learned > 0) {
    const int16_t filled = static_cast<int16_t>(bar.width * learned / total);
    screen.target().fill(fui::makeRect(bar.x, bar.y, filled, bar.height), fui::Paint::solid(fui::Color::Black));
  }
}

void drawProgress(toybox::Screen& screen, const StudyModel& m) {
  const fui::Rect line = screen.takeTop(kLabelHeight, 4);
  char left[40];
  snprintf(left, sizeof(left), "ROUND %d: %d OF %d", m.roundNumber, m.roundPos, m.roundSize);
  screen.target().text(line, left, labelStyle());
  constexpr int kShowStreakFrom = 3;
  if (m.streak >= kShowStreakFrom) {
    char right[24];
    snprintf(right, sizeof(right), "STREAK %d", m.streak);
    screen.target().text(line, right, labelStyle(fui::TextAlign::Right));
  }
  deckBar(screen, m.learned, m.total, toybox::kGutter);
}

const char* verdictText(const StudyModel& m, const char* asking, char* buf, const size_t size) {
  if (!m.answered) return m.asking[0] ? m.asking : asking;
  constexpr int kMilestone = 10;
  if (m.correct && m.streak > 0 && m.streak % kMilestone == 0) {
    snprintf(buf, size, "STREAK %d!", m.streak);
    return buf;
  }
  return m.correct ? "CORRECT" : "NOT QUITE";
}

void verdictLine(toybox::Screen& screen, const StudyModel& m, const char* asking) {
  char buf[24];
  screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter), verdictText(m, asking, buf, sizeof(buf)),
                       labelStyle());
}

void promptCard(toybox::Screen& screen, const FitLadder& ladder, const fui::Rect& card, const char* text) {
  outline(screen, card, kBorder);
  fitText(screen.target(), ladder, inset(card, kCardPad), text, fui::TextAlign::Center);
}

// The right answer under a label, above whatever sits below it.
void answerBlock(toybox::Screen& screen, const FitLadder& ladder, const char* label, const char* answer) {
  fitText(screen.target(), ladder, screen.takeBottom(kAnswerHeight, toybox::kGutter), answer, fui::TextAlign::Left);
  screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter / 2), label, labelStyle());
}

void buildChoice(toybox::Screen& screen, const StudyModel& m, const FitLadder& ladder) {
  drawProgress(screen, m);
  if (m.answered) footerButton(screen, "NEXT", ActionNext);

  const fui::Rect body = screen.body();
  const int16_t width = static_cast<int16_t>(body.width - kOptionPad * 2);
  const int n = m.optionCount < learn::kChoices ? m.optionCount : learn::kChoices;
  // The prompt always keeps room for a line of card text. Options step down a
  // size to make room, and only when even the smallest cannot hold them in
  // the space left are they cut short.
  const int16_t budget = static_cast<int16_t>(body.height - kLabelHeight - toybox::kGutter - kMinPrompt);
  int rung = fitAll(screen.target(), ladder, m.options, n, width, kOptionLines);
  int lines = kMaxOptionLines;
  int16_t heights[learn::kChoices] = {};
  const auto measure = [&]() {
    int total = 0;
    for (int i = 0; i < n; ++i) {
      const int16_t text = wrappedHeight(screen.target(), ladder, rung, m.options[i], width, lines);
      const int16_t h = static_cast<int16_t>(text + kOptionPad * 2);
      heights[i] = h < toybox::kRowHeight ? static_cast<int16_t>(toybox::kRowHeight) : h;
      total += heights[i] + kOptionGap;
    }
    return total;
  };
  while (measure() > budget && rung < ladder.count - 1) ++rung;
  if (n > 0 && measure() > budget) {
    bindAt(ladder, rung);
    const int16_t line = screen.target().lineHeight(fui::FONT_SLOT_BODY);
    bindRung(ladder, ladder.restore);
    const int each = budget / n - kOptionGap - kOptionPad * 2;
    lines = line > 0 && each / line > 1 ? each / line : 1;
    measure();
  }

  // Bottom-up, so option 0 lands on top.
  bool cut = false;
  for (int i = n - 1; i >= 0; --i) {
    const fui::Rect slot = screen.takeBottom(heights[i], kOptionGap);
    const fui::Rect text = inset(slot, kOptionPad);
    const bool right = i == m.correctOption || (m.correct && i == m.chosen);
    if (m.answered && right) {
      screen.target().fill(slot, fui::Paint::solid(fui::Color::Black));
      cut = drawAtRung(screen.target(), ladder, rung, text, m.options[i], fui::TextAlign::Center, fui::Color::White,
                       lines) ||
            cut;
      continue;
    }
    // Once answered the rest are outlines, the wrong pick a heavy one, and
    // none are tappable.
    outline(screen, slot, m.answered ? (i == m.chosen ? static_cast<int16_t>(toybox::kFrame) : 1) : kBorder);
    cut = drawAtRung(screen.target(), ladder, rung, text, m.options[i], fui::TextAlign::Center, fui::Color::Black,
                     lines) ||
          cut;
    // Registered answered or not: a hold reads the whole answer either way,
    // and the activity ignores a tap on an answered question.
    screen.frame().hit(slot, ActionChoose, static_cast<int16_t>(i));
  }
  const fui::Rect verdict = screen.takeBottom(kLabelHeight, toybox::kGutter);
  char buf[24];
  screen.target().text(verdict, verdictText(m, "PICK ONE", buf, sizeof(buf)), labelStyle());
  if (cut) screen.target().text(verdict, "HOLD TO READ", labelStyle(fui::TextAlign::Right));
  promptCard(screen, ladder, screen.body(), m.prompt);
}

void buildWritten(toybox::Screen& screen, const StudyModel& m, const FitLadder& ladder) {
  drawProgress(screen, m);
  if (m.keyboardTop > 0) {
    reserveKeyboard(screen, m.keyboardTop);
  } else if (m.accentKey && (!m.answered || m.retyping)) {
    footerButton(screen, "ACCENTS", ActionAccents);
  } else if (m.answered && m.canOverride) {
    footerPair(screen, "I WAS RIGHT", ActionOverride, m.nextLabel, ActionNext);
  } else if (m.answered) {
    footerButton(screen, m.nextLabel, ActionNext);
  }

  if (m.retyping) {
    answerBlock(screen, ladder, "THE ANSWER", m.answer);
  } else if (m.answered && (!m.correct || m.showSpelling)) {
    answerBlock(screen, ladder, m.correct ? "SPELLED" : "THE ANSWER", m.answer);
  }

  const fui::Rect field = screen.takeBottom(kTypedHeight, toybox::kGutter);
  outline(screen, field, kBorder);
  std::string typed = m.typed;
  if (!m.answered || m.retyping) typed += "_";
  drawTyped(screen.target(), ladder, inset(field, 10), typed);

  if (m.retyping) {
    screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter), "TYPE IT CORRECTLY", labelStyle());
  } else {
    verdictLine(screen, m, "TYPE THE ANSWER");
  }
  promptCard(screen, ladder, screen.body(), m.prompt);
}

void buildTrueFalse(toybox::Screen& screen, const StudyModel& m, const FitLadder& ladder) {
  drawProgress(screen, m);
  if (m.answered) {
    footerButton(screen, "NEXT", ActionNext);
  } else {
    footerPair(screen, "FALSE", ActionFalse, "TRUE", ActionTrue);
  }
  if (m.answered && !m.candidateTrue) answerBlock(screen, ladder, "THE ANSWER", m.answer);
  verdictLine(screen, m, "DOES IT MATCH?");
  const fui::Rect body = screen.body();
  const fui::Rect candidate = screen.takeBottom(static_cast<int16_t>(body.height * 2 / 5), toybox::kGutter);
  outline(screen, candidate, 1);
  fitText(screen.target(), ladder, inset(candidate, kCardPad), m.candidate, fui::TextAlign::Center);
  promptCard(screen, ladder, screen.body(), m.prompt);
}

void buildFlip(toybox::Screen& screen, const StudyModel& m, const FitLadder& ladder) {
  drawProgress(screen, m);
  if (m.answered) {
    footerButton(screen, "NEXT", ActionNext);
  } else if (m.flipped) {
    footerPair(screen, "STILL LEARNING", ActionStillLearning, "GOT IT", ActionGotIt);
  } else {
    footerButton(screen, "FLIP", ActionFlip);
  }
  verdictLine(screen, m, m.flipped ? "DID YOU KNOW IT?" : "TAP THE CARD TO FLIP");
  const fui::Rect card = screen.body();
  outline(screen, card, kBorder);
  const fui::Rect inner = inset(card, kCardPad);
  if (!m.flipped) {
    fitText(screen.target(), ladder, inner, m.prompt, fui::TextAlign::Center);
    if (!m.answered) screen.frame().hit(card, ActionFlip);
    return;
  }
  const int16_t half = static_cast<int16_t>(inner.height / 2);
  fitText(screen.target(), ladder, fui::Rect{inner.x, inner.y, inner.width, static_cast<int16_t>(half - kCardPad)},
          m.prompt, fui::TextAlign::Center);
  screen.target().fill(fui::makeRect(inner.x, static_cast<int16_t>(inner.y + half), inner.width, 1),
                       fui::Paint::solid(fui::Color::Black));
  fitText(screen.target(), ladder,
          fui::Rect{inner.x, static_cast<int16_t>(inner.y + half + kCardPad), inner.width,
                    static_cast<int16_t>(inner.height - half - kCardPad)},
          m.answer, fui::TextAlign::Center);
}

void buildRecap(toybox::Screen& screen, const StudyModel& m, const FitLadder& ladder) {
  footerPair(screen, "DONE", ActionBackToDeck, "NEXT ROUND", ActionNextRound);
  char line[48];
  snprintf(line, sizeof(line), "ROUND %d", m.roundNumber);
  fui::TextStyle title;
  title.font = toybox::kDisplayFont;
  lineOfText(screen, line, title, kRecapTitleHeight);
  snprintf(line, sizeof(line), "%d OF %d RIGHT FIRST TRY", m.firstTry, m.roundSize);
  lineOfText(screen, line, labelStyle(), kLabelHeight);
  snprintf(line, sizeof(line), "%d OF %d LEARNED", m.learned, m.total);
  lineOfText(screen, line, labelStyle(), kLabelHeight);
  deckBar(screen, m.learned, m.total, toybox::kGutter * 2);

  const int count = m.recapCount < kMaxRecapRows ? m.recapCount : kMaxRecapRows;
  if (count <= 0) return;
  const fui::Rect area = screen.body();
  const int fitsOne = area.height / kRecapRowMax;
  const int columns = count > fitsOne ? 2 : 1;
  const int perColumn = (count + columns - 1) / columns;
  int16_t rowHeight = static_cast<int16_t>(area.height / perColumn);
  if (rowHeight > kRecapRowMax) rowHeight = kRecapRowMax;
  const int16_t columnWidth = static_cast<int16_t>((area.width - (columns - 1) * toybox::kGutter) / columns);
  const int rung = ladder.count - 1;
  for (int i = 0; i < count; ++i) {
    const RecapRow& row = m.recap[i];
    const int16_t x = static_cast<int16_t>(area.x + (i / perColumn) * (columnWidth + toybox::kGutter));
    const int16_t y = static_cast<int16_t>(area.y + (i % perColumn) * rowHeight);
    char counts[24];
    if (row.learnedNow) {
      snprintf(counts, sizeof(counts), "LEARNED!");
    } else if (row.learned) {
      snprintf(counts, sizeof(counts), "LEARNED");
    } else {
      snprintf(counts, sizeof(counts), "%d/%d  %d/%d", row.mc, m.mcGoal, row.written, m.writtenGoal);
    }
    const fui::Rect countBox{static_cast<int16_t>(x + columnWidth - kRecapCountWidth), y, kRecapCountWidth, rowHeight};
    screen.target().text(countBox, counts, labelStyle(fui::TextAlign::Right));
    drawAtRung(screen.target(), ladder, rung,
               fui::Rect{x, y, static_cast<int16_t>(columnWidth - kRecapCountWidth - toybox::kGutter / 2), rowHeight},
               row.text, fui::TextAlign::Left, fui::Color::Black, 1);
  }
}

void buildFinish(toybox::Screen& screen, const StudyModel& m) {
  footerPair(screen, "DONE", ActionBackToDeck, "RESTART", ActionRestart);
  const fui::Rect body = screen.body();
  const int16_t cx = static_cast<int16_t>(body.x + body.width / 2);
  const int16_t cy = static_cast<int16_t>(body.y + body.height / 3);

  // A static burst around the headline: e-ink has no confetti, but it has ink.
  // Rays sit between the compass points and skip the two flanks, where they
  // would run into the words.
  const int16_t innerX = static_cast<int16_t>(body.width * 2 / 5);
  const int16_t outerX = static_cast<int16_t>(body.width / 2 - 4);
  constexpr int16_t kInnerY = 58;
  constexpr int16_t kOuterY = 130;
  constexpr double kFlank = 0.35;  // |sin| below this would cross the headline
  for (int k = 0; k < kBurstRays; ++k) {
    const double angle = 2.0 * 3.14159265358979 * (k + 0.5) / kBurstRays;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    if (std::fabs(s) < kFlank) continue;
    const fui::Point from{static_cast<int16_t>(cx + c * innerX), static_cast<int16_t>(cy + s * kInnerY)};
    const fui::Point to{static_cast<int16_t>(cx + c * outerX), static_cast<int16_t>(cy + s * kOuterY)};
    screen.target().line(from, to, static_cast<uint8_t>(k % 2 == 0 ? 4 : 2), fui::Paint::solid(fui::Color::Black));
  }
  fui::TextStyle big;
  big.font = toybox::kDisplayFont;
  big.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(body.x, static_cast<int16_t>(cy - 32), body.width, 64), "DECK LEARNED", big);

  char line[64];
  int16_t y = static_cast<int16_t>(cy + kOuterY + toybox::kGutter * 2);
  const auto stat = [&](const char* text) {
    screen.target().text(fui::makeRect(body.x, y, body.width, kLabelHeight), text, labelStyle(fui::TextAlign::Center));
    y = static_cast<int16_t>(y + kLabelHeight + toybox::kGutter / 2);
  };
  snprintf(line, sizeof(line), "%d CARDS IN %d ROUNDS", m.total, m.rounds);
  stat(line);
  const int percent = m.answeredCount > 0 ? m.right * 100 / m.answeredCount : 0;
  snprintf(line, sizeof(line), "%d ANSWERS, %d%% RIGHT", m.answeredCount, percent);
  stat(line);
  snprintf(line, sizeof(line), "BEST STREAK %d", m.bestStreak);
  stat(line);
}

// One answer, whole, over the question. Any tap closes it.
void buildPeek(toybox::Screen& screen, const StudyModel& m, const FitLadder& ladder) {
  footerButton(screen, "CLOSE", ActionClosePeek);
  lineOfText(screen, "THE WHOLE ANSWER", labelStyle(), kLabelHeight);
  const fui::Rect card = screen.body();
  outline(screen, card, kBorder);
  fitText(screen.target(), ladder, inset(card, kCardPad), m.peek, fui::TextAlign::Center);
  screen.frame().hit(card, ActionClosePeek);
}

}  // namespace

void buildStudy(toybox::Screen& screen, const StudyModel& model, const FitLadder& ladder) {
  toyboxChrome(screen, "LEARN");
  if (model.peek != nullptr && model.peek[0] != '\0') {
    buildPeek(screen, model, ladder);
    return;
  }
  switch (model.view) {
    case View::Choice:
      buildChoice(screen, model, ladder);
      break;
    case View::Written:
      buildWritten(screen, model, ladder);
      break;
    case View::TrueFalse:
      buildTrueFalse(screen, model, ladder);
      break;
    case View::Flip:
      buildFlip(screen, model, ladder);
      break;
    case View::Recap:
      buildRecap(screen, model, ladder);
      break;
    case View::Finish:
      buildFinish(screen, model);
      break;
  }
}

void buildDeckList(toybox::Screen& screen, const DeckListModel& model) {
  toyboxChrome(screen, "LEARN");
  if (model.canCreate) {
    screen.button(controlButton(screen, "NEW DECK", ActionNewDeck),
                  screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  }
  if (model.notice && model.notice[0]) lineOfText(screen, model.notice, labelStyle(), kLabelHeight);
  pageMarks(screen, model.page, model.pageCount);

  fui::ListItem rows[kDeckRowsPerPage] = {};
  const int count = model.rowCount < kDeckRowsPerPage ? model.rowCount : kDeckRowsPerPage;
  for (int i = 0; i < count; ++i) {
    rows[i].label = model.rows[i].name;
    rows[i].value = model.rows[i].count;
    rows[i].actionValue = static_cast<int16_t>(model.firstIndex + i);
  }
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.action = ActionOpenDeck;
  screen.list(list);
}

void buildDeck(toybox::Screen& screen, const DeckModel& model) {
  toyboxChrome(screen, "LEARN");
  lineOfText(screen, model.name, readingStyle(kLineHeight), kLineHeight);

  if (model.total > 0) {
    char line[40];
    snprintf(line, sizeof(line), "%d OF %d LEARNED", model.learned, model.total);
    lineOfText(screen, line, labelStyle(), kLabelHeight);
    const fui::Rect bar = screen.takeTop(kBarHeight, toybox::kGutter * 2);
    outline(screen, bar, 1);
    const int16_t filled = static_cast<int16_t>(bar.width * model.learned / model.total);
    if (filled > 0) {
      screen.target().fill(fui::makeRect(bar.x, bar.y, filled, bar.height), fui::Paint::solid(fui::Color::Black));
    }
  }

  if (model.total == 0) {
    lineOfText(screen, "NO CARDS YET", labelStyle(), kLabelHeight);
  } else if (model.complete) {
    lineOfText(screen, "ALL LEARNED", labelStyle(), kLabelHeight);
    char summary[64];
    snprintf(summary, sizeof(summary), "%d answers, %d right", model.answered, model.right);
    lineOfText(screen, summary, readingStyle(kLineHeight), kLineHeight);
    stackedButton(screen, "RESTART", ActionRestart);
  } else {
    stackedButton(screen, model.hasProgress ? "CONTINUE" : "STUDY", ActionStudy);
  }
  stackedButton(screen, "CARDS", ActionCards);
  stackedButton(screen, "SETTINGS", ActionSettings);
  if (model.readOnly) {
    lineOfText(screen, "CAN'T EDIT: TOO LARGE TO EDIT HERE", labelStyle(), kLabelHeight);
    return;
  }
  stackedButton(screen, "RENAME", ActionRename);
  stackedButton(screen, "DELETE DECK", ActionDeleteDeck);
}

void buildCardList(toybox::Screen& screen, const CardListModel& model) {
  toyboxChrome(screen, "CARDS");
  lineOfText(screen, model.title, readingStyle(kLineHeight), kLineHeight);
  char count[24];
  snprintf(count, sizeof(count), "%d CARDS", model.total);
  lineOfText(screen, model.readOnly ? "TOO LARGE TO EDIT HERE" : count, labelStyle(), kLabelHeight);

  if (!model.readOnly) {
    screen.button(controlButton(screen, "ADD CARD", ActionAddCard),
                  screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  }
  pageMarks(screen, model.page, model.pageCount);

  if (model.rowCount == 0) {
    lineOfText(screen, "NO CARDS YET", labelStyle(), kLabelHeight);
    return;
  }
  fui::ListItem rows[kCardRowsPerPage] = {};
  const int count2 = model.rowCount < kCardRowsPerPage ? model.rowCount : kCardRowsPerPage;
  for (int i = 0; i < count2; ++i) {
    rows[i].label = model.rows[i].term;
    rows[i].subtitle = model.rows[i].definition;
    rows[i].value = model.rows[i].progress;
    rows[i].actionValue = static_cast<int16_t>(model.firstIndex + i);
  }
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count2);
  list.action = model.readOnly ? fui::NO_ACTION : static_cast<fui::ActionId>(ActionOpenCard);
  list.rowHeight = kCardRowHeight;
  screen.list(list);
}

namespace {

constexpr int16_t kSettingRowHeight = 46;
constexpr int16_t kStepWidth = 52;

const char* onOff(const bool on) { return on ? "ON" : "OFF"; }

const char* answerWithText(const learn::AnswerWith a) {
  switch (a) {
    case learn::AnswerWith::Term:
      return "TERM";
    case learn::AnswerWith::Definition:
      return "DEFINITION";
    case learn::AnswerWith::Both:
      break;
  }
  return "BOTH";
}

// A whole-width row: the label left, the value right, a rule under it, and
// the row itself the button.
void settingRow(toybox::Screen& screen, const char* label, const char* value, const SettingId id) {
  const fui::Rect row = screen.takeTop(kSettingRowHeight, 0);
  const fui::Rect text = inset(row, 4);
  screen.target().text(text, label, labelStyle());
  screen.target().text(text, value, labelStyle(fui::TextAlign::Right));
  screen.target().fill(fui::makeRect(row.x, static_cast<int16_t>(row.bottom() - 1), row.width, 1),
                       fui::Paint::solid(fui::Color::Black));
  screen.frame().hit(row, ActionSetting, static_cast<int16_t>(id));
}

// "-  15  +": the two ends are buttons, the number between them is the goal.
void goalRow(toybox::Screen& screen, const char* label, const int goal, const GoalStep down, const GoalStep up) {
  const fui::Rect row = screen.takeTop(kSettingRowHeight, 0);
  const fui::Rect text = inset(row, 4);
  screen.target().text(text, label, labelStyle());
  const int16_t right = row.right();
  const fui::Rect plus{static_cast<int16_t>(right - kStepWidth), static_cast<int16_t>(row.y + 3), kStepWidth,
                       static_cast<int16_t>(row.height - 6)};
  const fui::Rect number{static_cast<int16_t>(plus.x - kStepWidth), row.y, kStepWidth, row.height};
  const fui::Rect minus{static_cast<int16_t>(number.x - kStepWidth), plus.y, kStepWidth, plus.height};
  screen.button(controlButton(screen, "-", ActionGoalStep, static_cast<int16_t>(down)), minus);
  char digits[8];
  snprintf(digits, sizeof(digits), "%d", goal);
  screen.target().text(inset(number, 4), digits, labelStyle(fui::TextAlign::Center));
  screen.button(controlButton(screen, "+", ActionGoalStep, static_cast<int16_t>(up)), plus);
  screen.target().fill(fui::makeRect(row.x, static_cast<int16_t>(row.bottom() - 1), row.width, 1),
                       fui::Paint::solid(fui::Color::Black));
}

}  // namespace

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  toyboxChrome(screen, "SETTINGS");
  screen.button(controlButton(screen, "DONE", ActionBackToDeck),
                screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  // The warning takes the deck name's line, so the rows below never move.
  if (model.refused) {
    lineOfText(screen, "KEEP AT LEAST ONE TYPE", labelStyle(), kLineHeight);
  } else if (model.deckName && model.deckName[0]) {
    lineOfText(screen, model.deckName, readingStyle(kLineHeight), kLineHeight);
  }
  const learn::Settings& s = model.settings;
  const auto on = [&s](const learn::QType t) { return s.types[static_cast<int>(t)]; };
  settingRow(screen, "MULTIPLE CHOICE", onOff(on(learn::QType::Choice)), SettingId::Choice);
  settingRow(screen, "WRITTEN", onOff(on(learn::QType::Written)), SettingId::Written);
  settingRow(screen, "TRUE OR FALSE", onOff(on(learn::QType::TrueFalse)), SettingId::TrueFalse);
  settingRow(screen, "FLIP CARDS", onOff(on(learn::QType::Flip)), SettingId::Flip);
  settingRow(screen, "ANSWER WITH", answerWithText(s.answerWith), SettingId::AnswerWith);
  char round[8];
  snprintf(round, sizeof(round), "%d", s.roundLength);
  settingRow(screen, "CARDS PER ROUND", round, SettingId::RoundLength);
  settingRow(screen, "SHUFFLE", onOff(s.shuffle), SettingId::Shuffle);
  settingRow(screen, "SMART GRADING", onOff(s.smartGrading), SettingId::Smart);
  settingRow(screen, "RE-TYPE WRONG ANSWERS", onOff(s.retype), SettingId::Retype);
  settingRow(screen, "I WAS RIGHT BUTTON", onOff(s.allowOverride), SettingId::Override);
  goalRow(screen, "MULTIPLE-CHOICE GOAL", s.mcGoal, GoalStep::McDown, GoalStep::McUp);
  goalRow(screen, "WRITTEN GOAL", s.writtenGoal, GoalStep::WrittenDown, GoalStep::WrittenUp);
}

void buildEditor(toybox::Screen& screen, const EditorModel& model) {
  toyboxChrome(screen, model.isNew ? "NEW CARD" : "EDIT CARD");
  reserveKeyboard(screen, model.keyboardTop);

  const fui::Rect buttons = screen.takeBottom(toybox::kPillHeight, toybox::kGutter);
  if (model.isNew) {
    screen.button(controlButton(screen, "SAVE", ActionSave), buttons);
  } else {
    buttonPair(screen, buttons, controlButton(screen, "SAVE", ActionSave),
               controlButton(screen, "DELETE", ActionDeleteCard));
  }

  if (model.error && model.error[0]) {
    screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter / 2), model.error, labelStyle());
  }
  lineOfText(screen, model.termMissing ? "TERM REQUIRED" : "TERM", labelStyle(), kLabelHeight);
  textField(screen, screen.takeTop(kFieldHeight, toybox::kGutter), model.term, model.focus == 0, ActionFocusTerm);
  lineOfText(screen, model.definitionMissing ? "DEFINITION REQUIRED" : "DEFINITION", labelStyle(), kLabelHeight);
  textField(screen, screen.body(), model.definition, model.focus == 1, ActionFocusDefinition);
}

void buildName(toybox::Screen& screen, const NameModel& model) {
  toyboxChrome(screen, model.title);
  reserveKeyboard(screen, model.keyboardTop);
  lineOfText(screen, "NAME", labelStyle(), kLabelHeight);
  textField(screen, screen.takeTop(kFieldHeight, toybox::kGutter), model.name, true, fui::NO_ACTION);
  if (model.error && model.error[0]) lineOfText(screen, model.error, labelStyle(), kLabelHeight);
}

void buildConfirm(toybox::Screen& screen, const ConfirmModel& model) {
  toyboxChrome(screen, "LEARN");
  buttonPair(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter),
             controlButton(screen, "CANCEL", ActionCancel), controlButton(screen, model.confirmLabel, ActionConfirm));
  const fui::Rect body = screen.body();
  const int16_t top = static_cast<int16_t>(body.y + body.height / 3);
  screen.target().text(fui::makeRect(body.x, top, body.width, kLineHeight * 3), model.question,
                       readingStyle(kLineHeight * 3, fui::TextAlign::Center));
}

}  // namespace learnui
