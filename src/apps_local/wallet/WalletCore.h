#pragma once

// The Money wallet LEARN pays into and CAMP TO EMPIRE spends from, at
// /.crosspoint/wallet.json (walletstore::kPath). Both apps read it fresh, change
// only their own fields and write it back; only one activity runs at a time,
// so the writes never interleave. See
// docs/superpowers/specs/2026-12-08-camp-to-empire-design.md.
//
// On the card it is text: a `WALLET <version>` header, then one `key value`
// line per field. A line this version does not know is kept verbatim and
// written back, so a newer app's fields survive an older one's write. Every
// write is atomic, so a wallet cut short or garbled means the read failed: it
// is Damaged, and nothing may be saved on top of it.
//
// A "day" is the local day number (days since 1970-01-01); -1 means the clock
// has never been set, and then Money is paid but no day-based field moves.
//
// Freestanding: host-tests/wallet drives it.

#include <cstddef>
#include <cstdint>

namespace wallet {

constexpr int kVersion = 1;
constexpr size_t kMaxFileBytes = 2048;
constexpr size_t kExtraBytes = 512;

enum class Answer : uint8_t { Flip, Choice, TrueFalse, Written };
constexpr int32_t kPay[4] = {10, 20, 20, 70};
constexpr int32_t kDailyTaskPay = 50;
constexpr int32_t kOneOffTaskPay = 50;
constexpr int32_t kDailyBonus = 70;  // every daily task CALENDAR had for the day, ticked

enum class CalendarPay : uint8_t { Daily, OneOff, Bonus };

struct Wallet {
  int version = kVersion;
  int64_t balance = 0;
  int64_t earned = 0;
  int32_t todayDay = -1;
  int32_t earnedToday = 0;
  int32_t flip = 0;
  int32_t choice = 0;
  int32_t truefalse = 0;
  int32_t written = 0;
  int32_t answered = 0;
  int32_t studyDays = 0;
  int32_t lastStudyDay = -1;
  int32_t streakDays = 0;
  int32_t bestStreakDays = 0;
  int32_t calDaily = 0;   // daily tasks paid in CALENDAR
  int32_t calOneOff = 0;  // one-off tasks paid in CALENDAR
  int32_t calBonus = 0;   // days every daily task was done
  char extra[kExtraBytes] = {};  // unknown lines, verbatim, each newline-terminated
};

enum class Read : uint8_t {
  Ok,
  NotAWallet,  // no `WALLET <n>` header: `out` is a fresh wallet
  Damaged,     // cut short, a known field garbled, or no balance: save nothing
};
Read parse(const char* text, size_t len, Wallet& out);

// Bytes written to `buf`, or 0 when `cap` cannot hold all of it.
size_t write(const Wallet& w, char* buf, size_t cap);

// False for a wallet written by a newer version: read it, never write it.
bool writable(const Wallet& w);

int32_t dayNumber(int year, int month, int day);

void recordAnswer(Wallet& w, Answer a, bool correct, int32_t today);
// A wrong written answer the player overrode as right: pays as a right one,
// without counting a second answer.
void recordOverride(Wallet& w, int32_t today);

// A CALENDAR payout: neither an answer nor a study day.
// CALENDAR decides when one is owed; this only pays and counts it.
void recordCalendar(Wallet& w, CalendarPay kind, int32_t today);
// False, leaving the balance alone, when `amount` is negative or more than it.
bool spend(Wallet& w, int64_t amount);

int64_t earnedOn(const Wallet& w, int32_t today);
// The run of study days still alive on `today`: 0 once a whole day is missed.
int32_t streakAsOf(const Wallet& w, int32_t today);

}  // namespace wallet
