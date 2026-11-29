#pragma once

// QUIZ screens: free functions over a model, no renderer and no storage.

#include "../ui/ToyboxScreen.h"
#include "QuizCore.h"

namespace quizui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionChoose = 600,
  ActionNext = 601,
  ActionAgain = 602,
  ActionKey = 603,
};

enum class View : uint8_t { Choice, Written, Done };

struct QuizModel {
  View view = View::Choice;
  const char* prompt = "";
  const char* options[quiz::kChoices] = {"", "", "", ""};
  int optionCount = 0;
  int correctOption = -1;
  // Set once the current question has been answered and the verdict is shown.
  bool answered = false;
  bool correct = false;
  int chosen = -1;
  const char* typed = "";
  const char* answer = "";
  int learned = 0;
  int total = 0;
  int answeredCount = 0;
  int answeredRight = 0;
  // Top of the keyboard while one is up, so the page ends above it; 0 when
  // there is none.
  int16_t keyboardTop = 0;
};

void buildQuiz(toybox::Screen& screen, const QuizModel& model);

}  // namespace quizui
