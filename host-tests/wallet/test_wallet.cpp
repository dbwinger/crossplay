// /.crosspoint/wallet.json: what LEARN pays, how study days and the streak
// move, and what a torn, foreign or newer file does. Money must never be
// lost to a bad file or a clock that jumps backward.

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../../src/apps_local/wallet/WalletCore.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failures;
    std::printf("  FAIL: %s\n", what);
  }
}

using wallet::Answer;

wallet::Read parseText(const char* text, wallet::Wallet& w) { return wallet::parse(text, std::strlen(text), w); }

void testPaysByType() {
  wallet::Wallet w;
  wallet::recordAnswer(w, Answer::Flip, true, 20000);
  wallet::recordAnswer(w, Answer::Choice, true, 20000);
  wallet::recordAnswer(w, Answer::TrueFalse, true, 20000);
  wallet::recordAnswer(w, Answer::Written, true, 20000);
  check(w.balance == 120 && w.earned == 120, "flip 10 + choice 20 + true/false 20 + written 70");
  check(w.flip == 1 && w.choice == 1 && w.truefalse == 1 && w.written == 1, "one right answer of each type");
  check(w.answered == 4, "four answered");
}

void testWrongPaysNothingButCounts() {
  wallet::Wallet w;
  wallet::recordAnswer(w, Answer::Choice, false, 20000);
  check(w.balance == 0 && w.earned == 0, "a wrong answer pays nothing");
  check(w.answered == 1, "a wrong answer still counts as answered");
  check(w.studyDays == 0, "a wrong answer is not a study day");
}

void testStudyDaysAndStreak() {
  wallet::Wallet w;
  for (const int day : {100, 100, 101, 103}) wallet::recordAnswer(w, Answer::Flip, true, day);
  check(w.studyDays == 3, "three distinct study days");
  check(w.lastStudyDay == 103, "last study day 103");
  check(w.streakDays == 1, "a skipped day restarts the streak");
  check(wallet::streakAsOf(w, 103) == 1 && wallet::streakAsOf(w, 104) == 1, "the streak holds until a day is missed");
  check(wallet::streakAsOf(w, 105) == 0, "a missed day shows a streak of 0");

  wallet::Wallet run;
  for (const int day : {100, 101, 102}) wallet::recordAnswer(run, Answer::Flip, true, day);
  check(run.streakDays == 3, "three days in a row");
}

void testBackwardDayIgnored() {
  wallet::Wallet w;
  wallet::recordAnswer(w, Answer::Choice, true, 200);
  wallet::recordAnswer(w, Answer::Choice, true, 150);
  check(w.studyDays == 1 && w.lastStudyDay == 200, "a day before the last study day is not a new one");
  check(w.balance == 40, "but it still pays");
}

void testUnsetClockPaysWithoutDays() {
  wallet::Wallet w;
  wallet::recordAnswer(w, Answer::Written, true, -1);
  check(w.balance == 70, "an unset clock still pays");
  check(w.studyDays == 0 && w.lastStudyDay == -1 && w.earnedToday == 0, "but moves no day");
}

void testEarnedTodayRolls() {
  wallet::Wallet w;
  wallet::recordAnswer(w, Answer::Choice, true, 5);
  wallet::recordAnswer(w, Answer::Written, true, 6);
  check(wallet::earnedOn(w, 6) == 70, "today's money starts at zero on a new day");
  check(wallet::earnedOn(w, 5) == 0, "only the current day is kept");
  check(wallet::earnedOn(w, 7) == 0, "a day with no study shows zero");
}

void testOverridePaysWithoutAnswer() {
  wallet::Wallet w;
  wallet::recordAnswer(w, Answer::Written, false, 10);
  wallet::recordOverride(w, 10);
  check(w.balance == 70 && w.written == 1, "an overridden written answer pays 70");
  check(w.answered == 1, "and is not a second answer");
  check(w.studyDays == 1, "and makes it a study day");
}

void testSpendRefusesOverdraft() {
  wallet::Wallet w;
  w.balance = 100;
  check(!wallet::spend(w, 150) && w.balance == 100, "spending more than the balance is refused");
  check(wallet::spend(w, 100) && w.balance == 0, "spending exactly the balance works");
  check(!wallet::spend(w, -5) && w.balance == 0, "a negative spend is refused");
}

void testRoundTripPreservesUnknown() {
  wallet::Wallet w;
  check(parseText("WALLET 1\nbalance 325\nearned 4000\npets 3\nstreakDays 8\nlastStudyDay 20790\n", w) == wallet::Read::Ok, "parses");
  char buf[wallet::kMaxFileBytes];
  const size_t n = wallet::write(w, buf, sizeof(buf));
  check(n > 0, "writes");
  buf[n < sizeof(buf) ? n : sizeof(buf) - 1] = '\0';
  check(std::strstr(buf, "pets 3\n") != nullptr, "an unknown line survives a write");
  wallet::Wallet back;
  check(wallet::parse(buf, n, back) == wallet::Read::Ok, "reads back");
  check(back.balance == 325 && back.earned == 4000 && back.streakDays == 8 && back.lastStudyDay == 20790,
        "known fields survive the round trip");
  check(std::strcmp(back.extra, w.extra) == 0, "unknown lines survive the round trip");
}

