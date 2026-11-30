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

}  // namespace

int main() {
  testParseAndSerialize();
  testTruncation();
  testFingerprint();
  testAccentGrading();
  testUtf8Editing();
  testNames();
  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
