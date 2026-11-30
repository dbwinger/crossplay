#pragma once

// QUIZ screens: free functions over a model, no renderer and no storage.

#include "../ui/ToyboxScreen.h"
#include "QuizCore.h"

namespace quizui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionChoose = 600,
  ActionNext = 601,
  ActionBackToDeck = 602,
  ActionKey = 603,
  ActionOpenDeck = 610,
  ActionNewDeck = 611,
  ActionPage = 612,
  ActionStudy = 613,
  ActionRestart = 614,
  ActionCards = 615,
  ActionRename = 616,
  ActionDeleteDeck = 617,
  ActionOpenCard = 618,
  ActionAddCard = 619,
  ActionFocusTerm = 620,
  ActionFocusDefinition = 621,
  ActionSave = 622,
  ActionDeleteCard = 623,
  ActionConfirm = 624,
  ActionCancel = 625,
};

// Rows per page. The panel is always 480x800 portrait on the devices this
// fork builds for, so a fixed count is what the activity and the screens agree
// on; host-tests/ui checks each fits.
constexpr int kDeckRowsPerPage = 8;
constexpr int kCardRowsPerPage = 6;

// --- Studying ------------------------------------------------------------------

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
  // A typed answer accepted only by folding accents: show the right spelling.
  bool showSpelling = false;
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

// --- Decks -----------------------------------------------------------------------

struct DeckListModel {
  struct Row {
    const char* name = "";
    const char* count = "";  // "learned/total", or "" before it is known
  };
  Row rows[kDeckRowsPerPage];
  int rowCount = 0;
  int firstIndex = 0;  // absolute index of rows[0], reported by ActionOpenDeck
  int page = 0;
  int pageCount = 1;
};

void buildDeckList(toybox::Screen& screen, const DeckListModel& model);

struct DeckModel {
  const char* name = "";
  int learned = 0;
  int total = 0;
  bool hasProgress = false;
  bool complete = false;
  bool readOnly = false;
  int answered = 0;
  int right = 0;
};

void buildDeck(toybox::Screen& screen, const DeckModel& model);

// --- Cards -----------------------------------------------------------------------

struct CardListModel {
  struct Row {
    const char* term = "";
    const char* definition = "";
  };
  const char* title = "";
  Row rows[kCardRowsPerPage];
  int rowCount = 0;
  int firstIndex = 0;  // absolute index of rows[0], reported by ActionOpenCard
  int total = 0;
  int page = 0;
  int pageCount = 1;
  bool readOnly = false;
};

void buildCardList(toybox::Screen& screen, const CardListModel& model);

struct EditorModel {
  bool isNew = true;
  const char* term = "";
  const char* definition = "";
  int focus = 0;  // 0 term, 1 definition
  bool termMissing = false;
  bool definitionMissing = false;
  // Why the last SAVE or DELETE did not happen; "" when nothing went wrong.
  const char* error = "";
  int16_t keyboardTop = 0;
};

void buildEditor(toybox::Screen& screen, const EditorModel& model);

struct NameModel {
  const char* title = "NEW DECK";
  const char* name = "";
  const char* error = "";
  int16_t keyboardTop = 0;
};

void buildName(toybox::Screen& screen, const NameModel& model);

struct ConfirmModel {
  const char* question = "";
  const char* confirmLabel = "";
};

void buildConfirm(toybox::Screen& screen, const ConfirmModel& model);

}  // namespace quizui