// Every write is atomic, so a torn or garbled wallet means the read failed:
// saving on top of it would write his Money over with zero.
void testTornReadIsDamaged() {
  wallet::Wallet w;
  check(wallet::parse("WALLET 1\nbalance 500\nearned 9", 32, w) == wallet::Read::Damaged,
        "a wallet cut off mid-line is damaged");
  check(parseText("WALLET 1\nbalance 5x0\nearned 9\n", w) == wallet::Read::Damaged, "a garbled balance is damaged");
  check(parseText("WALLET 1\nearned 9\n", w) == wallet::Read::Damaged, "a wallet without a balance is damaged");
  check(parseText("WALLET 1\nbalance 7\n", w) == wallet::Read::Ok && w.balance == 7, "a whole wallet is fine");
}

void testBestStreakKept() {
  wallet::Wallet w;
  for (const int day : {100, 101, 102, 103, 104, 105, 106}) wallet::recordAnswer(w, Answer::Flip, true, day);
  wallet::recordAnswer(w, Answer::Flip, true, 110);
  check(w.streakDays == 1 && w.bestStreakDays == 7, "the best run of study days outlives a missed day");
  char buf[wallet::kMaxFileBytes];
  const size_t n = wallet::write(w, buf, sizeof(buf));
  wallet::Wallet back;
  check(wallet::parse(buf, n, back) == wallet::Read::Ok && back.bestStreakDays == 7, "and is saved");
}

void testBadHeader() {
  wallet::Wallet w;
  w.balance = 7;
  check(parseText("NOPE\nbalance 9\n", w) == wallet::Read::NotAWallet, "a foreign file is refused");
  check(w.balance == 0, "and leaves a zero wallet");
}

void testNewerVersionNotWritable() {
  wallet::Wallet w;
  check(parseText("WALLET 2\nbalance 40\n", w) == wallet::Read::Ok, "a newer wallet is read");
  check(w.balance == 40, "with its known fields");
  check(!wallet::writable(w), "but never written by this version");
  wallet::Wallet mine;
  check(wallet::writable(mine), "a wallet of this version is writable");
}

void testWriteTooSmall() {
  wallet::Wallet w;
  char buf[8];
  check(wallet::write(w, buf, sizeof(buf)) == 0, "a buffer too small writes nothing");
}

void testDayNumber() {
  check(wallet::dayNumber(1970, 1, 1) == 0, "the epoch is day 0");
  check(wallet::dayNumber(2026, 12, 8) == 20795, "2026-12-08 is day 20795");
  check(wallet::dayNumber(2024, 3, 1) - wallet::dayNumber(2024, 2, 28) == 2, "2024 is a leap year");
}

}  // namespace

void testCalendarPays() {
  using wallet::CalendarPay;
  check(wallet::kDailyTaskPay == 50 && wallet::kOneOffTaskPay == 50 && wallet::kDailyBonus == 70,
        "a daily task pays $50, a one-off $50, a cleared day $70");

  wallet::Wallet w;
  wallet::recordCalendar(w, CalendarPay::Daily, 20000);
  check(w.balance == 50 && w.earned == 50 && wallet::earnedOn(w, 20000) == 50, "a daily task pays 50 toward today");
  check(w.calDaily == 1, "a daily task is counted");
  wallet::recordCalendar(w, CalendarPay::OneOff, 20000);
  check(w.balance == 100 && w.calOneOff == 1, "a one-off pays 50 and is counted");
  wallet::recordCalendar(w, CalendarPay::Bonus, 20000);
  check(w.balance == 170 && w.calBonus == 1, "the bonus pays 70 and is counted");
  check(w.answered == 0 && w.studyDays == 0 && w.streakDays == 0 && w.lastStudyDay == -1,
        "a calendar task is not an answer or a study day");

  wallet::Wallet unset;
  wallet::recordCalendar(unset, CalendarPay::Daily, -1);
  check(unset.balance == 50 && unset.todayDay == -1 && unset.earnedToday == 0,
        "an unset clock pays without moving the day");

  char buf[wallet::kMaxFileBytes];
  const size_t n = wallet::write(w, buf, sizeof(buf));
  wallet::Wallet back;
  check(n > 0 && wallet::parse(buf, n, back) == wallet::Read::Ok && back.calDaily == 1 && back.calOneOff == 1 &&
            back.calBonus == 1,
        "the calendar counts survive a round trip");

  wallet::Wallet old;
  check(parseText("WALLET 1\nbalance 10\n", old) == wallet::Read::Ok && old.calDaily == 0 && old.calOneOff == 0 &&
            old.calBonus == 0,
        "a wallet from before the calendar reads with zero counts");
}

int main() {
  testCalendarPays();
  testPaysByType();
  testWrongPaysNothingButCounts();
  testStudyDaysAndStreak();
  testBackwardDayIgnored();
  testUnsetClockPaysWithoutDays();
  testEarnedTodayRolls();
  testOverridePaysWithoutAnswer();
  testSpendRefusesOverdraft();
  testRoundTripPreservesUnknown();
  testTornReadIsDamaged();
  testBestStreakKept();
  testBadHeader();
  testNewerVersionNotWritable();
  testWriteTooSmall();
  testDayNumber();
  std::printf("%s  wallet: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
