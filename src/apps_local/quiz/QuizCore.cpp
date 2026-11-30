#include "QuizCore.h"

#include <Utf8.h>

#include <cctype>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace quiz {
namespace {

std::string trimmed(const std::string& s, size_t begin, size_t end) {
  while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  return s.substr(begin, end - begin);
}

// Lowercase for the accented capitals the accent page can type.
uint32_t lowerAccented(const uint32_t cp) {
  if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 0x20;
  if (cp == 0x152) return 0x153;  // Œ
  if (cp == 0x178) return 0xFF;   // Ÿ
  return cp;
}

// Not a letter or digit, and nothing the keyboard can type: Latin-1 symbols
// and the no-break space, combining marks left after composition, general
// punctuation (curly quotes, dashes, thin spaces), currency, and the BOM.
bool isFoldedAway(const uint32_t cp) {
  return (cp >= 0x80 && cp <= 0xBF) || cp == 0xD7 || cp == 0xF7 || (cp >= 0x300 && cp <= 0x36F) ||
         (cp >= 0x2000 && cp <= 0x206F) || (cp >= 0x20A0 && cp <= 0x20CF) || cp == 0xFEFF;
}

// Letters and digits, lowercased, accents kept: what a pick or a typed answer
// has to equal for its accents to count as right. Text is composed first, so
// a decomposed "e" + U+0301 reads as the "é" it displays as.
std::string foldKeepingAccents(const std::string& s) {
  const std::string composed = utf8ComposeNfc(s);
  std::string out;
  out.reserve(composed.size());
  const auto* p = reinterpret_cast<const unsigned char*>(composed.c_str());
  while (*p) {
    const uint32_t cp = utf8NextCodepoint(&p);
    if (cp < 0x80) {
      if (std::isalnum(static_cast<int>(cp))) out += static_cast<char>(std::tolower(static_cast<int>(cp)));
    } else if (!isFoldedAway(cp)) {
      utf8AppendCodepoint(lowerAccented(cp), out);
    }
  }
  return out;
}

bool isNameSpace(const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// A deck name as the card's FAT long-name lookup compares it: case folded
// for ASCII and for the accented capitals, so "étude" and "Étude" are one file.
std::string nameKey(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  const auto* p = reinterpret_cast<const unsigned char*>(s.c_str());
  while (*p) {
    const uint32_t cp = utf8NextCodepoint(&p);
    utf8AppendCodepoint(cp < 0x80 ? static_cast<uint32_t>(std::tolower(static_cast<int>(cp))) : lowerAccented(cp), out);
  }
  return out;
}

}  // namespace

std::string foldAnswer(const std::string& s) {
  const std::string composed = utf8ComposeNfc(s);
  std::string out;
  out.reserve(composed.size());
  const auto* p = reinterpret_cast<const unsigned char*>(composed.c_str());
  while (*p) {
    uint32_t cp = utf8NextCodepoint(&p);
    switch (cp) {
      case 0x152:
      case 0x153:
        out += "oe";
        continue;
      case 0xC6:
      case 0xE6:
        out += "ae";
        continue;
      case 0xDF:
        out += "ss";
        continue;
      default:
        break;
    }
    if (cp >= 0x80) {
      const uint32_t base = utf8DecomposedBase(cp);
      if (base != 0) cp = base;
    }
    if (cp < 0x80) {
      if (std::isalnum(static_cast<int>(cp))) out += static_cast<char>(std::tolower(static_cast<int>(cp)));
    } else if (!isFoldedAway(cp)) {
      utf8AppendCodepoint(cp, out);
    }
  }
  return out;
}

bool choiceMatches(const std::string& picked, const std::string& expected) {
  return foldKeepingAccents(picked) == foldKeepingAccents(expected);
}

size_t typedLimit(const std::string& term) {
  constexpr size_t kSlack = 16;
  return term.size() + kSlack > kMaxTermBytes ? term.size() + kSlack : kMaxTermBytes;
}

bool accentsDiffer(const std::string& typed, const std::string& expected) {
  return answersMatch(typed, expected) && foldKeepingAccents(typed) != foldKeepingAccents(expected);
}

bool appendLimited(std::string& text, const char* utf8, const size_t maxBytes) {
  const size_t add = std::strlen(utf8);
  if (text.size() + add > maxBytes) return false;
  text += utf8;
  return true;
}

void eraseLastChar(std::string& text) { utf8RemoveLastChar(text); }

std::string trimName(const std::string& name) {
  size_t begin = 0;
  size_t end = name.size();
  while (begin < end && isNameSpace(name[begin])) ++begin;
  while (end > begin && isNameSpace(name[end - 1])) --end;
  return name.substr(begin, end - begin);
}

NameError validateDeckName(const std::string& name, const std::vector<std::string>& existing,
                           const std::string& current) {
  const std::string n = trimName(name);
  if (n.empty()) return NameError::Empty;
  if (n.size() > kMaxNameBytes) return NameError::TooLong;
  if (n.find_first_of("/\\:*?\"<>|") != std::string::npos) return NameError::BadChar;
  if (n.front() == '.') return NameError::LeadingDot;
  if (n.back() == '.') return NameError::BadEnding;
  const std::string folded = nameKey(n);
  const std::string self = nameKey(current);
  for (const std::string& other : existing) {
    const std::string o = nameKey(other);
    if (o == folded && o != self) return NameError::Taken;
  }
  return NameError::None;
}

const char* nameErrorText(const NameError error) {
  switch (error) {
    case NameError::None:
      return "";
    case NameError::Empty:
      return "NAME REQUIRED";
    case NameError::TooLong:
      return "NAME TOO LONG";
    case NameError::BadChar:
      return "NAME CAN'T USE / \\ : * ? \" < > |";
    case NameError::LeadingDot:
      return "NAME CAN'T START WITH .";
    case NameError::BadEnding:
      return "NAME CAN'T END WITH . OR SPACE";
    case NameError::Taken:
      return "NAME TAKEN";
  }
  return "";
}

ParsedDeck parseDeck(const std::string& text) {
  ParsedDeck deck;
  deck.cards.reserve(32);
  // A byte-order mark from a Windows export would otherwise lead the first term.
  size_t lineStart = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
  while (lineStart < text.size()) {
    size_t lineEnd = text.find('\n', lineStart);
    if (lineEnd == std::string::npos) lineEnd = text.size();
    const size_t tab = text.find('\t', lineStart);
    if (tab != std::string::npos && tab < lineEnd) {
      Card card{trimmed(text, lineStart, tab), trimmed(text, tab + 1, lineEnd)};
      if (!card.term.empty() && !card.definition.empty()) {
        if (deck.cards.size() >= kMaxCards) {
          deck.truncated = true;
          break;
        }
        deck.cards.push_back(std::move(card));
      }
    }
    lineStart = lineEnd + 1;
  }
  return deck;
}

std::string serializeDeck(const std::vector<Card>& cards) {
  std::string out;
  size_t bytes = 0;
  for (const Card& c : cards) bytes += c.term.size() + c.definition.size() + 2;
  out.reserve(bytes);
  for (const Card& c : cards) {
    out += c.term;
    out += '\t';
    out += c.definition;
    out += '\n';
  }
  return out;
}

uint64_t fingerprint(const Card& card) {
  uint64_t hash = 0xcbf29ce484222325ULL;
  const auto mix = [&hash](const unsigned char byte) {
    hash ^= byte;
    hash *= 0x100000001b3ULL;
  };
  for (const char c : card.term) mix(static_cast<unsigned char>(c));
  mix('\t');
  for (const char c : card.definition) mix(static_cast<unsigned char>(c));
  return hash;
}

std::string fingerprintHex(const uint64_t print) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string hex(16, '0');
  for (int i = 15; i >= 0; --i) hex[static_cast<size_t>(i)] = kDigits[(print >> ((15 - i) * 4)) & 0xF];
  return hex;
}

