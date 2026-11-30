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

  if (model.answered && (!model.correct || model.showSpelling)) {
    const fui::Rect answer = screen.takeBottom(kLineHeight, toybox::kGutter);
    screen.target().text(answer, model.answer, readingStyle(kLineHeight));
    screen.target().text(screen.takeBottom(kLabelHeight, toybox::kGutter),
                         model.correct ? "SPELLED" : "THE ANSWER", labelStyle());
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
  footerButton(screen, "BACK TO DECK", ActionBackToDeck);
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
  char shown[quiz::kMaxDefinitionBytes + 2];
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

void buildDeckList(toybox::Screen& screen, const DeckListModel& model) {
  toyboxChrome(screen, "QUIZ");
  screen.button(controlButton(screen, "NEW DECK", ActionNewDeck), screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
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
  toyboxChrome(screen, "QUIZ");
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
    rows[i].actionValue = static_cast<int16_t>(model.firstIndex + i);
  }
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count2);
  list.action = model.readOnly ? fui::NO_ACTION : static_cast<fui::ActionId>(ActionOpenCard);
  list.rowHeight = kCardRowHeight;
  screen.list(list);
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
  toyboxChrome(screen, "QUIZ");
  buttonPair(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter),
             controlButton(screen, "CANCEL", ActionCancel), controlButton(screen, model.confirmLabel, ActionConfirm));
  const fui::Rect body = screen.body();
  const int16_t top = static_cast<int16_t>(body.y + body.height / 3);
  screen.target().text(fui::makeRect(body.x, top, body.width, kLineHeight * 3), model.question,
                       readingStyle(kLineHeight * 3, fui::TextAlign::Center));
}

}  // namespace quizui
