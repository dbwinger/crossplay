#pragma once

// LEARN rules: the deck, how answers are judged, the per-deck settings, how a
// card is learned, and the rounds questions come in. Freestanding C++ -- no
// renderer, no storage -- so it can be host-tested.
//
// Knowt's Learn mode in miniature: study runs in rounds of a few cards, each
// asked until answered right once in the round, and a card is learned after
// enough right answers (15 recognized or 7 typed by default), a miss taking
// one away. docs/superpowers/specs/2026-12-01-learn-v3-design.md has the why.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../ui/HwKeyboard.h"

namespace learn {

struct Card {
  std::string term;
  std::string definition;
};

constexpr int kChoices = 4;
constexpr size_t kMaxCards = 1000;
constexpr size_t kMaxDeckBytes = 512 * 1024;
// Questions that pass, at least, before a missed card is asked again.
constexpr size_t kRetryGap = 2;

struct ParsedDeck {
  std::vector<Card> cards;
  // A valid card line existed past kMaxCards and was not read. Such a deck
  // must never be written back, or the cards past the cap are lost.
  bool truncated = false;
};

// One card per "term<TAB>definition" line, the layout Quizlet and Knowt export.
// Lines without a tab, or with either side empty, are skipped.
ParsedDeck parseDeck(const std::string& text);

// The inverse of parseDeck: one "term\tdefinition\n" line per card.
std::string serializeDeck(const std::vector<Card>& cards);

// 64-bit FNV-1a over term, a tab, and definition. Progress is keyed by it, so
// editing either side of a card makes it a new card to the scheduler.
uint64_t fingerprint(const Card& card);
std::string fingerprintHex(uint64_t print);
bool parseFingerprintHex(const std::string& hex, uint64_t& out);

// The deck used when the card holds none of its own.
std::vector<Card> sampleDeck();

// What to do with the folders on entering the app. v2 kept decks in /quiz;
// the first v3 start moves that folder whole, and never touches it again
// once /learn exists.
enum class FolderPlan : uint8_t { UseLearn, MoveQuiz, Seed };
FolderPlan planFolder(bool learnExists, bool quizExists);

// /learn already existed and /quiz still holds decks: say so on the deck list,
// or they look lost.
bool showOldDecksNotice(bool learnExisted, bool quizHasDecks);

constexpr size_t kMaxTermBytes = 64;
constexpr size_t kMaxDefinitionBytes = 200;
constexpr size_t kMaxNameBytes = 32;

// Letters and digits only, lowercased, accents folded to the base letter
// (é -> e), with œ -> oe, æ -> ae and ß -> ss.
std::string foldAnswer(const std::string& s);

// Case, spacing, punctuation and accents do not count against a typed answer.
bool answersMatch(const std::string& typed, const std::string& expected);

// The answer matched only because accents were folded, so the screen should
// show the right spelling under the verdict.
bool accentsDiffer(const std::string& typed, const std::string& expected);

// Multiple choice: case and punctuation fold, accents do not. Picking "ou"
// when the answer is "où" is wrong.
bool choiceMatches(const std::string& picked, const std::string& expected);

// How many bytes a typed answer to `term` may run to: never less than the
// keyboard's term limit, and never too short to type an imported term whole.
size_t typedLimit(const std::string& term);

// Appends `utf8` unless the result would exceed `maxBytes`; false and
// unchanged when it would.
bool appendLimited(std::string& text, const char* utf8, size_t maxBytes);

// Removes the last whole UTF-8 character.
void eraseLastChar(std::string& text);

// --- Settings ---------------------------------------------------------------------

// The four ways a card can be asked. Recognition (Choice, TrueFalse, Flip)
// counts toward the multiple-choice goal; Written toward the written goal.
enum class QType : uint8_t { Choice, Written, TrueFalse, Flip };
constexpr int kQTypes = 4;
// Which side is the answer. Term: the definition is shown and the term is
// answered (v2's behavior). Both picks one at random per question.
enum class AnswerWith : uint8_t { Term, Definition, Both };

constexpr uint8_t kRoundLengths[] = {5, 7, 10, 20};
constexpr uint8_t kMinGoal = 1;
constexpr uint8_t kMaxGoal = 30;

// One deck's study options, Knowt's Learn options in miniature.
struct Settings {
  bool types[kQTypes] = {true, true, false, false};  // indexed by QType
  AnswerWith answerWith = AnswerWith::Term;
  uint8_t roundLength = 7;
  bool shuffle = true;
  bool smartGrading = true;
  // After a wrong written answer, type the right one before moving on.
  bool retype = false;
  // After a wrong written answer, offer "I WAS RIGHT".
  bool allowOverride = true;
  uint8_t mcGoal = 15;
  uint8_t writtenGoal = 7;
};

// False, and `s` unchanged, when turning `t` off would leave no type at all.
bool setType(Settings& s, QType t, bool on);
// Goals clamped to kMinGoal..kMaxGoal, the round length snapped to the next
// allowed one (the largest when past it), and Choice + Written when no type is on.
Settings sanitized(Settings s);
uint8_t nextRoundLength(uint8_t current);

// Smart grading off: accents and punctuation must match; case and runs of
// spaces still do not count.
bool strictMatch(const std::string& typed, const std::string& expected);
bool gradeTyped(const std::string& typed, const std::string& expected, bool smart);

// --- Mastery ----------------------------------------------------------------------

// A card's progress toward its goals. Once learned it stays learned until
// RESTART or an edit of its text, even if a goal is raised later.
struct CardState {
  uint8_t mc = 0;
  uint8_t written = 0;
  bool learned = false;
};

bool isRecognition(QType t);
// A right answer adds one to the count of the kind asked; a wrong one takes
// one away (never below zero).
void applyAnswer(CardState& c, QType t, bool correct, const Settings& s);
// "I WAS RIGHT" after a wrong written answer: `c` becomes what a right answer
// from `before` (its state ahead of the miss) would have made it.
void applyOverride(CardState& c, const CardState& before, const Settings& s);
// Learns the card if its counts meet the goals, after a goal was lowered.
void relearn(CardState& c, const Settings& s);

enum class NameError : uint8_t { None, Empty, TooLong, BadChar, LeadingDot, BadEnding, Taken };

// Checks a typed deck name (trimmed first) against what an SD card can store
// and against `existing` names, ASCII case folded. `current` is the deck being
// renamed, which does not count as taken by itself.
NameError validateDeckName(const std::string& name, const std::vector<std::string>& existing,
                           const std::string& current = "");
const char* nameErrorText(NameError error);
std::string trimName(const std::string& name);

// Indices of the first card for each fingerprint, in deck order. Exact
// duplicates are one card to study; rounds run over these "study cards".
std::vector<int> uniqueCards(const std::vector<Card>& cards);

// --- Rounds -------------------------------------------------------------------------

// Which side of the card is the answer.
enum class Direction : uint8_t { AnswerTerm, AnswerDefinition };

struct Question {
  int card = -1;  // study index
  QType type = QType::Choice;
  Direction dir = Direction::AnswerTerm;
  // Choice: study indices offered, the right one among them.
  int options[kChoices] = {-1, -1, -1, -1};
  int optionCount = 0;
  int correctOption = -1;
  // TrueFalse: the answer shown beside the prompt, and whether it is this card's.
  int candidate = -1;
  bool candidateTrue = false;
};

// A question still to ask in the current round, with its type and direction
// fixed when it was scheduled so a resumed round asks exactly the same.
struct Pending {
  uint64_t print = 0;
  QType type = QType::Choice;
  Direction dir = Direction::AnswerTerm;
};

// A deck's saved place, keyed by fingerprint so it survives cards being
// added, edited, deleted or reordered.
struct Progress {
  std::vector<std::pair<uint64_t, CardState>> cards;
  int roundNumber = 0;
  std::vector<uint64_t> roundCards;
  std::vector<uint64_t> roundMissed;   // missed at least once this round
  std::vector<uint64_t> roundLearned;  // learned during this round
  std::vector<Pending> left;
  int rounds = 0;  // rounds finished
  int answered = 0;
  int right = 0;
  int streak = 0;
  int bestStreak = 0;
  uint32_t cursor = 0;     // where the next round starts in the deck's order
  uint32_t orderSeed = 0;  // the shuffle, so the order survives a restore
};

// v2's saved place: learned cards stay learned, the queue is dropped.
Progress migrateV1(const std::vector<uint64_t>& learned, int answered, int right, const Settings& s);

// `saved` without anything about cards no longer in `prints` (deleted or
// edited), for saving right after the deck changed.
Progress prune(const Progress& saved, const std::vector<uint64_t>& prints);

// How many of `prints` are learned, under the deck's current goals.
int learnedCount(const std::vector<uint64_t>& prints, const Progress& saved, const Settings& s);

// The type to ask a card as. `canPair`: the deck has another card whose answer
// differs, which multiple choice and true-or-false need.
QType chooseType(const Settings& s, const CardState& c, bool canPair, uint32_t rnd);
Direction chooseDirection(AnswerWith a, uint32_t rnd);

enum class Phase : uint8_t { Asking, RoundDone, DeckDone };

struct RoundSummary {
  int number = 0;
  int size = 0;
  int firstTry = 0;              // cards answered right the first time they were asked
  std::vector<int> cards;        // study indices, in the order they were taken
  std::vector<bool> learnedNow;  // parallel to cards
};

// What the last graded answer was, for the wallet LEARN pays into. `override`:
// a wrong written answer the player then marked right.
struct Answered {
  bool valid = false;
  QType type = QType::Choice;
  bool correct = false;
  bool override = false;
};

class Study {
 public:
  // Study card i is deckCards[studyCards[i]], with fingerprint prints[i]. The
  // vectors are borrowed and must outlive the Study (restore again after an edit).
  void restore(const std::vector<Card>& deckCards, const std::vector<int>& studyCards,
               const std::vector<uint64_t>& prints, const Progress& saved, const Settings& s, uint32_t seed);

