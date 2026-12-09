// Host tests for src/apps_local/learn/LearnCore: the deck format, fingerprints,
// grading, editing helpers, names and resumable sessions.

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/apps_local/learn/LearnCore.h"

using namespace learn;

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  ++checksRun;
  if (!condition) {
    ++checksFailed;
    std::printf("FAIL test_learn.cpp:%d  %s\n", line, what);
  }
}

#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_EQ_STR(a, b) check(std::string(a) == std::string(b), #a " == " #b, __LINE__)

void testParseAndSerialize() {
  const ParsedDeck d = parseDeck("één\tone\n\nbad\n cœur \t heart \r\n");
  CHECK(d.cards.size() == 2 && !d.truncated);
  CHECK_EQ_STR(d.cards[1].term, "cœur");
  CHECK_EQ_STR(serializeDeck(d.cards), "één\tone\ncœur\theart\n");
  CHECK(parseDeck(serializeDeck(d.cards)).cards.size() == 2);
}

void testTruncation() {
  std::string big;
  for (int i = 0; i < 1001; ++i) big += "t" + std::to_string(i) + "\td\n";
  CHECK(parseDeck(big).truncated && parseDeck(big).cards.size() == 1000);
  big.erase(big.rfind("t1000"));
  CHECK(!parseDeck(big).truncated);
}

void testFingerprint() {
  CHECK(fingerprint({"a", "b"}) == fingerprint({"a", "b"}));
  CHECK(fingerprint({"a", "b"}) != fingerprint({"a", "c"}));
  CHECK(fingerprint({"ab", ""}) != fingerprint({"a", "b"}));
  uint64_t back = 0;
  CHECK(parseFingerprintHex(fingerprintHex(0x00ab00000000cdefULL), back) && back == 0x00ab00000000cdefULL);
  CHECK_EQ_STR(fingerprintHex(0x1ULL), "0000000000000001");
  CHECK(!parseFingerprintHex("xyz", back));
}

void testAccentGrading() {
  CHECK(answersMatch("een", "één") && answersMatch("èèn", "één") && answersMatch("ÉÉN", "één"));
  CHECK(answersMatch("coeur", "cœur") && answersMatch("strasse", "straße"));
  CHECK(!answersMatch("eens", "één") && !answersMatch("", "één"));
  CHECK(accentsDiffer("een", "één") && !accentsDiffer("één", "één") && !accentsDiffer("Één!", "één"));
}

void testUtf8Editing() {
  std::string t = "caf";
  CHECK(appendLimited(t, "é", 64));
  CHECK_EQ_STR(t, "café");
  eraseLastChar(t);
  CHECK_EQ_STR(t, "caf");
  std::string full(63, 'a');
  CHECK(!appendLimited(full, "é", 64) && full.size() == 63);
  CHECK(appendLimited(full, "b", 64) && full.size() == 64);
}

void testNames() {
  const std::vector<std::string> have = {"Spanish", "Bio 101"};
  CHECK(validateDeckName("Dutch", have) == NameError::None);
  CHECK(validateDeckName("  ", have) == NameError::Empty);
  CHECK(validateDeckName("spanish", have) == NameError::Taken);
  CHECK(validateDeckName("Spanish", have, "Spanish") == NameError::None);
  CHECK(validateDeckName("a/b", have) == NameError::BadChar);
  CHECK(validateDeckName(".hidden", have) == NameError::LeadingDot);
  CHECK(validateDeckName("name.", have) == NameError::BadEnding);
  CHECK(validateDeckName(std::string(33, 'x'), have) == NameError::TooLong);
  CHECK(validateDeckName("Français", have) == NameError::None);
  CHECK_EQ_STR(nameErrorText(NameError::Taken), "NAME TAKEN");
}

// --- Rounds (v3) -------------------------------------------------------------------

struct Fixture {
  std::vector<Card> cards;
  std::vector<int> study;
  std::vector<uint64_t> prints;
  explicit Fixture(const int n) {
    for (int i = 0; i < n; ++i) cards.push_back({"term" + std::to_string(i), "def" + std::to_string(i)});
    finish();
  }
  explicit Fixture(std::vector<Card> c) : cards(std::move(c)) { finish(); }
  void finish() {
    study = uniqueCards(cards);
    prints.clear();
    for (const int i : study) prints.push_back(fingerprint(cards[static_cast<size_t>(i)]));
  }
  void start(Study& s, const Settings& set, const Progress& p = Progress{}, const uint32_t seed = 7) const {
    s.restore(cards, study, prints, p, set, seed);
  }
};

