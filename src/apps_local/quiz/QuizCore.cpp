#include "QuizCore.h"

#include <cctype>

namespace quiz {
namespace {

std::string trimmed(const std::string& s, size_t begin, size_t end) {
  while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  return s.substr(begin, end - begin);
}

// Lowercase letters and digits only. Bytes above ASCII pass through untouched,
// so an accented letter still has to be typed as itself.
std::string folded(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (const char c : s) {
    const auto u = static_cast<unsigned char>(c);
    if (u >= 0x80) {
      out += c;
    } else if (std::isalnum(u)) {
      out += static_cast<char>(std::tolower(u));
    }
  }
  return out;
}

}  // namespace

std::vector<Card> parseDeck(const std::string& text) {
  std::vector<Card> cards;
  cards.reserve(32);
  size_t lineStart = 0;
  while (lineStart < text.size() && cards.size() < kMaxCards) {
    size_t lineEnd = text.find('\n', lineStart);
    if (lineEnd == std::string::npos) lineEnd = text.size();
    const size_t tab = text.find('\t', lineStart);
    if (tab != std::string::npos && tab < lineEnd) {
      Card card{trimmed(text, lineStart, tab), trimmed(text, tab + 1, lineEnd)};
      if (!card.term.empty() && !card.definition.empty()) cards.push_back(std::move(card));
    }
    lineStart = lineEnd + 1;
  }
  return cards;
}

std::vector<Card> sampleDeck() {
  return {
      {"Paris", "Capital of France"},     {"Tokyo", "Capital of Japan"},
      {"Ottawa", "Capital of Canada"},    {"Canberra", "Capital of Australia"},
      {"Nairobi", "Capital of Kenya"},    {"Lima", "Capital of Peru"},
      {"Oslo", "Capital of Norway"},      {"Cairo", "Capital of Egypt"},
  };
}

bool answersMatch(const std::string& typed, const std::string& expected) {
  const std::string a = folded(typed);
  return !a.empty() && a == folded(expected);
}

void Session::start(const int cardCount, const uint32_t seed) {
  cardCount_ = cardCount;
  rng_ = seed ? seed : 1;
  pos_ = 0;
  learned_ = answered_ = right_ = 0;
  queue_.clear();
  queue_.reserve(static_cast<size_t>(cardCount) * 3);
  for (int i = 0; i < cardCount; ++i) queue_.push_back(Item{i, Mode::Choice});
  for (size_t i = queue_.size(); i > 1; --i) {
    const size_t j = random() % i;
    std::swap(queue_[i - 1], queue_[j]);
  }
  if (!finished()) buildQuestion();
}

void Session::grade(const bool correct) {
  if (finished()) return;
  ++answered_;
  const Item item = queue_[pos_];
  if (!correct) {
    schedule(item, kRetryGap);
    return;
  }
  ++right_;
  if (item.mode == Mode::Choice) {
    schedule(Item{item.card, Mode::Written}, kPromoteGap);
  } else {
    ++learned_;
  }
}

void Session::next() {
  if (finished()) return;
  ++pos_;
  if (!finished()) buildQuestion();
}

uint32_t Session::random() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return rng_;
}

void Session::schedule(const Item item, const size_t gap) {
  const size_t at = pos_ + 1 + gap;
  if (at >= queue_.size()) {
    queue_.push_back(item);
  } else {
    queue_.insert(queue_.begin() + static_cast<std::ptrdiff_t>(at), item);
  }
}

void Session::buildQuestion() {
  const Item item = queue_[pos_];
  question_ = Question{};
  question_.card = item.card;
  // A deck of one has nothing to choose between.
  question_.mode = cardCount_ < 2 ? Mode::Written : item.mode;
  if (question_.mode != Mode::Choice) return;

  const int count = cardCount_ < kChoices ? cardCount_ : kChoices;
  question_.options[0] = item.card;
  question_.optionCount = 1;
  while (question_.optionCount < count) {
    const int candidate = static_cast<int>(random() % static_cast<uint32_t>(cardCount_));
    bool taken = false;
    for (int i = 0; i < question_.optionCount; ++i) taken = taken || question_.options[i] == candidate;
    if (!taken) question_.options[question_.optionCount++] = candidate;
  }
  for (int i = question_.optionCount; i > 1; --i) {
    const int j = static_cast<int>(random() % static_cast<uint32_t>(i));
    std::swap(question_.options[i - 1], question_.options[j]);
  }
  for (int i = 0; i < question_.optionCount; ++i) {
    if (question_.options[i] == item.card) question_.correctOption = i;
  }
}

}  // namespace quiz
