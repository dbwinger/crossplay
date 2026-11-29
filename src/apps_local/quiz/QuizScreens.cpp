#include "QuizScreens.h"

#include <cstdio>

namespace quizui {
namespace {

constexpr int16_t kLabelHeight = 30;
constexpr int16_t kLineHeight = 40;
constexpr int16_t kFieldHeight = 60;
constexpr int16_t kBarHeight = 8;
constexpr int16_t kBorder = 2;
constexpr int16_t kCardPad = 14;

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

void drawProgress(toybox::Screen& screen, const QuizModel& model) {
  char line[40];
  snprintf(line, sizeof(line), "%d OF %d LEARNED", model.learned, model.total);
  screen.target().text(screen.takeTop(kLabelHeight, 4), line, labelStyle());

  const fui::Rect bar = screen.takeTop(kBarHeight, toybox::kGutter);
  outline(screen, bar, 1);
  if (model.total > 0 && model.learned > 0) {
    const int16_t filled = static_cast<int16_t>(bar.width * model.learned / model.total);
    screen.target().fill(fui::makeRect(bar.x, bar.y, filled, bar.height), fui::Paint::solid(fui::Color::Black));
  }
}

void drawPromptCard(toybox::Screen& screen, const fui::Rect& card, const char* prompt) {
  outline(screen, card, kBorder);
  const fui::Rect inner = inset(card, kCardPad);
  screen.target().text(inner, prompt, readingStyle(inner.height, fui::TextAlign::Center));
}

void footerButton(toybox::Screen& screen, const char* label, const fui::ActionId action) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.text = toybox::buttonText(screen.theme());
  screen.button(button, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
}

const char* verdict(const QuizModel& model, const char* asking) {
  if (!model.answered) return asking;
  return model.correct ? "CORRECT" : "NOT QUITE";
}

void buildChoice(toybox::Screen& screen, const QuizModel& model) {
  drawProgress(screen, model);
  if (model.answered) footerButton(screen, "NEXT", ActionNext);

  // Bottom-up, so option 0 lands on top.
  for (int i = model.optionCount - 1; i >= 0; --i) {
    const fui::Rect slot = screen.takeBottom(toybox::kRowHeight, toybox::kGutter);
    // Once answered, only the right option keeps the solid button; the rest
    // become outlines, the one picked wrongly a heavy one, and none are tappable.
    const bool right = i == model.correctOption || (model.correct && i == model.chosen);
    if (model.answered && !right) {
      outline(screen, slot, i == model.chosen ? toybox::kFrame : 1);
      const int16_t textY = static_cast<int16_t>(slot.y + (slot.height - kLineHeight) / 2);
      screen.target().text(fui::makeRect(slot.x, textY, slot.width, kLineHeight), model.options[i],
                           readingStyle(kLineHeight, fui::TextAlign::Center));
      continue;
    }
    fui::ButtonProps option;
    option.label = model.options[i];
    option.action = ActionChoose;
    option.value = static_cast<int16_t>(i);
    screen.button(option, slot);
  }
  screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter), verdict(model, "PICK THE TERM"),
                       labelStyle());
  drawPromptCard(screen, screen.body(), model.prompt);
}

void buildWritten(toybox::Screen& screen, const QuizModel& model) {
  drawProgress(screen, model);
  if (model.keyboardTop > 0) {
    const int16_t below = static_cast<int16_t>(screen.body().bottom() - model.keyboardTop);
    if (below > 0) screen.takeBottom(below, toybox::kGutter);
  } else {
    footerButton(screen, "NEXT", ActionNext);
  }

  if (model.answered && !model.correct) {
    const fui::Rect answer = screen.takeBottom(kLineHeight, toybox::kGutter);
    screen.target().text(answer, model.answer, readingStyle(kLineHeight));
    screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter), "THE ANSWER", labelStyle());
  }

  const fui::Rect field = screen.takeBottom(kFieldHeight, toybox::kGutter);
  outline(screen, field, kBorder);
  char typed[96];
  snprintf(typed, sizeof(typed), model.answered ? "%s" : "%s_", model.typed);
  screen.target().text(inset(field, 10), typed, readingStyle(kLineHeight));

  screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter), verdict(model, "TYPE THE TERM"),
                       labelStyle());
  drawPromptCard(screen, screen.body(), model.prompt);
}

void buildDone(toybox::Screen& screen, const QuizModel& model) {
  footerButton(screen, "AGAIN", ActionAgain);
  const fui::Rect body = screen.body();

  char headline[40];
  snprintf(headline, sizeof(headline), "ALL %d LEARNED", model.total);
  fui::TextStyle big;
  big.font = toybox::kDisplayFont;
  big.align = fui::TextAlign::Center;
  const int16_t top = static_cast<int16_t>(body.y + body.height / 3);
  screen.target().text(fui::makeRect(body.x, top, body.width, 64), headline, big);

  char summary[64];
  snprintf(summary, sizeof(summary), "%d answers, %d right", model.answeredCount, model.answeredRight);
  screen.target().text(fui::makeRect(body.x, static_cast<int16_t>(top + 80), body.width, kLineHeight), summary,
                       readingStyle(kLineHeight, fui::TextAlign::Center));
}

}  // namespace

void buildQuiz(toybox::Screen& screen, const QuizModel& model) {
  toyboxChrome(screen, "QUIZ");
  switch (model.view) {
    case View::Choice:
      buildChoice(screen, model);
      break;
    case View::Written:
      buildWritten(screen, model);
      break;
    case View::Done:
      buildDone(screen, model);
      break;
  }
}

}  // namespace quizui
