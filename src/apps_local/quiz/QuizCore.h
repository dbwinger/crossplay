#pragma once

// QUIZ rules: the deck, how a typed answer is judged, and the order questions
// come in. Freestanding C++ -- no renderer, no storage -- so it can be
// host-tested.
//
// The order is Knowt's Learn mode in miniature. Every card is asked first as
// multiple choice; a right answer promotes it to a written question, and a
// right written answer retires it. A miss comes back a few questions later in
// the same mode, so nothing is learned by getting it wrong once and moving on.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace quiz {

struct Card {
  std::string term;
  std::string definition;
};

enum class Mode : uint8_t { Choice, Written };

constexpr int kChoices = 4;
constexpr size_t kMaxCards = 1000;
constexpr size_t kMaxDeckBytes = 512 * 1024;
// How many questions pass before a missed card is asked again.
constexpr size_t kRetryGap = 3;
// How many questions pass before a card answered right by choice is asked
// written. Longer than kRetryGap so the term has to be recalled, not echoed.
constexpr size_t kPromoteGap = 5;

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

enum class NameError : uint8_t { None, Empty, TooLong, BadChar, LeadingDot, BadEnding, Taken };

// Checks a typed deck name (trimmed first) against what an SD card can store
// and against `existing` names, ASCII case folded. `current` is the deck being
// renamed, which does not count as taken by itself.
NameError validateDeckName(const std::string& name, const std::vector<std::string>& existing,
                           const std::string& current = "");
const char* nameErrorText(NameError error);
std::string trimName(const std::string& name);

struct Question {
  int card = -1;
  Mode mode = Mode::Choice;
  // Card indices offered as choices, the right one among them. Choice only.
  int options[kChoices] = {-1, -1, -1, -1};
  int optionCount = 0;
  int correctOption = -1;
};

// Indices of the first card for each fingerprint, in deck order. Exact
// duplicates are one card to study; sessions run over these "study cards".
std::vector<int> uniqueCards(const std::vector<Card>& cards);

// A deck's saved place, keyed by fingerprint so it survives cards being
// added, edited, deleted or reordered.
struct Progress {
  std::vector<uint64_t> learned;
  std::vector<std::pair<uint64_t, Mode>> queue;
  int answered = 0;
  int right = 0;
};

// How many of `prints` the saved progress has learned, without a session.
int learnedCount(const std::vector<uint64_t>& prints, const Progress& saved);

class Session {
 public:
  // Starts over `prints` (study card i has fingerprint prints[i]) from a saved
  // place. Saved entries for cards no longer present are dropped; cards that
  // are neither learned nor queued (new or edited) join the end as multiple
  // choice. An empty `saved` starts fresh, shuffled.
  void restore(const std::vector<uint64_t>& prints, const Progress& saved, uint32_t seed);

  // The place to save. With `answeredPending` the current question was graded
  // but NEXT not yet tapped, so it is left out: its follow-up is already
  // scheduled and asking it again would repeat it.
  Progress snapshot(const std::vector<uint64_t>& prints, bool answeredPending) const;

  bool finished() const { return pos_ >= queue_.size(); }
  bool complete() const { return finished() && learned_ == cardCount_; }
  const Question& current() const { return question_; }

  // Records the answer to the current question and schedules what follows
  // from it. Call once per question, then next().
  void grade(bool correct);
  void next();

  int learned() const { return learned_; }
  int total() const { return cardCount_; }
  int answered() const { return answered_; }
  int answeredRight() const { return right_; }

 private:
  struct Item {
    int card;
    Mode mode;
  };

  uint32_t random();
  void schedule(Item item, size_t gap);
  void buildQuestion();

  std::vector<Item> queue_;
  std::vector<bool> learnedCard_;
  size_t pos_ = 0;
  Question question_;
  int cardCount_ = 0;
  int learned_ = 0;
  int answered_ = 0;
  int right_ = 0;
  uint32_t rng_ = 1;
};

}  // namespace quiz
