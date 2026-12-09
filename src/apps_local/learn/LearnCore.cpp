#include "LearnCore.h"

#include <Utf8.h>

#include <cctype>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace learn {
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
      {"Paris", "Capital of France"},       {"Tokyo", "Capital of Japan"},   {"Ottawa", "Capital of Canada"},
      {"Canberra", "Capital of Australia"}, {"Nairobi", "Capital of Kenya"}, {"Lima", "Capital of Peru"},
      {"Oslo", "Capital of Norway"},        {"Cairo", "Capital of Egypt"},
  };
}

bool setType(Settings& s, const QType t, const bool on) {
  const int index = static_cast<int>(t);
  if (!on) {
    int others = 0;
    for (int i = 0; i < kQTypes; ++i) others += (i != index && s.types[i]) ? 1 : 0;
    if (others == 0) return false;
  }
  s.types[index] = on;
  return true;
}

Settings sanitized(Settings s) {
  const auto clampGoal = [](const uint8_t g) { return g < kMinGoal ? kMinGoal : (g > kMaxGoal ? kMaxGoal : g); };
  s.mcGoal = clampGoal(s.mcGoal);
  s.writtenGoal = clampGoal(s.writtenGoal);
  uint8_t length = kRoundLengths[sizeof(kRoundLengths) - 1];
  for (const uint8_t allowed : kRoundLengths) {
    if (s.roundLength <= allowed) {
      length = allowed;
      break;
    }
  }
  s.roundLength = length;
  bool any = false;
  for (const bool t : s.types) any = any || t;
  if (!any) {
    s.types[static_cast<int>(QType::Choice)] = true;
    s.types[static_cast<int>(QType::Written)] = true;
  }
  if (static_cast<uint8_t>(s.answerWith) > static_cast<uint8_t>(AnswerWith::Both)) s.answerWith = AnswerWith::Term;
  return s;
}

uint8_t nextRoundLength(const uint8_t current) {
  constexpr size_t n = sizeof(kRoundLengths);
  for (size_t i = 0; i < n; ++i) {
    if (kRoundLengths[i] == current) return kRoundLengths[(i + 1) % n];
  }
  return kRoundLengths[0];
}