Settings only(std::initializer_list<QType> types) {
  Settings s;
  for (bool& t : s.types) t = false;
  for (const QType t : types) s.types[static_cast<int>(t)] = true;
  return s;
}

void answer(Study& s, const bool right) {
  s.grade(right);
  s.next();
}

void testRoundTakesRoundLengthUnlearned() {
  const Fixture f(10);
  Progress p;
  CardState done;
  done.learned = true;
  p.cards = {{f.prints[0], done}, {f.prints[1], done}};
  Study s;
  f.start(s, Settings{}, p);
  CHECK(s.phase() == Phase::Asking && s.roundSize() == 7 && s.roundNumber() == 1);
  for (const int c : s.summary().cards) CHECK(!s.state(c).learned);
  CHECK(s.learned() == 2 && s.total() == 10);
}

void testMissComesBackLaterInRound() {
  const Fixture f(10);
  Settings set;
  set.shuffle = false;
  Study s;
  f.start(s, set);
  const int first = s.current().card;
  CHECK(s.roundDone() == 0 && s.roundPosition() == 1);
  answer(s, false);
  CHECK(s.current().card != first && s.roundDone() == 0 && s.roundPosition() == 1);
  s.grade(true);
  CHECK(s.roundDone() == 1);
  s.next();
  CHECK(s.roundPosition() == 2);
  bool seenAgain = false;
  int steps = 0;
  while (s.phase() == Phase::Asking && steps++ < 100) {
    seenAgain = seenAgain || s.current().card == first;
    answer(s, true);
  }
  CHECK(seenAgain && s.phase() == Phase::RoundDone && s.roundDone() == 7 && s.roundPosition() == 7);
  CHECK(s.summary().firstTry == 6 && s.summary().size == 7);
}

void testRoundDoneThenNextRoundStartsAfterCursor() {
  const Fixture f(14);
  Settings set;
  set.shuffle = false;
  Study s;
  f.start(s, set);
  while (s.phase() == Phase::Asking) answer(s, true);
  std::vector<int> first = s.summary().cards;
  s.startNextRound();
  CHECK(s.phase() == Phase::Asking && s.roundNumber() == 2 && s.rounds() == 1);
  for (const int c : s.summary().cards) {
    for (const int d : first) CHECK(c != d);
  }
  CHECK(first.size() == 7 && first.front() == 0);
}

void testLearnedMidRoundLeaves() {
  const Fixture f(5);
  Settings set = only({QType::Choice});
  set.mcGoal = 1;
  set.roundLength = 5;
  Study s;
  f.start(s, set);
  const int first = s.current().card;
  answer(s, true);
  CHECK(s.state(first).learned);
  int again = 0;
  while (s.phase() == Phase::Asking) {
    again += s.current().card == first ? 1 : 0;
    answer(s, true);
  }
  CHECK(again == 0);
  CHECK(s.summary().learnedNow.size() == 5 && s.summary().learnedNow[0]);
}

void testDeckDoneWhenAllLearned() {
  const Fixture f(5);
  Settings set = only({QType::Choice});
  set.mcGoal = 1;
  set.roundLength = 5;
  Study s;
  f.start(s, set);
  while (s.phase() == Phase::Asking) answer(s, true);
  CHECK(s.phase() == Phase::DeckDone && s.learned() == 5);
}

void testStreakAndBest() {
  const Fixture f(10);
  const Settings set = only({QType::Written});
  Study s;
  f.start(s, set);
  for (int i = 0; i < 3; ++i) answer(s, true);
  CHECK(s.streak() == 3 && s.bestStreak() == 3);
  const int card = s.current().card;
  s.grade(false);
  CHECK(s.streak() == 0 && s.bestStreak() == 3 && s.canOverride());
  CHECK(s.state(card).written == 0);
  s.overrideLast();
  CHECK(s.streak() == 4 && s.bestStreak() == 4 && !s.canOverride());
  CHECK(s.state(card).written == 1 && s.right() == 4 && s.answered() == 4);
  s.next();
  CHECK(s.summary().firstTry >= 0);
}

void testOverrideNotOfferedWhenOff() {
  const Fixture f(4);
  Settings set = only({QType::Written});
  set.allowOverride = false;
  Study s;
  f.start(s, set);
  s.grade(false);
  CHECK(!s.canOverride());
}

