#pragma once

// QUIZ: a deck of cards asked as multiple choice, then as typed answers, until
// every card has been answered right both ways (QuizCore.h has the order).
//
// The deck is /quiz/deck.tsv on the card, one "term<TAB>definition" per line,
// which is what Quizlet and Knowt export. Without one, a sample deck is used.
//
// The three-way split every app here uses: QuizCore is the rules, QuizScreens
// lays out, and this file keeps what needs hardware: the card, input and panel.

#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "../ui/ToyboxKeyboard.h"
#include "../ui/ToyboxScreen.h"
#include "QuizCore.h"

class QuizActivity final : public Activity {
 public:
  QuizActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Quiz", renderer, mappedInput) {}
  ~QuizActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void loadDeck();
  void restart();
  void choose(int option);
  void submitTyped();
  void advance();
  void handleKey(int value);
  bool keyboardShown() const;
  const freeink::ui::KeyboardLayout& keyboardLayout() const;

  std::vector<quiz::Card> cards;
  quiz::Session session;
  bool answered = false;
  bool lastCorrect = false;
  int chosen = -1;
  std::string typed;
  bool shifted = false;
  bool symbols = false;

  toybox::Interactions interactions;
  bool interactionsReady = false;
  toybox::SearchKeyboardTable keyboardTable;
};
