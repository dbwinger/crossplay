// Host tests for src/apps_local/quiz/QuizCore: the deck format, fingerprints,
// grading, editing helpers, names and resumable sessions.

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/apps_local/quiz/QuizCore.h"

using namespace quiz;

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  ++checksRun;
  if (!condition) {
    ++checksFailed;
    std::printf("FAIL test_quiz.cpp:%d  %s\n", line, what);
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

void testResumeUnanswered() {
  const std::vector<uint64_t> p = {11, 22, 33};
  Session s;
  s.restore(p, {}, 7);
  const int first = s.current().card;
  const Progress saved = s.snapshot(p, false);
  Session t;
  t.restore(p, saved, 99);
  CHECK(t.current().card == first);
}

void testResumeAfterAnswerSkipsIt() {
  const std::vector<uint64_t> p = {11, 22, 33};
  Session s;
  s.restore(p, {}, 7);
  const int first = s.current().card;
  s.grade(true);  // promoted copy lands at the end: 3 cards < kPromoteGap
  const Progress saved = s.snapshot(p, true);
  Session t;
  t.restore(p, saved, 99);
  CHECK(t.current().card != first);
  CHECK(saved.queue.back().first == p[static_cast<size_t>(first)] && saved.queue.back().second == Mode::Written);
  CHECK(saved.answered == 1 && saved.right == 1);
}

void testEditedCardResets() {
  Progress saved;
  saved.learned = {11, 22};
  const std::vector<uint64_t> edited = {11, 99};
  Session t;
  t.restore(edited, saved, 1);
  CHECK(t.learned() == 1 && !t.finished());
  CHECK(t.current().card == 1 && t.current().mode == Mode::Choice);
  CHECK(learnedCount(edited, saved) == 1);
}

void testDeletedAndNewCards() {
  Progress saved;
  saved.learned = {11};
  saved.queue = {{22, Mode::Written}, {33, Mode::Choice}};
  const std::vector<uint64_t> now = {11, 22, 44};
  Session t;
  t.restore(now, saved, 1);
  CHECK(t.current().card == 1 && t.current().mode == Mode::Written);
  const Progress again = t.snapshot(now, false);
  CHECK(again.queue.size() == 2 && again.queue[1].first == 44 && again.queue[1].second == Mode::Choice);
}

void testCompleteAndDuplicates() {
  const std::vector<Card> cards = {{"a", "1"}, {"b", "2"}, {"a", "1"}};
  CHECK(uniqueCards(cards).size() == 2);
  Progress saved;
  saved.learned = {fingerprint(cards[0]), fingerprint(cards[1])};
  const std::vector<uint64_t> p = {fingerprint(cards[0]), fingerprint(cards[1])};
  Session t;
  t.restore(p, saved, 1);
  CHECK(t.complete() && t.learned() == 2);
}

// v1's sweep, through restore: every seed finishes with every card learned.
void testSessionsAlwaysFinish() {
  const std::vector<uint64_t> p = {1, 2, 3, 4, 5, 6, 7, 8};
  for (uint32_t seed = 1; seed < 200; ++seed) {
    Session s;
    s.restore(p, {}, seed);
    int steps = 0;
    uint32_t r = seed;
    while (!s.finished() && steps < 10000) {
      const Question& q = s.current();
      if (q.mode == Mode::Choice) CHECK(q.optionCount == 4 && q.options[q.correctOption] == q.card);
      r = r * 1103515245u + 12345u;
      s.grade((r >> 16) % 3 != 0);
      s.next();
      ++steps;
    }
    CHECK(s.complete() && s.learned() == 8);
  }
}

}  // namespace

int main() {
  testResumeUnanswered();
  testResumeAfterAnswerSkipsIt();
  testEditedCardResets();
  testDeletedAndNewCards();
  testCompleteAndDuplicates();
  testSessionsAlwaysFinish();
  testParseAndSerialize();
  testTruncation();
  testFingerprint();
  testAccentGrading();
  testUtf8Editing();
  testNames();
  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