void testChooseTypeRules() {
  CHECK(chooseType(only({QType::Written}), CardState{}, true, 5) == QType::Written);
  CHECK(chooseType(only({QType::Flip}), CardState{}, true, 5) == QType::Flip);
  bool sawChoice = false;
  bool sawTf = false;
  for (uint32_t r = 0; r < 40; ++r) {
    const QType t = chooseType(only({QType::Choice, QType::TrueFalse}), CardState{}, true, r * 2654435761u);
    CHECK(t == QType::Choice || t == QType::TrueFalse);
    sawChoice = sawChoice || t == QType::Choice;
    sawTf = sawTf || t == QType::TrueFalse;
  }
  CHECK(sawChoice && sawTf);
  CardState fresh;
  CardState seasoned;
  seasoned.mc = 3;
  bool written = false;
  bool choice = false;
  for (uint32_t r = 0; r < 60; ++r) {
    CHECK(chooseType(Settings{}, fresh, true, r * 2654435761u) == QType::Choice);
    const QType t = chooseType(Settings{}, seasoned, true, r * 2654435761u);
    written = written || t == QType::Written;
    choice = choice || t == QType::Choice;
  }
  CHECK(written && choice);
  CHECK(chooseType(Settings{}, fresh, false, 3) == QType::Written);
  CHECK(chooseType(only({QType::Choice, QType::TrueFalse}), fresh, false, 3) == QType::Flip);
}

void testOneCardDeckNeverOffersChoice() {
  const Fixture f(1);
  Study s;
  f.start(s, only({QType::Choice, QType::TrueFalse}));
  CHECK(s.phase() == Phase::Asking && s.current().type == QType::Flip);
}

void testIdenticalAnswersFallBack() {
  const Fixture f(std::vector<Card>{{"same", "a"}, {"Same", "b"}});
  Study s;
  f.start(s, Settings{});
  CHECK(s.current().type == QType::Written);
}

void testChoiceOptionsAreDistinctAnswers() {
  const Fixture f(std::vector<Card>{{"one", "1"}, {"One", "2"}, {"two", "3"}, {"three", "4"}, {"four", "5"}});
  for (uint32_t seed = 1; seed < 60; ++seed) {
    Study s;
    f.start(s, only({QType::Choice}), Progress{}, seed);
    const Question& q = s.current();
    CHECK(q.type == QType::Choice && q.optionCount >= 2 && q.options[q.correctOption] == q.card);
    for (int i = 0; i < q.optionCount; ++i) {
      for (int j = i + 1; j < q.optionCount; ++j) {
        CHECK(!choiceMatches(s.answerOf(q.options[i], q.dir), s.answerOf(q.options[j], q.dir)));
      }
    }
  }
}

void testTrueFalseCandidateDiffersWhenFalse() {
  const Fixture f(6);
  Settings set = only({QType::TrueFalse});
  set.roundLength = 5;
  bool sawTrue = false;
  bool sawFalse = false;
  for (uint32_t seed = 1; seed < 40; ++seed) {
    Study s;
    f.start(s, set, Progress{}, seed);
    const Question& q = s.current();
    CHECK(q.type == QType::TrueFalse && q.candidate >= 0);
    if (q.candidateTrue) {
      sawTrue = true;
      CHECK(q.candidate == q.card);
    } else {
      sawFalse = true;
      CHECK(s.answerOf(q.candidate, q.dir) != s.answerOf(q.card, q.dir));
    }
  }
  CHECK(sawTrue && sawFalse);
}

void testDirections() {
  bool term = false;
  bool definition = false;
  for (uint32_t r = 0; r < 50; ++r) {
    const Direction d = chooseDirection(AnswerWith::Both, r * 2654435761u);
    term = term || d == Direction::AnswerTerm;
    definition = definition || d == Direction::AnswerDefinition;
    CHECK(chooseDirection(AnswerWith::Term, r) == Direction::AnswerTerm);
    CHECK(chooseDirection(AnswerWith::Definition, r) == Direction::AnswerDefinition);
  }
  CHECK(term && definition);
  const Fixture f(3);
  Settings set;
  set.answerWith = AnswerWith::Definition;
  Study s;
  f.start(s, set);
  const int c = s.current().card;
  CHECK_EQ_STR(s.promptOf(c, s.current().dir), f.cards[static_cast<size_t>(c)].term);
  CHECK_EQ_STR(s.answerOf(c, s.current().dir), f.cards[static_cast<size_t>(c)].definition);
}