namespace {

// Strict grading still forgives what the keyboard cannot type: typographic
// quotes, dashes, the ellipsis, odd spaces and ß, which exports are full of.
void appendStrict(const uint32_t cp, std::string& out) {
  switch (cp) {
    case 0x2018:
    case 0x2019:
    case 0x201A:
    case 0x201B:
    case 0x2032:
      out += '\'';
      return;
    case 0x201C:
    case 0x201D:
    case 0x201E:
    case 0x201F:
    case 0xAB:
    case 0xBB:
      out += '"';
      return;
    case 0x2013:
    case 0x2014:
    case 0x2212:
      out += '-';
      return;
    case 0x2026:
      out += "...";
      return;
    case 0xDF:
      out += "ss";
      return;
    default:
      break;
  }
  const bool space = cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == 0xA0 || cp == 0x202F ||
                     (cp >= 0x2000 && cp <= 0x200A);
  if (space) {
    if (!out.empty() && out.back() != ' ') out += ' ';
    return;
  }
  if (cp < 0x80) {
    out += static_cast<char>(std::tolower(static_cast<int>(cp)));
  } else {
    utf8AppendCodepoint(lowerAccented(cp), out);
  }
}

std::string strictKey(const std::string& s) {
  const std::string composed = utf8ComposeNfc(s);
  std::string out;
  out.reserve(composed.size());
  const auto* p = reinterpret_cast<const unsigned char*>(composed.c_str());
  while (*p) appendStrict(utf8NextCodepoint(&p), out);
  while (!out.empty() && out.front() == ' ') out.erase(0, 1);
  if (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

}  // namespace

bool strictMatch(const std::string& typed, const std::string& expected) {
  const std::string a = strictKey(typed);
  return !a.empty() && a == strictKey(expected);
}

bool gradeTyped(const std::string& typed, const std::string& expected, const bool smart) {
  return smart ? answersMatch(typed, expected) : strictMatch(typed, expected);
}

bool isRecognition(const QType t) { return t != QType::Written; }

namespace {

bool meetsGoal(const CardState& c, const Settings& s) { return c.mc >= s.mcGoal || c.written >= s.writtenGoal; }

}  // namespace

void applyAnswer(CardState& c, const QType t, const bool correct, const Settings& s) {
  uint8_t& count = isRecognition(t) ? c.mc : c.written;
  if (correct) {
    if (count < 255) ++count;
  } else if (count > 0) {
    --count;
  }
  relearn(c, s);
}

void applyOverride(CardState& c, const CardState& before, const Settings& s) {
  c = before;
  applyAnswer(c, QType::Written, true, s);
}

void relearn(CardState& c, const Settings& s) { c.learned = c.learned || meetsGoal(c, s); }

FolderPlan planFolder(const bool learnExists, const bool quizExists) {
  if (learnExists) return FolderPlan::UseLearn;
  return quizExists ? FolderPlan::MoveQuiz : FolderPlan::Seed;
}

bool showOldDecksNotice(const bool learnExisted, const bool quizHasDecks) { return learnExisted && quizHasDecks; }

bool answersMatch(const std::string& typed, const std::string& expected) {
  const std::string e = foldAnswer(expected);
  // An answer of symbols alone ("%") folds to nothing; compare it as typed.
  if (e.empty()) return strictMatch(typed, expected);
  const std::string a = foldAnswer(typed);
  return !a.empty() && a == e;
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

Progress migrateV1(const std::vector<uint64_t>& learned, const int answered, const int right, const Settings& s) {
  Progress p;
  p.cards.reserve(learned.size());
  for (const uint64_t print : learned) {
    CardState c;
    c.written = s.writtenGoal;
    c.learned = true;
    p.cards.emplace_back(print, c);
  }
  p.answered = answered;
  p.right = right;
  return p;
}

Progress prune(const Progress& saved, const std::vector<uint64_t>& prints) {
  const std::unordered_set<uint64_t> present(prints.begin(), prints.end());
  const auto keep = [&present](const uint64_t p) { return present.count(p) != 0; };
  const auto filter = [&keep](const std::vector<uint64_t>& from) {
    std::vector<uint64_t> out;
    out.reserve(from.size());
    for (const uint64_t p : from) {
      if (keep(p)) out.push_back(p);
    }
    return out;
  };
  Progress p = saved;
  p.cards.clear();
  p.cards.reserve(saved.cards.size());
  for (const auto& entry : saved.cards) {
    if (keep(entry.first)) p.cards.push_back(entry);
  }
  p.roundCards = filter(saved.roundCards);
  p.roundMissed = filter(saved.roundMissed);
  p.roundLearned = filter(saved.roundLearned);
  p.left.clear();
  p.left.reserve(saved.left.size());
  for (const Pending& q : saved.left) {
    if (keep(q.print)) p.left.push_back(q);
  }
  return p;
}

int learnedCount(const std::vector<uint64_t>& prints, const Progress& saved, const Settings& s) {
  std::unordered_map<uint64_t, CardState> states;
  states.reserve(saved.cards.size());
  for (const auto& entry : saved.cards) states.emplace(entry.first, entry.second);
  int count = 0;
  for (const uint64_t p : prints) {
    const auto it = states.find(p);
    if (it == states.end()) continue;
    CardState c = it->second;
    relearn(c, s);
    count += c.learned ? 1 : 0;
  }
  return count;
}

QType chooseType(const Settings& s, const CardState& c, const bool canPair, const uint32_t rnd) {
  QType recognition[3];
  int n = 0;
  if (s.types[static_cast<int>(QType::Choice)] && canPair) recognition[n++] = QType::Choice;
  if (s.types[static_cast<int>(QType::TrueFalse)] && canPair) recognition[n++] = QType::TrueFalse;
  if (s.types[static_cast<int>(QType::Flip)]) recognition[n++] = QType::Flip;
  const bool written = s.types[static_cast<int>(QType::Written)];
  // Flip needs nothing from the rest of the deck, so it is the last resort.
  if (n == 0) return written ? QType::Written : QType::Flip;
  const QType pick = recognition[(rnd >> 9) % static_cast<uint32_t>(n)];
  // Recognize first, then recall: a card is typed only once it has been
  // picked out a few times.
  constexpr uint8_t kRecallAfter = 3;
  if (!written || c.mc < kRecallAfter) return pick;
  return ((rnd >> 4) & 1) ? QType::Written : pick;
}

Direction chooseDirection(const AnswerWith a, const uint32_t rnd) {
  switch (a) {
    case AnswerWith::Term:
      return Direction::AnswerTerm;
    case AnswerWith::Definition:
      return Direction::AnswerDefinition;
    case AnswerWith::Both:
      break;
  }
  return ((rnd >> 7) & 1) ? Direction::AnswerDefinition : Direction::AnswerTerm;
}

// --- Study --------------------------------------------------------------------------

void Study::restore(const std::vector<Card>& deckCards, const std::vector<int>& studyCards,
                    const std::vector<uint64_t>& prints, const Progress& saved, const Settings& s,
                    const uint32_t seed) {
  deck_ = &deckCards;
  study_ = &studyCards;
  prints_ = &prints;
  settings_ = sanitized(s);
  rng_ = seed ? seed : 1;
  const size_t n = prints.size();

  std::unordered_map<uint64_t, int> index;
  index.reserve(n);
  for (size_t i = 0; i < n; ++i) index.emplace(prints[i], static_cast<int>(i));
  const auto find = [&index](const uint64_t print) {
    const auto it = index.find(print);
    return it == index.end() ? -1 : it->second;
  };

  states_.assign(n, CardState{});
  for (const auto& entry : saved.cards) {
    const int i = find(entry.first);
    if (i >= 0) states_[static_cast<size_t>(i)] = entry.second;
  }
  for (CardState& c : states_) relearn(c, settings_);

  answered_ = saved.answered;
  right_ = saved.right;
  streak_ = saved.streak;
  bestStreak_ = saved.bestStreak;
  rounds_ = saved.rounds;
  roundNumber_ = saved.roundNumber;
  overridable_ = false;

  orderSeed_ = saved.orderSeed ? saved.orderSeed : (random() | 1u);
  order_.resize(n);
  for (size_t i = 0; i < n; ++i) order_[i] = static_cast<int>(i);
  if (settings_.shuffle) {
    uint32_t r = orderSeed_;
    for (size_t i = n; i > 1; --i) {
      r ^= r << 13;
      r ^= r >> 17;
      r ^= r << 5;
      std::swap(order_[i - 1], order_[r % i]);
    }
  }
  cursor_ = n == 0 ? 0 : saved.cursor % static_cast<uint32_t>(n);

  const auto mapList = [&find](const std::vector<uint64_t>& prints, std::vector<int>& out) {
    out.clear();
    out.reserve(prints.size());
    for (const uint64_t p : prints) {
      const int i = find(p);
      if (i >= 0) out.push_back(i);
    }
  };
  mapList(saved.roundCards, roundCards_);
  mapList(saved.roundMissed, roundMissed_);
  mapList(saved.roundLearned, roundLearned_);
  left_.clear();
  left_.reserve(saved.left.size() + 4);
  for (const Pending& q : saved.left) {
    const int i = find(q.print);
    if (i < 0 || states_[static_cast<size_t>(i)].learned) continue;
    Item item{i, q.type, q.dir};
    // Settings changed mid-round: what is left is asked the new way.
    const Direction wanted = chooseDirection(settings_.answerWith, 0);
    const bool dirAllowed = settings_.answerWith == AnswerWith::Both || item.dir == wanted;
    if (!dirAllowed) item.dir = wanted;
    if (!dirAllowed || !settings_.types[static_cast<int>(item.type)]) {
      item.type = chooseType(settings_, states_[static_cast<size_t>(i)], canPair(i, item.dir), random());
    }
    left_.push_back(item);
  }

  if (n == 0) {
    phase_ = Phase::DeckDone;
    return;
  }
  if (left_.empty() && !roundCards_.empty()) {
    // Saved after the round's last answer: its recap comes next.
    phase_ = learned() == total() ? Phase::DeckDone : Phase::RoundDone;
    return;
  }
  if (left_.empty()) {
    beginRound();
    return;
  }
  phase_ = Phase::Asking;
  buildQuestion();
}

void Study::grade(const bool correct) {
  if (phase_ != Phase::Asking || left_.empty()) return;
  Item item = left_.front();
  // What was asked, which a fallback may have changed from what was scheduled.
  item.type = question_.type;
  left_.erase(left_.begin());
  CardState& st = states_[static_cast<size_t>(item.card)];
  overrideBefore_ = st;
  overrideStreak_ = streak_;
  overrideAddedMiss_ = false;
  overrideReinsertAt_ = -1;
  overridable_ = false;
  const bool wasLearned = st.learned;
  ++answered_;
  applyAnswer(st, item.type, correct, settings_);
  if (correct) {
    ++right_;
    ++streak_;
    if (streak_ > bestStreak_) bestStreak_ = streak_;
  } else {
    streak_ = 0;
    if (!inList(roundMissed_, item.card)) {
      roundMissed_.push_back(item.card);
      overrideAddedMiss_ = true;
    }
    if (!st.learned) {
      const size_t at = left_.size() < kRetryGap ? left_.size() : kRetryGap;
      left_.insert(left_.begin() + static_cast<std::ptrdiff_t>(at), schedule(item.card));
      overrideReinsertAt_ = static_cast<int>(at);
    }
    overridable_ = item.type == QType::Written && settings_.allowOverride;
  }
  if (!wasLearned && st.learned) roundLearned_.push_back(item.card);
  if (left_.empty()) ++rounds_;
  lastAnswered_ = Answered{true, item.type, correct, false};
}

void Study::overrideLast() {
  if (!overridable_) return;
  overridable_ = false;
  const int card = question_.card;
  CardState& st = states_[static_cast<size_t>(card)];
  const bool wasLearned = st.learned;
  applyOverride(st, overrideBefore_, settings_);
  if (overrideReinsertAt_ >= 0 && overrideReinsertAt_ < static_cast<int>(left_.size())) {
    left_.erase(left_.begin() + overrideReinsertAt_);
  }
  lastAnswered_ = Answered{true, QType::Written, true, true};
  if (overrideAddedMiss_) {
    for (size_t i = 0; i < roundMissed_.size(); ++i) {
      if (roundMissed_[i] == card) {
        roundMissed_.erase(roundMissed_.begin() + static_cast<std::ptrdiff_t>(i));
        break;
      }
    }
  }
  ++right_;
  streak_ = overrideStreak_ + 1;
  if (streak_ > bestStreak_) bestStreak_ = streak_;
  if (!wasLearned && st.learned && !inList(roundLearned_, card)) roundLearned_.push_back(card);
  // The re-ask this removed may have been all that kept the round open.
  if (left_.empty() && overrideReinsertAt_ >= 0) ++rounds_;
}

void Study::next() {
  overridable_ = false;
  if (phase_ != Phase::Asking) return;
  if (left_.empty()) {
    phase_ = learned() == total() ? Phase::DeckDone : Phase::RoundDone;
    return;
  }
  buildQuestion();
}

void Study::startNextRound() {
  if (phase_ == Phase::RoundDone) beginRound();
}

Progress Study::snapshot() const {
  Progress p;
  if (prints_ == nullptr) return p;
  const std::vector<uint64_t>& prints = *prints_;
  p.cards.reserve(states_.size());
  for (size_t i = 0; i < states_.size(); ++i) {
    const CardState& c = states_[i];
    if (c.mc != 0 || c.written != 0 || c.learned) p.cards.emplace_back(prints[i], c);
  }
  const auto toPrints = [&prints](const std::vector<int>& cards, std::vector<uint64_t>& out) {
    out.reserve(cards.size());
    for (const int c : cards) out.push_back(prints[static_cast<size_t>(c)]);
  };
  p.roundNumber = roundNumber_;
  toPrints(roundCards_, p.roundCards);
  toPrints(roundMissed_, p.roundMissed);
  toPrints(roundLearned_, p.roundLearned);
  p.left.reserve(left_.size());
  for (const Item& item : left_) p.left.push_back(Pending{prints[static_cast<size_t>(item.card)], item.type, item.dir});
  p.rounds = rounds_;
  p.answered = answered_;
  p.right = right_;
  p.streak = streak_;
  p.bestStreak = bestStreak_;
  p.cursor = cursor_;
  p.orderSeed = orderSeed_;
  return p;
}

RoundSummary Study::summary() const {
  RoundSummary r;
  r.number = roundNumber_;
  r.size = static_cast<int>(roundCards_.size());
  r.firstTry = r.size - static_cast<int>(roundMissed_.size());
  if (r.firstTry < 0) r.firstTry = 0;
  r.cards = roundCards_;
  r.learnedNow.reserve(roundCards_.size());
  for (const int c : roundCards_) r.learnedNow.push_back(inList(roundLearned_, c));
  return r;
}

const std::string& Study::answerOf(const int i, const Direction d) const {
  return d == Direction::AnswerTerm ? card(i).term : card(i).definition;
}

const std::string& Study::promptOf(const int i, const Direction d) const {
  return d == Direction::AnswerTerm ? card(i).definition : card(i).term;
}

int Study::learned() const {
  int count = 0;
  for (const CardState& c : states_) count += c.learned ? 1 : 0;
  return count;
}

int Study::roundDone() const {
  int pending = 0;
  for (const int c : roundCards_) {
    for (const Item& item : left_) {
      if (item.card == c) {
        ++pending;
        break;
      }
    }
  }
  return static_cast<int>(roundCards_.size()) - pending;
}

int Study::roundPosition() const {
  const int done = roundDone();
  const int position = phase_ == Phase::Asking ? done + 1 : done;
  return position > roundSize() ? roundSize() : position;
}

uint32_t Study::random() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return rng_;
}

const Card& Study::card(const int i) const { return (*deck_)[static_cast<size_t>((*study_)[static_cast<size_t>(i)])]; }

bool Study::canPair(const int c, const Direction d) const {
  const std::string& mine = answerOf(c, d);
  for (int i = 0; i < total(); ++i) {
    if (i != c && !choiceMatches(answerOf(i, d), mine)) return true;
  }
  return false;
}

bool Study::inList(const std::vector<int>& list, const int c) const {
  for (const int x : list) {
    if (x == c) return true;
  }
  return false;
}

Study::Item Study::schedule(const int c) {
  const Direction dir = chooseDirection(settings_.answerWith, random());
  const QType type = chooseType(settings_, states_[static_cast<size_t>(c)], canPair(c, dir), random());
  return Item{c, type, dir};
}

void Study::beginRound() {
  roundCards_.clear();
  roundMissed_.clear();
  roundLearned_.clear();
  left_.clear();
  overridable_ = false;
  if (learned() == total()) {
    phase_ = Phase::DeckDone;
    return;
  }
  const size_t n = order_.size();
  roundCards_.reserve(settings_.roundLength);
  left_.reserve(settings_.roundLength + 4u);
  size_t last = cursor_;
  for (size_t k = 0; k < n && roundCards_.size() < settings_.roundLength; ++k) {
    const size_t pos = (cursor_ + k) % n;
    const int c = order_[pos];
    if (states_[static_cast<size_t>(c)].learned) continue;
    roundCards_.push_back(c);
    left_.push_back(schedule(c));
    last = pos;
  }
  cursor_ = static_cast<uint32_t>((last + 1) % n);
  ++roundNumber_;
  phase_ = Phase::Asking;
  buildQuestion();
}

void Study::buildQuestion() {
  const Item item = left_.front();
  question_ = Question{};
  question_.card = item.card;
  question_.type = item.type;
  question_.dir = item.dir;
  const int n = total();
  // Another card whose answer reads differently from every one in `taken`.
  const auto pickOther = [&](const int* taken, const int count) {
    const auto fits = [&](const int i) {
      for (int k = 0; k < count; ++k) {
        if (taken[k] == i || choiceMatches(answerOf(taken[k], item.dir), answerOf(i, item.dir))) return false;
      }
      return true;
    };
    for (int attempt = 0; attempt < 8; ++attempt) {
      const int i = static_cast<int>(random() % static_cast<uint32_t>(n));
      if (fits(i)) return i;
    }
    const int start = static_cast<int>(random() % static_cast<uint32_t>(n));
    for (int k = 0; k < n; ++k) {
      const int i = (start + k) % n;
      if (fits(i)) return i;
    }
    return -1;
  };

  if (question_.type == QType::Choice) {
    question_.options[0] = item.card;
    question_.optionCount = 1;
    while (question_.optionCount < kChoices) {
      const int other = pickOther(question_.options, question_.optionCount);
      if (other < 0) break;
      question_.options[question_.optionCount++] = other;
    }
    if (question_.optionCount < 2) {
      // The deck changed since this was scheduled and nothing differs any more.
      question_.type = settings_.types[static_cast<int>(QType::Written)] ? QType::Written : QType::Flip;
      question_.optionCount = 0;
      question_.options[0] = -1;
      return;
    }
    for (int i = question_.optionCount; i > 1; --i) {
      const int j = static_cast<int>(random() % static_cast<uint32_t>(i));
      std::swap(question_.options[i - 1], question_.options[j]);
    }
    for (int i = 0; i < question_.optionCount; ++i) {
      if (question_.options[i] == item.card) question_.correctOption = i;
    }
  } else if (question_.type == QType::TrueFalse) {
    question_.candidateTrue = (random() & 1u) == 0;
    question_.candidate = item.card;
    const int other = pickOther(&question_.card, 1);
    if (other < 0) {
      // Nothing differs any more (the deck changed since this was scheduled),
      // and a pairing that can only be true is a free point.
      question_.type = settings_.types[static_cast<int>(QType::Written)] ? QType::Written : QType::Flip;
      question_.candidate = -1;
      question_.candidateTrue = false;
    } else if (!question_.candidateTrue) {
      question_.candidate = other;
    }
  }
}

KeyCommand keyCommand(const KeyScreen screen, const hwkb::Press& press, const int optionCount,
                      const bool keyboardTyping) {
  using hwkb::Key;
  if (press.key == Key::Escape) return {KeyIntent::Back};
  const char c = press.key == Key::Char ? press.ch : 0;
  switch (screen) {
    case KeyScreen::Text:
      switch (press.key) {
        case Key::Char:
          if (c == ' ' && !keyboardTyping) return {};
          return {KeyIntent::Type, c};
        case Key::Backspace:
          return {KeyIntent::Erase};
        case Key::Enter:
          return {KeyIntent::Submit};
        case Key::Tab:
          return {KeyIntent::NextField};
        default:
          return {};
      }
    case KeyScreen::Choice:
      if (c >= '1' && c < '1' + optionCount) return {KeyIntent::Pick, c - '1'};
      return {};
    case KeyScreen::TrueFalse:
      if (c == 't' || c == 'T') return {KeyIntent::True};
      if (c == 'f' || c == 'F') return {KeyIntent::False};
      return {};
    case KeyScreen::FlipFront:
      return c == ' ' || press.key == Key::Enter ? KeyCommand{KeyIntent::Flip} : KeyCommand{};
    case KeyScreen::FlipBack:
      if (c == '1') return {KeyIntent::GotIt};
      if (c == '2') return {KeyIntent::StillLearning};
      return {};
    case KeyScreen::Answered:
      return press.key == Key::Enter ? KeyCommand{KeyIntent::Confirm} : KeyCommand{};
    case KeyScreen::Browse:
      return {};
  }
  return {};
}

}  // namespace learn
