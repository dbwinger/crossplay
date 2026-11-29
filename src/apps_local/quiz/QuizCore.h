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
constexpr size_t kMaxCards = 200;
constexpr size_t kMaxDeckBytes = 32 * 1024;
// How many questions pass before a missed card is asked again.
constexpr size_t kRetryGap = 3;
// How many questions pass before a card answered right by choice is asked
// written. Longer than kRetryGap so the term has to be recalled, not echoed.
constexpr size_t kPromoteGap = 5;

// One card per "term<TAB>definition" line, the layout Quizlet and Knowt export.
// Lines without a tab, or with either side empty, are skipped.
std::vector<Card> parseDeck(const std::string& text);

// The deck used when the card holds none of its own.
std::vector<Card> sampleDeck();

// Case, spacing and punctuation do not count against a typed answer.
bool answersMatch(const std::string& typed, const std::string& expected);

struct Question {
  int card = -1;
  Mode mode = Mode::Choice;
  // Card indices offered as choices, the right one among them. Choice only.
  int options[kChoices] = {-1, -1, -1, -1};
  int optionCount = 0;
  int correctOption = -1;
};

class Session {
 public:
  void start(int cardCount, uint32_t seed);

  bool finished() const { return pos_ >= queue_.size(); }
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
  size_t pos_ = 0;
  Question question_;
  int cardCount_ = 0;
  int learned_ = 0;
  int answered_ = 0;
  int right_ = 0;
  uint32_t rng_ = 1;
};

}  // namespace quiz
