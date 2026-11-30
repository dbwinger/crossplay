#pragma once

// QUIZ: named decks of cards, each studied Knowt-style (multiple choice, then
// a typed answer, until every card is learned) with its place saved, and
// cards added, edited and deleted on the device.
//
// Decks are /quiz/<name>.tsv, one "term<TAB>definition" per line, which is
// what Quizlet and Knowt export. QuizStore has the files; the design is
// docs/superpowers/specs/2026-11-29-quiz-v2-decks-design.md.
//
// The three-way split every app here uses: QuizCore is the rules, QuizScreens
// lays out, QuizKeyboard is the keyboard's pages, and this file keeps what
// needs hardware: the card, input and panel.

#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "../ui/ToyboxKeyboard.h"
#include "../ui/ToyboxScreen.h"
#include "QuizCore.h"
#include "QuizKeyboard.h"
#include "QuizStore.h"

class QuizActivity final : public Activity {
 public:
  QuizActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Quiz", renderer, mappedInput) {}
  ~QuizActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;
  // Typing on e-ink is slow; the idle timer must not throw it away.
  bool preventAutoSleep() override;
  // The home gesture asks before an unsaved card or name is thrown away.
  bool handleHomeGesture() override;

 private:
  enum class View : uint8_t { DeckList, Deck, Study, Cards, Editor, Name, Confirm };
  enum class Pending : uint8_t { None, DeleteDeck, DeleteCard, DiscardEdit, DiscardName };

  // --- Decks ------------------------------------------------------------
  void refreshDeckList();
  void computeVisibleCounts();
  void openDeck(const std::string& name);
  void rebuildPrints();
  // Keeps the saved place in step after the deck's cards changed.
  void reconcileProgress();
  void startNewDeck();
  void startRename();
  void submitName();
  void deleteDeckConfirmed();

  // --- Studying ---------------------------------------------------------
  void startStudy();
  void saveStudy();
  void choose(int option);
  void submitTyped();
  void advance();
  const quiz::Card& studyCard(int studyIndex) const;

  // --- Cards ------------------------------------------------------------
  void openEditor(int index);
  void saveCard();
  void deleteCardConfirmed();
  bool editorDirty() const;
  bool nameDirty() const;

  // --- Input ------------------------------------------------------------
  void back();
  void ask(Pending what, const std::string& question, const char* confirmLabel);
  void confirmed();
  void routeAction(int action, int value);
  void handleKey(int value);
  void turnPage(int delta);
  bool keyboardVisible() const;
  void show(View next);

  View view = View::DeckList;

  std::vector<std::string> decks;
  std::vector<std::string> deckCounts;  // "learned/total" per deck, "" until computed
  bool countsDirty = false;             // the visible page's counts still to read, in loop()
  int deckPage = 0;

  std::string deckName;
  quizstore::LoadedDeck deck;
  quiz::Progress progress;
  bool hasProgress = false;
  std::vector<int> studyCards;   // deck indices of the unique cards
  std::vector<uint64_t> prints;  // their fingerprints

  quiz::Session session;
  bool answered = false;
  bool lastCorrect = false;
  bool showSpelling = false;
  int chosen = -1;
  std::string typed;

  int cardsPage = 0;

  int editIndex = -1;  // -1 while adding
  std::string editTerm;
  std::string editDefinition;
  std::string originalTerm;
  std::string originalDefinition;
  int editFocus = 0;
  bool termMissing = false;
  bool definitionMissing = false;
  const char* editError = "";

  bool renaming = false;
  std::string nameText;
  std::string originalName;
  std::string nameError;

  Pending pending = Pending::None;
  View confirmReturn = View::DeckList;
  std::string confirmQuestion;
  const char* confirmLabel = "";

  quizkb::KeyboardState kb;
  toybox::Interactions interactions;
  bool interactionsReady = false;
  toybox::SearchKeyboardTable keyboardTable;
};