void testSnapshotResumesSameQuestions() {
  const Fixture f(10);
  Settings set;
  for (bool& t : set.types) t = true;
  set.answerWith = AnswerWith::Both;
  Study s;
  f.start(s, set);
  answer(s, true);
  answer(s, false);
  const Progress p = s.snapshot();
  Study t;
  f.start(t, set, p, 99);
  int steps = 0;
  while (s.phase() == Phase::Asking && steps++ < 100) {
    CHECK(t.phase() == Phase::Asking);
    CHECK(t.current().card == s.current().card && t.current().type == s.current().type &&
          t.current().dir == s.current().dir);
    answer(s, true);
    answer(t, true);
  }
  CHECK(t.phase() == s.phase() && t.roundNumber() == s.roundNumber() && t.answered() == s.answered());
  CHECK(t.streak() == s.streak() && t.summary().firstTry == s.summary().firstTry);
}

void testEditedCardDropsOut() {
  Fixture f(5);
  Settings set;
  set.shuffle = false;
  Study s;
  f.start(s, set);
  answer(s, true);  // card 0 now has mc 1
  const Progress p = s.snapshot();
  const uint64_t old = f.prints[0];
  f.cards[0].definition = "changed";
  f.finish();
  Study t;
  f.start(t, set, p);
  CHECK(t.state(0).mc == 0 && !t.state(0).learned);
  const Progress again = t.snapshot();
  for (const auto& entry : again.cards) CHECK(entry.first != old);
  for (const Pending& q : again.left) CHECK(q.print != old);
}

void testPruneDropsMissingCards() {
  Progress p;
  CardState c;
  c.mc = 2;
  p.cards = {{11, c}, {22, c}};
  p.roundCards = {11, 22};
  p.roundMissed = {22};
  p.roundLearned = {22};
  p.left = {Pending{22, QType::Written, Direction::AnswerTerm}, Pending{11, QType::Choice, Direction::AnswerTerm}};
  p.answered = 4;
  const Progress q = prune(p, {11, 33});
  CHECK(q.cards.size() == 1 && q.cards[0].first == 11);
  CHECK(q.roundCards.size() == 1 && q.roundMissed.empty() && q.roundLearned.empty());
  CHECK(q.left.size() == 1 && q.left[0].print == 11 && q.answered == 4);
}

// Final review: Back or sleep on the last verdict of a round saved an empty
// round that resumed as the next one, skipping the recap and a round count.
void testSavedAtRoundEndResumesAtTheRecap() {
  const Fixture f(5);
  Settings set = only({QType::Flip});
  set.roundLength = 5;
  Study s;
  f.start(s, set);
  for (int i = 0; i < 4; ++i) answer(s, true);
  s.grade(true);
  CHECK(s.rounds() == 1);
  const Progress p = s.snapshot();
  Study t;
  f.start(t, set, p, 3);
  CHECK(t.phase() == Phase::RoundDone && t.rounds() == 1 && t.roundNumber() == 1 && t.summary().size == 5);
  t.startNextRound();
  CHECK(t.roundNumber() == 2 && t.rounds() == 1);
}

// Final review: types turned off mid-round no longer get asked on resume.
void testDisabledTypeIsRepickedOnResume() {
  const Fixture f(6);
  Study s;
  f.start(s, only({QType::Written}));
  const Progress p = s.snapshot();
  Study t;
  f.start(t, only({QType::Choice}), p);
  int steps = 0;
  while (t.phase() == Phase::Asking && steps++ < 40) {
    CHECK(t.current().type == QType::Choice);
    answer(t, true);
  }
}

// Final review: a fallback question counts as what was actually asked.
void testFallbackCountsWhatWasAsked() {
  const Fixture f(1);
  Progress p;
  p.roundNumber = 1;
  p.roundCards = {f.prints[0]};
  p.left = {Pending{f.prints[0], QType::Choice, Direction::AnswerTerm}};
  Study s;
  f.start(s, Settings{}, p);
  CHECK(s.current().type == QType::Written);
  s.grade(false);
  CHECK(s.canOverride());
  s.overrideLast();
  CHECK(s.state(0).written == 1 && s.state(0).mc == 0);
}