  Phase phase() const { return phase_; }
  const Question& current() const { return question_; }

  // Records the answer to the current question; once per question, then next().
  void grade(bool correct);
  // The last answer was a wrong written one and "I WAS RIGHT" is allowed.
  bool canOverride() const { return overridable_; }
  void overrideLast();
  const Answered& lastAnswered() const { return lastAnswered_; }
  void next();
  void startNextRound();

  // The place to save: the state after the last grade.
  Progress snapshot() const;
  RoundSummary summary() const;

  const CardState& state(int card) const { return states_[static_cast<size_t>(card)]; }
  const std::string& answerOf(int card, Direction d) const;
  const std::string& promptOf(int card, Direction d) const;
  int learned() const;
  int total() const { return static_cast<int>(prints_ ? prints_->size() : 0); }
  int streak() const { return streak_; }
  int bestStreak() const { return bestStreak_; }
  int roundNumber() const { return roundNumber_; }
  int roundSize() const { return static_cast<int>(roundCards_.size()); }
  // Cards of the round answered right so far.
  int roundDone() const;
  // Cards of the round done so far, plus one while a question is up.
  int roundPosition() const;
  int answered() const { return answered_; }
  int right() const { return right_; }
  int rounds() const { return rounds_; }

 private:
  struct Item {
    int card;
    QType type;
    Direction dir;
  };

