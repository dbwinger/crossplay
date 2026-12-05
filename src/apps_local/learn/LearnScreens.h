#pragma once

// LEARN screens: free functions over a model, no renderer and no storage.

#include "../ui/ToyboxScreen.h"
#include "LearnCore.h"

namespace learnui {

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
  ActionTrue = 630,
  ActionFalse = 631,
  ActionFlip = 632,
  ActionGotIt = 633,
  ActionStillLearning = 634,
  ActionOverride = 635,
  ActionNextRound = 636,
  ActionClosePeek = 637,
  ActionAccents = 638,
  ActionSettings = 640,
  ActionSetting = 641,
  ActionGoalStep = 642,
};

// Rows per page. The panel is always 480x800 portrait on the devices this
// fork builds for, so a fixed count is what the activity and the screens agree
// on; host-tests/ui checks each fits.
constexpr int kDeckRowsPerPage = 8;
constexpr int kCardRowsPerPage = 6;

// --- Text that fits -------------------------------------------------------------

// Rebinds the BODY slot to a real font id. The activity's binder calls
// GfxRendererTarget::setFont; a test's swaps a fake target's metrics.
struct FontBinder {
  void* ctx = nullptr;
  void (*bind)(void* ctx, int gfxFontId) = nullptr;
};

// The cuts card text may take, largest first, and the one BODY goes back to.
struct FitLadder {
  const int* fonts = nullptr;
  int count = 0;
  int restore = 0;
  FontBinder binder;
};

// Draws `text` centered vertically in `box`, word-wrapped, in the largest
// rung that holds all of it. Only at the smallest is it cut, at a word (or,
// for one long token, a character) boundary with an ellipsis. Returns the
// rung used; BODY is rebound to `ladder.restore` afterwards.
int fitText(fui::DrawTarget& target, const FitLadder& ladder, fui::Rect box, const char* text, fui::TextAlign align);

// The largest rung at which each of `texts` fits `width` in `maxLines`
// lines, or the smallest when none does. BODY is restored afterwards.
int fitAll(fui::DrawTarget& target, const FitLadder& ladder, const char* const* texts, int count, int16_t width,
           int maxLines);

// --- Studying ------------------------------------------------------------------

enum class View : uint8_t { Choice, Written, TrueFalse, Flip, Recap, Finish };

constexpr int kMaxRecapRows = 20;

struct RecapRow {
  const char* text = "";
  int mc = 0;
  int written = 0;
  bool learned = false;     // before this round
  bool learnedNow = false;  // during this round
};

struct StudyModel {
  View view = View::Choice;
  const char* prompt = "";
  // The right answer: shown after a miss, on a false true-or-false pair and on
  // the back of a flip card.
  const char* answer = "";
  const char* options[learn::kChoices] = {"", "", "", ""};
  int optionCount = 0;
  int correctOption = -1;
  int chosen = -1;
  const char* candidate = "";  // TrueFalse
  bool candidateTrue = false;
  bool flipped = false;  // Flip
  // Set once the current question has been answered and the verdict is shown.
  bool answered = false;
  bool correct = false;
  // A typed answer accepted only by folding accents: show the right spelling.
  bool showSpelling = false;
  // Written, after a miss with re-type on: type the answer before going on.
  bool retyping = false;
  bool canOverride = false;
  const char* typed = "";
  // What the question asks for, above the answer area: "PICK THE TERM".
  const char* asking = "";
  // A multiple-choice answer held down to be read whole; "" when none is.
  const char* peek = "";
  // The button after a verdict: NEXT, or RE-TYPE when re-typing comes first.
  const char* nextLabel = "NEXT";
  // A Bluetooth keyboard is typing and the on-screen keyboard is hidden: offer the accent page (the
  // button face is ASCII only, so it says ACCENTS rather than ÁÉ).
  bool accentKey = false;
  int learned = 0;
  int total = 0;
  int roundNumber = 0;
  int roundPos = 0;
  int roundSize = 0;
  int streak = 0;
  // Recap
  RecapRow recap[kMaxRecapRows];
  int recapCount = 0;
  int firstTry = 0;
  int mcGoal = 15;
  int writtenGoal = 7;
  // Finish
  int answeredCount = 0;
  int right = 0;
  int rounds = 0;
  int bestStreak = 0;
  // Top of the keyboard while one is up, so the page ends above it; 0 when
  // there is none.
  int16_t keyboardTop = 0;
};

// Card text goes through `ladder`; everything else is the device's own words.
void buildStudy(toybox::Screen& screen, const StudyModel& model, const FitLadder& ladder);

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
  // A line above the list when something about the folders needs saying.
  const char* notice = "";
  // False while the folders could not be set up: nothing may write a deck.
  bool canCreate = true;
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
    const char* progress = "";  // "9/15  3/7", or LEARNED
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

// --- Settings ---------------------------------------------------------------------

// One row each, reported as ActionSetting with the id as its value.
enum class SettingId : uint8_t {
  Choice,
  Written,
  TrueFalse,
  Flip,
  AnswerWith,
  RoundLength,
  Shuffle,
  Smart,
  Retype,
  Override,
};
// ActionGoalStep values.
enum GoalStep : int16_t { McDown = 0, McUp = 1, WrittenDown = 2, WrittenUp = 3 };

struct SettingsModel {
  learn::Settings settings;
  const char* deckName = "";
  // The last tap tried to turn off the only question type left.
  bool refused = false;
};

void buildSettings(toybox::Screen& screen, const SettingsModel& model);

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

}  // namespace learnui