void testStrictIgnoresTypographicPunctuation() {
  CHECK(strictMatch("c'est",
                    "c\xe2\x80\x99"
                    "est"));                                     // curly apostrophe
  CHECK(strictMatch("\"oui\"", "\xe2\x80\x9coui\xe2\x80\x9d"));  // curly quotes
  CHECK(strictMatch("a - b", "a \xe2\x80\x93 b"));               // en dash
  CHECK(strictMatch("ca va", "ca\xc2\xa0va"));                   // no-break space
  CHECK(strictMatch("strasse",
                    "stra\xc3\x9f"
                    "e"));  // ß
  CHECK(!strictMatch("cest",
                     "c\xe2\x80\x99"
                     "est"));
}

void testSymbolOnlyAnswersCanBeTyped() {
  CHECK(answersMatch("%", "%") && gradeTyped("%", "%", true));
  CHECK(!answersMatch("", "%") && !answersMatch("$", "%"));
}

void testMigrateV1KeepsLearned() {
  Settings set;
  const Progress p = migrateV1({11, 22}, 9, 5, set);
  CHECK(p.cards.size() == 2 && p.answered == 9 && p.right == 5 && p.left.empty());
  for (const auto& entry : p.cards) CHECK(entry.second.learned && entry.second.written == 7);
  CHECK(learnedCount({11, 22, 33}, p, set) == 2);
  set.writtenGoal = 10;
  CHECK(learnedCount({11, 22, 33}, p, set) == 2);
}

void testLearnedCountAppliesLoweredGoals() {
  Settings set;
  Progress p;
  CardState c;
  c.mc = 5;
  p.cards = {{11, c}};
  CHECK(learnedCount({11}, p, set) == 0);
  set.mcGoal = 5;
  CHECK(learnedCount({11}, p, set) == 1);
}

// Every seed, every type on, a third of answers wrong: the deck is always learned.
void testRoundsAlwaysFinish() {
  const Fixture f(8);
  Settings set;
  for (bool& t : set.types) t = true;
  set.answerWith = AnswerWith::Both;
  for (uint32_t seed = 1; seed < 60; ++seed) {
    Study s;
    f.start(s, set, Progress{}, seed);
    uint32_t r = seed;
    int steps = 0;
    while (s.phase() != Phase::DeckDone && steps++ < 20000) {
      if (s.phase() == Phase::RoundDone) {
        s.startNextRound();
        continue;
      }
      const Question& q = s.current();
      if (q.type == QType::Choice) CHECK(q.optionCount == 4 && q.options[q.correctOption] == q.card);
      r = r * 1103515245u + 12345u;
      answer(s, (r >> 16) % 3 != 0);
    }
    CHECK(s.phase() == Phase::DeckDone && s.learned() == 8);
  }
}

// Final review: FAT compares names with accented capitals folded, so a name
// differing only there would replace the other deck's file.
void testAccentedCaseNameIsTaken() {
  const std::vector<std::string> have = {"\xc3\x89tude", "\xc5\x92uvre"};  // Étude, Œuvre
  CHECK(validateDeckName("\xc3\xa9tude", have) == NameError::Taken);       // étude
  CHECK(validateDeckName("\xc5\x93uvre", have) == NameError::Taken);       // œuvre
  CHECK(validateDeckName("etude", have) == NameError::None);               // a different file
}

// Final review: multiple choice keeps accents; ou and où are different answers.
void testChoiceKeepsAccents() {
  CHECK(!choiceMatches("ou", "o\xc3\xb9"));
  CHECK(choiceMatches("o\xc3\xb9", "o\xc3\xb9"));
  CHECK(choiceMatches("Paris", "paris"));
}

// Final review: imported text the keyboard cannot type must still be matchable.
void testTypedAnswersIgnoreUntypeablePunctuation() {
  CHECK(answersMatch("l'eau",
                     "l\xe2\x80\x99"
                     "eau"));  // curly apostrophe
  CHECK(answersMatch("ca va",
                     "\xc3\xa7"
                     "a\xc2\xa0va"));                   // no-break space
  CHECK(answersMatch("oui", "\xc2\xab oui \xc2\xbb"));  // guillemets
  CHECK(answersMatch("een",
                     "e\xcc\x81"
                     "e\xcc\x81n"));  // NFD één
  CHECK(typedLimit(std::string(100, 'x')) >= 100);
  CHECK(typedLimit("kort") == kMaxTermBytes);
}