bool parseFingerprintHex(const std::string& hex, uint64_t& out) {
  if (hex.size() != 16) return false;
  uint64_t value = 0;
  for (const char c : hex) {
    int digit;
    if (c >= '0' && c <= '9') {
      digit = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      digit = c - 'a' + 10;
    } else {
      return false;
    }
    value = (value << 4) | static_cast<uint64_t>(digit);
  }
  out = value;
  return true;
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
  const std::string a = foldAnswer(typed);
  return !a.empty() && a == foldAnswer(expected);
}

std::vector<int> uniqueCards(const std::vector<Card>& cards) {
  std::vector<int> out;
  out.reserve(cards.size());
  std::unordered_set<uint64_t> seen;
  seen.reserve(cards.size());
  for (size_t i = 0; i < cards.size(); ++i) {
    if (seen.insert(fingerprint(cards[i])).second) out.push_back(static_cast<int>(i));
  }
  return out;
}

int learnedCount(const std::vector<uint64_t>& prints, const Progress& saved) {
  const std::unordered_set<uint64_t> learned(saved.learned.begin(), saved.learned.end());
  int count = 0;
  for (const uint64_t p : prints) count += learned.count(p) ? 1 : 0;
  return count;
}

void Session::restore(const std::vector<uint64_t>& prints, const Progress& saved, const uint32_t seed) {
  cardCount_ = static_cast<int>(prints.size());
  rng_ = seed ? seed : 1;
  pos_ = 0;
  answered_ = saved.answered;
  right_ = saved.right;
  learnedCard_.assign(prints.size(), false);
  queue_.clear();
  queue_.reserve(prints.size() * 3);

  std::unordered_map<uint64_t, int> index;
  index.reserve(prints.size());
  for (size_t i = 0; i < prints.size(); ++i) index.emplace(prints[i], static_cast<int>(i));

  for (const uint64_t p : saved.learned) {
    const auto it = index.find(p);
    if (it != index.end()) learnedCard_[static_cast<size_t>(it->second)] = true;
  }
  std::vector<bool> queued(prints.size(), false);
  for (const auto& entry : saved.queue) {
    const auto it = index.find(entry.first);
    if (it == index.end() || learnedCard_[static_cast<size_t>(it->second)]) continue;
    queue_.push_back(Item{it->second, entry.second});
    queued[static_cast<size_t>(it->second)] = true;
  }
  const size_t freshFrom = queue_.size();
  for (size_t i = 0; i < prints.size(); ++i) {
    if (!learnedCard_[i] && !queued[i]) queue_.push_back(Item{static_cast<int>(i), Mode::Choice});
  }
  // A deck with nothing saved starts shuffled, as v1 did; cards joining a
  // saved place keep deck order so the place itself does not move.
  if (freshFrom == 0 && saved.learned.empty()) {
    for (size_t i = queue_.size(); i > 1; --i) {
      const size_t j = random() % i;
      std::swap(queue_[i - 1], queue_[j]);
    }
  }
  learned_ = 0;
  for (const bool l : learnedCard_) learned_ += l ? 1 : 0;
  if (!finished()) buildQuestion();
}

Progress Session::snapshot(const std::vector<uint64_t>& prints, const bool answeredPending) const {
  Progress out;
  out.answered = answered_;
  out.right = right_;
  for (size_t i = 0; i < learnedCard_.size() && i < prints.size(); ++i) {
    if (learnedCard_[i]) out.learned.push_back(prints[i]);
  }
  const size_t from = pos_ + (answeredPending && !finished() ? 1 : 0);
  for (size_t i = from; i < queue_.size(); ++i) {
    const Item& item = queue_[i];
    out.queue.emplace_back(prints[static_cast<size_t>(item.card)], item.mode);
  }
  return out;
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
  } else if (!learnedCard_[static_cast<size_t>(item.card)]) {
    learnedCard_[static_cast<size_t>(item.card)] = true;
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
