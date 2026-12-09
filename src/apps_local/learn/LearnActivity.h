#pragma once

// LEARN: named decks of cards, studied Knowt-style in rounds (multiple choice,
// written, true or false, flip cards) until each card is learned, with the
// place and each deck's settings saved, and cards added, edited and deleted on
// the device.
//
// Decks are /learn/<name>.tsv, one "term<TAB>definition" per line, which is
// what Quizlet and Knowt export. LearnStore has the files; the design is
// docs/superpowers/specs/2026-12-01-learn-v3-design.md.
//
// The split every app here uses: LearnCore is the rules, LearnScreens lays
// out, LearnKeyboard is the keyboard's pages, and this file keeps what needs
// hardware: the card, input and panel.

#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "../ui/ToyboxKeyboard.h"
#include "../ui/ToyboxScreen.h"
#include "LearnCore.h"
#include "LearnKeyboard.h"
#include "LearnStore.h"
#include "../wallet/WalletCore.h"

class LearnActivity final : public Activity {
 public:
  LearnActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Learn", renderer, mappedInput) {}
  ~LearnActivity() override = default;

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
  // A Bluetooth keyboard types answers, cards and names, and answers questions (HwKeyboard.h).
  bool acceptsTyping() const override { return true; }
  bool onTypedKey(const bleturner::TypedKey& key) override;

 private:
  enum class View : uint8_t { DeckList, Deck, Settings, Study, Cards, Editor, Name, Confirm };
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

  // --- Settings ---------------------------------------------------------
  void changeSetting(int id);
  void stepGoal(int step);
  void settingsChanged(bool goalLowered);

  // --- Studying ---------------------------------------------------------
  void startStudy();
  void saveStudy();
  void resetQuestion();
  void choose(int option);
  void answerTrueFalse(bool saysTrue);
  void flip();
  void selfGrade(bool gotIt);
  void submitTyped();
  void overrideMiss();
  // Pays the answer just graded into the shared wallet (wallet/WalletStore.h).
  void pay();
  // pay()'s copy of the wallet: a member, because it is too big for the stack.
  wallet::Wallet wallet_;
  void advance();
  void nextRound();
  void leaveStudy();
  void peek(int option);
  void closePeek();

  // --- Cards ------------------------------------------------------------
  void openEditor(int index);
  void saveCard();
  void deleteCardConfirmed();
  bool editorDirty() const;
  bool nameDirty() const;

  // --- Input ------------------------------------------------------------
  // The Back and Confirm buttons, shared with a keyboard's Escape and Enter. Each takes RenderLock.
  void pressBack();
  void pressConfirm();
  learn::KeyScreen keyScreen() const;
  // The text field taking typing on this view and its byte limit; null when none.
  std::string* focusedText(size_t& limit);
  // OK on a text field: grade the answer, move to the definition, save the card, or take the name.
  void submitField();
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
  const char* deckNotice = "";

  std::string deckName;
  learnstore::LoadedDeck deck;
  learn::Settings settings;
  bool settingsRefused = false;
  learn::Progress progress;
  bool hasProgress = false;
  std::vector<int> studyCards;   // deck indices of the unique cards
  std::vector<uint64_t> prints;  // their fingerprints

  learn::Study study;
  bool answered = false;
  bool lastCorrect = false;
  bool showSpelling = false;
  bool flipped = false;
  // A wrong written answer with re-type on: retypeNext until RE-TYPE is
  // tapped (so I WAS RIGHT can come first), then retyping until it matches.
  bool retypeNext = false;
  bool retyping = false;
  int chosen = -1;
  // A multiple-choice answer held down and shown whole; -1 when none is.
  int peekOption = -1;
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

  learnkb::KeyboardState kb;
  // A Bluetooth keyboard has typed on the current link: written questions hide the on-screen keyboard.
  hwkb::Presence keyboardPresence;
  // With the on-screen keyboard hidden, the accent page was asked for (the "ÁÉ" key).
  bool accentsOpen = false;
  toybox::Interactions interactions;
  bool interactionsReady = false;
  toybox::SearchKeyboardTable keyboardTable;
};