void testByteOrderMarkIsDropped() {
  const ParsedDeck d = parseDeck("\xef\xbb\xbftermA\tdef\n");
  CHECK(d.cards.size() == 1 && d.cards[0].term == "termA");
}

// --- Settings, grading, mastery (v3) ---------------------------------------------

bool on(const Settings& s, QType t) { return s.types[static_cast<int>(t)]; }

void testSettingsDefaults() {
  const Settings s;
  CHECK(on(s, QType::Choice) && on(s, QType::Written) && !on(s, QType::TrueFalse) && !on(s, QType::Flip));
  CHECK(s.answerWith == AnswerWith::Term && s.roundLength == 7);
  CHECK(s.shuffle && s.smartGrading && !s.retype && s.allowOverride);
  CHECK(s.mcGoal == 15 && s.writtenGoal == 7);
}

void testLastTypeCannotBeTurnedOff() {
  Settings s;
  CHECK(setType(s, QType::Flip, true));
  CHECK(setType(s, QType::Choice, false) && setType(s, QType::Written, false));
  CHECK(!setType(s, QType::Flip, false));
  CHECK(on(s, QType::Flip));
}

void testSanitized() {
  Settings s;
  s.mcGoal = 0;
  s.writtenGoal = 99;
  s.roundLength = 6;
  for (bool& t : s.types) t = false;
  const Settings c = sanitized(s);
  CHECK(c.mcGoal == 1 && c.writtenGoal == 30 && c.roundLength == 7);
  CHECK(on(c, QType::Choice) && on(c, QType::Written));
  s.roundLength = 200;
  CHECK(sanitized(s).roundLength == 20);
}

void testRoundLengthCycles() {
  CHECK(nextRoundLength(5) == 7 && nextRoundLength(7) == 10 && nextRoundLength(10) == 20 && nextRoundLength(20) == 5);
}

void testStrictGrading() {
  CHECK(strictMatch("\xc3\x89\xc3\xa9n", "\xc3\xa9\xc3\xa9n"));  // Één vs één
  CHECK(strictMatch("de  hond ", "de hond"));
  CHECK(!strictMatch("een", "\xc3\xa9\xc3\xa9n"));
  CHECK(!strictMatch("cest", "c'est"));
  CHECK(strictMatch("e\xcc\x81\xc3\xa9n", "\xc3\xa9\xc3\xa9n"));  // NFD composes first
}

void testGradeTyped() {
  CHECK(gradeTyped("een", "\xc3\xa9\xc3\xa9n", true));
  CHECK(!gradeTyped("een", "\xc3\xa9\xc3\xa9n", false));
  CHECK(!gradeTyped("", "x", false) && !gradeTyped("", "x", true));
}

void testCorrectRecognitionAddsToMc() {
  const Settings s;
  for (const QType t : {QType::Choice, QType::TrueFalse, QType::Flip}) {
    CardState c;
    applyAnswer(c, t, true, s);
    CHECK(c.mc == 1 && c.written == 0 && isRecognition(t));
  }
  CardState w;
  applyAnswer(w, QType::Written, true, s);
  CHECK(w.written == 1 && w.mc == 0 && !isRecognition(QType::Written));
}

void testWrongTakesOneAwayFloorZero() {
  const Settings s;
  CardState c;
  applyAnswer(c, QType::Written, false, s);
  CHECK(c.written == 0);
  c.written = 3;
  applyAnswer(c, QType::Written, false, s);
  CHECK(c.written == 2);
  c.mc = 4;
  applyAnswer(c, QType::Flip, false, s);
  CHECK(c.mc == 3 && c.written == 2);
}

void testLearnedAtGoal() {
  const Settings s;
  CardState c;
  c.mc = 14;
  applyAnswer(c, QType::Choice, true, s);
  CHECK(c.learned);
  CardState w;
  w.written = 6;
  applyAnswer(w, QType::Written, true, s);
  CHECK(w.learned);
}

void testLearnedStaysWhenGoalRaised() {
  Settings s;
  CardState c;
  c.written = 6;
  applyAnswer(c, QType::Written, true, s);
  s.writtenGoal = 10;
  relearn(c, s);
  CHECK(c.learned);
  applyAnswer(c, QType::Written, false, s);
  CHECK(c.learned);
}

