#pragma once
// CALENDAR's model, and the arithmetic of when things happen and what a tick
// pays. See docs/superpowers/specs/2026-12-16-calendar-design.md.
//
// A "day" is a local day number (days since 1970-01-01, as wallet::dayNumber)
// in the device's zone; -1 means no day (the clock is unset). A minute is
// minutes after local midnight. Instants are absolute UTC seconds, because
// deep sleep is a chip reset.
//
// Freestanding C++17: host-tests/calendar drives all of it.
#include <cstdint>

namespace calcore {

constexpr int kTitleMax = 48;  // bytes, including the NUL
constexpr int kMaxEvents = 256;
constexpr int kMaxReminders = 128;
constexpr int kMaxDaily = 32;
constexpr int kMaxOneOff = 64;
constexpr int kMaxExceptions = 8;  // per event
constexpr int kMaxDoneAhead = 8;   // per reminder, see Reminder
constexpr int kHistoryDays = 35;
constexpr int kMaxMissed = 8;
constexpr int kMaxPaid = kMaxDaily * 2;
constexpr int kDefaultAlertMinute = 9 * 60;
constexpr int kNoTime = -1;  // an all-day event, an untimed reminder

enum class Repeat : uint8_t { None, Daily, Weekly, Monthly, Yearly };
enum class Lead : uint8_t { None, AtStart, Min5, Min10, Min15, Min30, Hour1, Day1 };
constexpr int kRepeatCount = 5;
constexpr int kLeadCount = 8;
enum : uint8_t { KindEvent = 0, KindReminder = 1 };

struct Event {
  uint32_t id = 0;
  int32_t day = 0;  // the first occurrence
  int16_t startMin = kNoTime;
  int16_t endMin = kNoTime;
  Repeat repeat = Repeat::None;
  Lead lead = Lead::None;
  bool beep = false;
  int32_t exceptions[kMaxExceptions] = {};  // occurrences deleted one at a time
  uint8_t exceptionCount = 0;
  int64_t snoozeUntilUtc = 0;  // 0: no snooze pending
  char title[kTitleMax] = {};
  bool used = false;
};

// Done is per occurrence: every occurrence before doneBefore is done, and
// doneAhead lists done occurrences at or after it.
struct Reminder {
  uint32_t id = 0;
  int32_t day = 0;
  int16_t timeMin = kNoTime;
  Repeat repeat = Repeat::None;
  bool beep = false;
  int32_t doneBefore = 0;
  int32_t doneAhead[kMaxDoneAhead] = {};
  uint8_t doneAheadCount = 0;
  int64_t snoozeUntilUtc = 0;
  char title[kTitleMax] = {};
  bool used = false;
};

struct DailyTask {
  uint32_t id = 0;
  uint8_t days = 0x7F;  // bit 0 Sunday .. bit 6 Saturday
  char title[kTitleMax] = {};
  bool used = false;
};

struct OneOff {
  uint32_t id = 0;
  int32_t day = 0;       // the day it was added to
  int32_t doneDay = -1;  // -1: open
  bool paid = false;
  char title[kTitleMax] = {};
  bool used = false;
};

struct DayTicks {
  int32_t day = -1;  // -1: an empty slot
  uint32_t ids[kMaxDaily] = {};
  uint8_t count = 0;
};

// A daily task paid on the ledger's day. It outlives the task's deletion, so
// deleting a task and adding it back does not pay it twice.
struct Paid {
  uint32_t id = 0;
  uint32_t titleHash = 0;
};

struct Missed {
  uint8_t kind = KindEvent;
  uint32_t id = 0;
  int64_t atUtc = 0;
  char title[kTitleMax] = {};
};

struct State {
  Event events[kMaxEvents];
  Reminder reminders[kMaxReminders];
  DailyTask daily[kMaxDaily];
  OneOff oneOffs[kMaxOneOff];
  DayTicks history[kHistoryDays];
  int32_t paidDay = -1;
  Paid paid[kMaxPaid];
  uint8_t paidCount = 0;
  int32_t bonusDay = -1;
  Missed missed[kMaxMissed];
  uint8_t missedCount = 0;
  int64_t lastCheckUtc = 0;  // alerts up to here are handled; 0 means never
  uint32_t nextId = 1;
  bool weekStartsMonday = false;
  Lead defaultLead = Lead::Min10;
  bool defaultBeep = true;
};

// ---- Days -------------------------------------------------------------------

int weekday(int32_t day);  // 0 Sunday .. 6 Saturday
void civilOf(int32_t day, int& year, int& month, int& dayOfMonth);
int32_t dayOf(int64_t utc, const char* posixTz);
// The first day of `day`'s week, and of the six-week grid showing its month.
int32_t weekStart(int32_t day, bool weekStartsMonday);
int32_t gridStart(int32_t day, bool weekStartsMonday);
// The instant the local `day` at `minute` first shows: in a DST gap the first
// instant after it, in an overlap the first of the two.
int64_t localUtc(int32_t day, int minute, const char* posixTz);

// ---- Occurrences --------------------------------------------------------------

bool eventOn(const Event& e, int32_t day);
bool reminderOn(const Reminder& r, int32_t day);
bool reminderDone(const Reminder& r, int32_t occurrenceDay);
bool dailyOn(const DailyTask& t, int32_t day);

// ---- Editing ------------------------------------------------------------------

uint32_t titleHash(const char* title);  // FNV-1a over the bytes
// Each assigns a fresh id and returns it, or 0 when that kind is full.
uint32_t addEvent(State& s, const Event& e);
uint32_t addReminder(State& s, const Reminder& r);
// Saves an edited reminder over the one with its id. A new day or repeat
// starts its done-tracking afresh, as if it had just been added; false when
// there is no reminder with that id.
bool updateReminder(State& s, const Reminder& edited);
uint32_t addDaily(State& s, const DailyTask& t);
uint32_t addOneOff(State& s, const OneOff& o);
bool removeById(State& s, uint32_t id);
// Deletes one occurrence of a repeating event. When its list is full, the
// deleted days before `today` are forgotten to make room; false when the
// event is unknown or all kMaxExceptions are still ahead.
bool exceptEvent(State& s, uint32_t id, int32_t day, int32_t today);
Event* findEvent(State& s, uint32_t id);
Reminder* findReminder(State& s, uint32_t id);
DailyTask* findDaily(State& s, uint32_t id);
OneOff* findOneOff(State& s, uint32_t id);
const Event* findEvent(const State& s, uint32_t id);
const Reminder* findReminder(const State& s, uint32_t id);
const DailyTask* findDaily(const State& s, uint32_t id);
const OneOff* findOneOff(const State& s, uint32_t id);

// ---- Alerts -------------------------------------------------------------------
// The same window, snooze and missed rules as clockcore's alarms (ClockCore.h):
// an alert is due when it falls in (lastCheckUtc, now]; an untrusted clock
// schedules nothing and stamps no window.

struct DueRef {
  uint8_t kind = KindEvent;
  uint32_t id = 0;
  int32_t occurrenceDay = -1;  // -1: a snooze ringing
};

// The occurrence's alert instant, or 0 when it never rings (beep off, or no
// alert). An all-day event and an untimed reminder alert from 09:00.
int64_t alertUtc(const Event& e, int32_t occurrenceDay, const char* posixTz);
int64_t alertUtc(const Reminder& r, int32_t occurrenceDay, const char* posixTz);
// The earliest alert or snooze strictly after `fromUtc`, or 0.
int64_t nextAlertUtc(const State& s, int64_t fromUtc, const char* posixTz, bool trusted);
uint8_t collectDue(const State& s, int64_t nowUtc, const char* posixTz, bool trusted, DueRef* out, uint8_t cap);
void settle(State& s, const DueRef* items, uint8_t n, int64_t nowUtc, bool snooze, bool trusted);
void giveUp(State& s, const DueRef* items, uint8_t n, int64_t ringStartUtc, int64_t nowUtc, const char* posixTz,
            bool trusted);
void markChecked(State& s, int64_t nowUtc, bool trusted);
void classifyAtBoot(State& s, int64_t nowUtc, const char* posixTz, bool trusted);
void onClockJump(State& s, int64_t nowUtc, const char* posixTz, bool trustedBefore, bool trustedNow);
void clearMissed(State& s);
// Where the alert window opens at `nowUtc`: the last check, or just before now
// when there is none or the clock has been set back behind it.
int64_t windowStartUtc(const State& s, int64_t nowUtc);
// Back to an empty calendar, in place. `s = State{}` would build the 58KB
// temporary on the stack, which the device's loop task cannot hold.
void reset(State& s);
// The earlier of two instants, ignoring 0 (none).
int64_t earliest(int64_t a, int64_t b);

// ---- Tasks and reminders done ---------------------------------------------------
// A tick only ever happens on `today`; -1 (an unset clock) ticks nothing. What
// it pays is returned for the caller to put in the wallet. A daily task pays
// once a day, judged by a ledger of ids and titles that outlives deletions; a
// clock set back behind the ledger's day pays nothing. The bonus is paid once
// a day, when every daily task on today is ticked.

struct TickResult {
  int32_t pay = 0;
  int32_t bonus = 0;
};

TickResult tickDaily(State& s, uint32_t id, int32_t today);
void untickDaily(State& s, uint32_t id, int32_t today);
bool dailyTicked(const State& s, uint32_t id, int32_t day);
TickResult tickOneOff(State& s, uint32_t id, int32_t today);
void untickOneOff(State& s, uint32_t id);
// False when the occurrence cannot be listed: doneAhead is full, and marking
// it would mean clearing an older open one, which the spec forbids.
bool markReminderDone(State& s, uint32_t id, int32_t occurrenceDay);
// False when it cannot be represented (doneAhead is full): it stays done.
bool unmarkReminderDone(State& s, uint32_t id, int32_t occurrenceDay);

struct Occurrence {
  uint32_t id = 0;
  int32_t day = 0;
};
// Reminder occurrences before `today` not done, oldest first, at most `cap`.
uint8_t overdueReminders(const State& s, int32_t today, Occurrence* out, uint8_t cap);

// One reminder's overdue occurrences: the oldest, and how many in all.
struct Overdue {
  uint32_t id = 0;
  int32_t oldest = 0;
  uint16_t count = 0;
};
// The reminders with an occurrence before `today` not done, oldest first, at
// most `cap`; `total` gets how many there are past the cap too.
uint8_t overdueByReminder(const State& s, int32_t today, Overdue* out, uint8_t cap, uint8_t& total);
// The one-off tasks to list on `day`: on today, the open ones added on or
// before it and those done today; on an earlier day, those done that day and
// those added that day still open; on a later day, those added that day.
uint8_t oneOffsOn(const State& s, int32_t day, int32_t today, uint32_t* out, uint8_t cap);
// Drops tick history older than kHistoryDays before `today`.
void pruneHistory(State& s, int32_t today);

}  // namespace calcore