  uint32_t random();
  const Card& card(int i) const;
  bool canPair(int card, Direction d) const;
  Item schedule(int card);
  void beginRound();
  void buildQuestion();
  bool inList(const std::vector<int>& list, int card) const;

  const std::vector<Card>* deck_ = nullptr;
  const std::vector<int>* study_ = nullptr;
  const std::vector<uint64_t>* prints_ = nullptr;
  Settings settings_;
  std::vector<CardState> states_;
  std::vector<int> order_;
  std::vector<int> roundCards_;
  std::vector<int> roundMissed_;
  std::vector<int> roundLearned_;
  std::vector<Item> left_;
  Phase phase_ = Phase::DeckDone;
  Question question_;
  int roundNumber_ = 0;
  int rounds_ = 0;
  int answered_ = 0;
  int right_ = 0;
  int streak_ = 0;
  int bestStreak_ = 0;
  uint32_t cursor_ = 0;
  uint32_t orderSeed_ = 0;
  uint32_t rng_ = 1;
  // What the last wrong written answer changed, for overrideLast().
  bool overridable_ = false;
  CardState overrideBefore_;
  int overrideStreak_ = 0;
  bool overrideAddedMiss_ = false;
  int overrideReinsertAt_ = -1;
  Answered lastAnswered_;
};

// --- A Bluetooth keyboard (spec, stage 2) ----------------------------------------

// The screen in front, as far as a keyboard is concerned. Text: a field takes typing (a written
// answer, the card editor, a deck name). Answered: a verdict or the round recap is up.
enum class KeyScreen : uint8_t { Text, Choice, TrueFalse, FlipFront, FlipBack, Answered, Browse };
enum class KeyIntent : uint8_t {
  None,
  Type,
  Erase,
  Submit,
  NextField,
  Back,
  Pick,
  True,
  False,
  Flip,
  GotIt,
  StillLearning,
  Confirm,
};
struct KeyCommand {
  KeyIntent intent = KeyIntent::None;
  int value = 0;  // Type: the character; Pick: the option, from 0
};
// What one key does on `screen`. Escape is Back everywhere; 1..optionCount pick an option; T and F
// answer true or false; Space flips a card, then 1 is "got it" and 2 "still learning"; Enter is Next
// after a verdict. Until a keyboard has typed a letter (keyboardTyping), a Space in a field is a page
// turner's and types nothing.
KeyCommand keyCommand(KeyScreen screen, const hwkb::Press& press, int optionCount, bool keyboardTyping);

}  // namespace learn