void testLoweringGoalLearns() {
  Settings s;
  CardState c;
  c.mc = 5;
  relearn(c, s);
  CHECK(!c.learned);
  s.mcGoal = 5;
  relearn(c, s);
  CHECK(c.learned);
}

void testOverrideNetsAsIfRight() {
  const Settings s;
  CardState c;
  c.written = 3;
  const CardState before = c;
  applyAnswer(c, QType::Written, false, s);
  CHECK(c.written == 2);
  applyOverride(c, before, s);
  CHECK(c.written == 4);
  CardState z;
  const CardState zeroBefore = z;
  applyAnswer(z, QType::Written, false, s);  // floored at 0: the miss took nothing
  applyOverride(z, zeroBefore, s);
  CHECK(z.written == 1);
}

void testFolderPlan() {
  CHECK(planFolder(true, true) == FolderPlan::UseLearn);
  CHECK(planFolder(true, false) == FolderPlan::UseLearn);
  CHECK(planFolder(false, true) == FolderPlan::MoveQuiz);
  CHECK(planFolder(false, false) == FolderPlan::Seed);
  CHECK(showOldDecksNotice(true, true));
  CHECK(!showOldDecksNotice(false, true));
  CHECK(!showOldDecksNotice(true, false));
}

}  // namespace

void testKeyCommand() {
  using hwkb::Key;
  using hwkb::Press;
  const Press esc{Key::Escape, 0};
  const Press enter{Key::Enter, 0};
  const Press bs{Key::Backspace, 0};
  const Press tab{Key::Tab, 0};
  const Press other{Key::Other, 0};
  const Press right{Key::Right, 0};
  auto ch = [](char c) { return Press{Key::Char, c}; };
  auto is = [](KeyCommand c, KeyIntent i, int v = 0) { return c.intent == i && c.value == v; };
  // Escape is Back everywhere.
  for (KeyScreen s : {KeyScreen::Text, KeyScreen::Choice, KeyScreen::TrueFalse, KeyScreen::FlipFront,
                      KeyScreen::FlipBack, KeyScreen::Answered, KeyScreen::Browse}) {
    CHECK(is(keyCommand(s, esc, 4, true), KeyIntent::Back));
  }
  // Text fields.
  CHECK(is(keyCommand(KeyScreen::Text, ch('a'), 0, true), KeyIntent::Type, 'a'));
  CHECK(is(keyCommand(KeyScreen::Text, ch(' '), 0, true), KeyIntent::Type, ' '));
  // Until a keyboard has typed a letter, a Space is a page turner's, not typing.
  CHECK(is(keyCommand(KeyScreen::Text, ch(' '), 0, false), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::Text, ch('a'), 0, false), KeyIntent::Type, 'a'));
  CHECK(is(keyCommand(KeyScreen::FlipFront, ch(' '), 0, false), KeyIntent::Flip));
  CHECK(is(keyCommand(KeyScreen::Text, bs, 0, true), KeyIntent::Erase));
  CHECK(is(keyCommand(KeyScreen::Text, enter, 0, true), KeyIntent::Submit));
  CHECK(is(keyCommand(KeyScreen::Text, tab, 0, true), KeyIntent::NextField));
  CHECK(is(keyCommand(KeyScreen::Text, other, 0, true), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::Text, right, 0, true), KeyIntent::None));
  // Multiple choice: 1..optionCount.
  CHECK(is(keyCommand(KeyScreen::Choice, ch('1'), 4, true), KeyIntent::Pick, 0));
  CHECK(is(keyCommand(KeyScreen::Choice, ch('4'), 4, true), KeyIntent::Pick, 3));
  CHECK(is(keyCommand(KeyScreen::Choice, ch('4'), 3, true), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::Choice, ch('0'), 4, true), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::Choice, enter, 4, true), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::Choice, ch(' '), 4, true), KeyIntent::None));
  // True or false.
  CHECK(is(keyCommand(KeyScreen::TrueFalse, ch('t'), 0, true), KeyIntent::True));
  CHECK(is(keyCommand(KeyScreen::TrueFalse, ch('T'), 0, true), KeyIntent::True));
  CHECK(is(keyCommand(KeyScreen::TrueFalse, ch('f'), 0, true), KeyIntent::False));
  CHECK(is(keyCommand(KeyScreen::TrueFalse, ch('F'), 0, true), KeyIntent::False));
  CHECK(is(keyCommand(KeyScreen::TrueFalse, ch('1'), 0, true), KeyIntent::None));
  // Flip cards.
  CHECK(is(keyCommand(KeyScreen::FlipFront, ch(' '), 0, true), KeyIntent::Flip));
  CHECK(is(keyCommand(KeyScreen::FlipFront, enter, 0, true), KeyIntent::Flip));
  CHECK(is(keyCommand(KeyScreen::FlipFront, ch('1'), 0, true), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::FlipBack, ch('1'), 0, true), KeyIntent::GotIt));
  CHECK(is(keyCommand(KeyScreen::FlipBack, ch('2'), 0, true), KeyIntent::StillLearning));
  CHECK(is(keyCommand(KeyScreen::FlipBack, ch(' '), 0, true), KeyIntent::None));
  // A verdict or the recap: Enter is Next.
  CHECK(is(keyCommand(KeyScreen::Answered, enter, 0, true), KeyIntent::Confirm));
  CHECK(is(keyCommand(KeyScreen::Answered, ch('1'), 0, true), KeyIntent::None));
  // Lists and menus take only Escape.
  CHECK(is(keyCommand(KeyScreen::Browse, ch('a'), 0, true), KeyIntent::None));
  CHECK(is(keyCommand(KeyScreen::Browse, enter, 0, true), KeyIntent::None));
}


// --- What each answer was, for the wallet ----------------------------------------

void testGradeReportsType() {
  const Fixture f(6);
  Study s;
  CHECK(!s.lastAnswered().valid);
  f.start(s, only({QType::Flip}));
  s.grade(true);
  const Answered& flip = s.lastAnswered();
  CHECK(flip.valid && flip.type == QType::Flip && flip.correct && !flip.override);
  s.next();

  Study w;
  f.start(w, only({QType::Written}));
  w.grade(false);
  const Answered& written = w.lastAnswered();
  CHECK(written.valid && written.type == QType::Written && !written.correct && !written.override);
}

void testOverrideReportsWrittenOnce() {
  const Fixture f(6);
  Study s;
  f.start(s, only({QType::Written}));
  s.grade(false);
  s.overrideLast();
  const Answered& a = s.lastAnswered();
  CHECK(a.valid && a.type == QType::Written && a.correct && a.override);
  const int right = s.right();
  s.overrideLast();
  CHECK(s.right() == right);
}

int main() {
  testGradeReportsType();
  testOverrideReportsWrittenOnce();
  testKeyCommand();
  testFolderPlan();
  testSettingsDefaults();
  testLastTypeCannotBeTurnedOff();
  testSanitized();
  testRoundLengthCycles();
  testStrictGrading();
  testGradeTyped();
  testCorrectRecognitionAddsToMc();
  testWrongTakesOneAwayFloorZero();
  testLearnedAtGoal();
  testLearnedStaysWhenGoalRaised();
  testLoweringGoalLearns();
  testOverrideNetsAsIfRight();
  testAccentedCaseNameIsTaken();
  testChoiceKeepsAccents();
  testTypedAnswersIgnoreUntypeablePunctuation();
  testByteOrderMarkIsDropped();
  testRoundTakesRoundLengthUnlearned();
  testMissComesBackLaterInRound();
  testRoundDoneThenNextRoundStartsAfterCursor();
  testLearnedMidRoundLeaves();
  testDeckDoneWhenAllLearned();
  testStreakAndBest();
  testOverrideNotOfferedWhenOff();
  testChooseTypeRules();
  testOneCardDeckNeverOffersChoice();
  testIdenticalAnswersFallBack();
  testChoiceOptionsAreDistinctAnswers();
  testTrueFalseCandidateDiffersWhenFalse();
  testDirections();
  testSnapshotResumesSameQuestions();
  testEditedCardDropsOut();
  testMigrateV1KeepsLearned();
  testPruneDropsMissingCards();
  testSavedAtRoundEndResumesAtTheRecap();
  testDisabledTypeIsRepickedOnResume();
  testFallbackCountsWhatWasAsked();
  testStrictIgnoresTypographicPunctuation();
  testSymbolOnlyAnswersCanBeTyped();
  testLearnedCountAppliesLoweredGoals();
  testRoundsAlwaysFinish();
  testParseAndSerialize();
  testTruncation();
  testFingerprint();
  testAccentGrading();
  testUtf8Editing();
  testNames();
  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
