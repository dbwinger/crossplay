// CALENDAR's model: days, repeats, alerts, and the rules that decide what a
// tick pays. Money must never be paid twice for the same task on the same day,
// and an alert must ring once, at the right local time, through daylight
// saving.

#include <cstdio>
#include <cstring>

#include "../../src/apps_local/calendar/CalendarCore.h"
#include "../../src/apps_local/clock/ClockCore.h"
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

using namespace calcore;

constexpr char kNewYork[] = "EST5EDT,M3.2.0,M11.1.0";

int32_t day(const int y, const int m, const int d) { return wallet::dayNumber(y, m, d); }

// State is large; tests share one and reset it.
State gState;
State& fresh() {
  gState = State{};
  return gState;
}

Event event(const int32_t on, const Repeat repeat, const int startMin = 9 * 60) {
  Event e{};
  e.day = on;
  e.startMin = static_cast<int16_t>(startMin);
  e.endMin = static_cast<int16_t>(startMin + 60);
  e.repeat = repeat;
  e.lead = Lead::AtStart;
  e.beep = true;
  std::strcpy(e.title, "event");
  return e;
}

// ---- Task 2: days and repeats ------------------------------------------------

void testWeekday() {
  check(weekday(day(2026, 12, 16)) == 3, "2026-12-16 is a Wednesday");
  check(weekday(day(1970, 1, 1)) == 4, "1970-01-01 is a Thursday");
  check(weekday(day(2026, 12, 13)) == 0, "2026-12-13 is a Sunday");
}

void testCivilRoundTrip() {
  bool ok = true;
  for (int32_t d = day(1970, 1, 1); d < day(2099, 12, 31); d += 37) {
    int y = 0, m = 0, dd = 0;
    civilOf(d, y, m, dd);
    ok = ok && wallet::dayNumber(y, m, dd) == d;
  }
  check(ok, "civilOf and dayNumber agree from 1970 to 2099");
}

void testRepeats() {
  const Event monthly = event(day(2026, 1, 31), Repeat::Monthly);
  check(eventOn(monthly, day(2026, 3, 31)) && eventOn(monthly, day(2026, 5, 31)), "monthly on the 31st: March and May");
  check(!eventOn(monthly, day(2026, 2, 28)) && !eventOn(monthly, day(2026, 4, 30)),
        "monthly on the 31st skips February and April");
  check(!eventOn(monthly, day(2025, 12, 31)), "nothing before the first occurrence");

  const Event leap = event(day(2028, 2, 29), Repeat::Yearly);
  check(eventOn(leap, day(2032, 2, 29)), "yearly on Feb 29: the next leap year");
  check(!eventOn(leap, day(2029, 2, 28)) && !eventOn(leap, day(2029, 3, 1)) && !eventOn(leap, day(2030, 2, 28)),
        "yearly on Feb 29: not in common years");

  const Event weekly = event(day(2026, 12, 16), Repeat::Weekly);
  check(eventOn(weekly, day(2026, 12, 23)) && eventOn(weekly, day(2027, 1, 6)), "weekly every seven days");
  check(!eventOn(weekly, day(2026, 12, 17)) && !eventOn(weekly, day(2026, 12, 9)), "weekly: not between, not before");

  const Event daily = event(day(2026, 12, 16), Repeat::Daily);
  check(eventOn(daily, day(2026, 12, 16)) && eventOn(daily, day(2027, 3, 1)) && !eventOn(daily, day(2026, 12, 15)),
        "daily from its first day on");

  const Event once = event(day(2026, 12, 16), Repeat::None);
  check(eventOn(once, day(2026, 12, 16)) && !eventOn(once, day(2026, 12, 17)), "a one-time event is on its day only");

  Reminder r{};
  r.day = day(2026, 12, 14);
  r.repeat = Repeat::Weekly;
  check(reminderOn(r, day(2026, 12, 21)) && !reminderOn(r, day(2026, 12, 20)), "reminders repeat by the same rules");
}

void testExceptions() {
  State& s = fresh();
  const uint32_t id = addEvent(s, event(day(2026, 12, 16), Repeat::Daily));
  check(id != 0, "an event is added");
  check(exceptEvent(s, id, day(2026, 12, 18), day(2026, 12, 16)), "an occurrence is excepted");
  const Event& e = s.events[0];
  check(!eventOn(e, day(2026, 12, 18)) && eventOn(e, day(2026, 12, 17)) && eventOn(e, day(2026, 12, 19)),
        "exactly the excepted day is gone");
  for (int i = 1; i < kMaxExceptions; ++i) exceptEvent(s, id, day(2026, 12, 19) + i, day(2026, 12, 16));
  check(!exceptEvent(s, id, day(2027, 1, 30), day(2026, 12, 16)), "a ninth exception still ahead is refused");
}

// A weekly class with a holiday off now and then: the days already past make
// room, so "this one" keeps working for the life of the series.
void testPastExceptionsMakeRoom() {
  State& s = fresh();
  const int32_t start = day(2026, 1, 5);
  const uint32_t id = addEvent(s, event(start, Repeat::Weekly));
  for (int i = 0; i < kMaxExceptions; ++i) exceptEvent(s, id, start + 7 * i, start + 7 * i);
  const int32_t today = start + 7 * 20;
  check(exceptEvent(s, id, today + 7, today), "with the list full of past days, one ahead is still excepted");
  const Event& e = *findEvent(s, id);
  check(!eventOn(e, today + 7) && eventOn(e, today) && eventOn(e, today + 14), "exactly that one is gone");
}

void testLocalUtc() {
  // 02:30 on spring-forward day does not exist: the first instant after the gap is 03:00 EDT.
  const int64_t gap = localUtc(day(2026, 3, 8), 150, kNewYork);
  check(gap == 1772953200, "02:30 on 2026-03-08 in New York is 03:00 EDT");
  // 01:30 on fall-back day happens twice: the first is EDT.
  const int64_t overlap = localUtc(day(2026, 11, 1), 90, kNewYork);
  check(overlap == 1793511000, "01:30 on 2026-11-01 in New York is the first one, EDT");
  check(dayOf(overlap, kNewYork) == day(2026, 11, 1), "dayOf reads the local day back");
  check(dayOf(localUtc(day(2026, 12, 16), 23 * 60 + 59, kNewYork), kNewYork) == day(2026, 12, 16),
        "a minute before midnight is still the same day");
}

void testDailyOn() {
  DailyTask t{};
  t.days = 0x7F;
  check(dailyOn(t, day(2026, 12, 16)) && dailyOn(t, day(2026, 12, 13)), "0x7F is every day");
  t.days = 1u << 3;  // Wednesday
  check(dailyOn(t, day(2026, 12, 16)) && !dailyOn(t, day(2026, 12, 17)), "the bitmask picks the weekday");
}

void testAddAndRemove() {
  State& s = fresh();
  uint32_t first = 0;
  for (int i = 0; i < kMaxEvents; ++i) {
    const uint32_t id = addEvent(s, event(day(2026, 12, 16), Repeat::None));
    if (i == 0) first = id;
  }
  check(addEvent(s, event(day(2026, 12, 16), Repeat::None)) == 0, "a full calendar refuses a new event");
  check(removeById(s, first), "an event is removed");
  const uint32_t again = addEvent(s, event(day(2026, 12, 16), Repeat::None));
  check(again != 0 && again != first, "a freed slot takes a new id, never the old one");

  DailyTask t{};
  t.days = 0x7F;
  std::strcpy(t.title, "bed");
  const uint32_t d = addDaily(s, t);
  check(d != 0 && d != again, "ids are unique across kinds");
  check(!removeById(s, 999999), "removing an unknown id says so");
}

void testReminderDoneFields() {
  Reminder r{};
  r.day = day(2026, 12, 14);
  r.repeat = Repeat::Daily;
  r.doneBefore = day(2026, 12, 16);
  r.doneAhead[0] = day(2026, 12, 18);
  r.doneAheadCount = 1;
  check(reminderDone(r, day(2026, 12, 15)), "an occurrence before doneBefore is done");
  check(!reminderDone(r, day(2026, 12, 16)) && !reminderDone(r, day(2026, 12, 17)), "later ones are open");
  check(reminderDone(r, day(2026, 12, 18)), "one listed ahead is done");
}


// ---- Task 3: alerts --------------------------------------------------------------

int64_t at(const int y, const int m, const int d, const int minute) { return localUtc(day(y, m, d), minute, kNewYork); }

Reminder reminder(const int32_t on, const int timeMin, const Repeat repeat = Repeat::None) {
  Reminder r{};
  r.day = on;
  r.timeMin = static_cast<int16_t>(timeMin);
  r.repeat = repeat;
  r.beep = true;
  r.doneBefore = on;
  std::strcpy(r.title, "reminder");
  return r;
}

void testAlertTimes() {
  Event e = event(day(2026, 12, 16), Repeat::None, 15 * 60);
  e.lead = Lead::Min10;
  check(alertUtc(e, e.day, kNewYork) == at(2026, 12, 16, 14 * 60 + 50), "15:00 with 10 minutes' lead alerts at 14:50");
  e.lead = Lead::Hour1;
  check(alertUtc(e, e.day, kNewYork) == at(2026, 12, 16, 14 * 60), "an hour's lead alerts at 14:00");
  e.lead = Lead::Day1;
  check(alertUtc(e, e.day, kNewYork) == at(2026, 12, 15, 15 * 60), "a day's lead alerts at 15:00 the day before");
  e.lead = Lead::None;
  check(alertUtc(e, e.day, kNewYork) == 0, "no alert, no instant");
  e.lead = Lead::AtStart;
  e.beep = false;
  check(alertUtc(e, e.day, kNewYork) == 0, "beep off never rings");

  Event allDay = event(day(2026, 12, 16), Repeat::None, kNoTime);
  allDay.endMin = kNoTime;
  allDay.lead = Lead::Day1;
  check(alertUtc(allDay, allDay.day, kNewYork) == at(2026, 12, 15, 9 * 60), "an all-day event's day-before alert is 09:00");
  allDay.lead = Lead::AtStart;
  check(alertUtc(allDay, allDay.day, kNewYork) == at(2026, 12, 16, 9 * 60), "an all-day event's own alert is 09:00");
  allDay.lead = Lead::Min30;
  check(alertUtc(allDay, allDay.day, kNewYork) == at(2026, 12, 16, 8 * 60 + 30), "minute leads count back from 09:00");

  Reminder r = reminder(day(2026, 12, 16), kNoTime);
  check(alertUtc(r, r.day, kNewYork) == at(2026, 12, 16, 9 * 60), "an untimed reminder alerts at 09:00");
  r.timeMin = 17 * 60;
  check(alertUtc(r, r.day, kNewYork) == at(2026, 12, 16, 17 * 60), "a timed reminder alerts at its time");
}

void testNextAlertSkipsSilent() {
  State& s = fresh();
  Event e = event(day(2026, 12, 16), Repeat::None, 15 * 60);
  e.beep = false;
  addEvent(s, e);
  check(nextAlertUtc(s, at(2026, 12, 16, 0), kNewYork, true) == 0, "a silent event is never next");
}

void testNextAlertWeekly() {
  State& s = fresh();
  const uint32_t id = addEvent(s, event(day(2026, 12, 16), Repeat::Weekly, 15 * 60));
  const int64_t first = at(2026, 12, 16, 15 * 60);
  check(nextAlertUtc(s, first - 1, kNewYork, true) == first, "the first occurrence is next");
  check(nextAlertUtc(s, first, kNewYork, true) == at(2026, 12, 23, 15 * 60), "strictly after: the following week");
  exceptEvent(s, id, day(2026, 12, 23), day(2026, 12, 16));
  check(nextAlertUtc(s, first, kNewYork, true) == at(2026, 12, 30, 15 * 60), "an excepted week is skipped");
}

void testNextAlertAcrossDstWithException() {
  State& s = fresh();
  const uint32_t id = addEvent(s, event(day(2026, 3, 1), Repeat::Weekly, 8 * 60));
  exceptEvent(s, id, day(2026, 3, 8), day(2026, 3, 1));
  check(nextAlertUtc(s, at(2026, 3, 7, 12 * 60), kNewYork, true) == 1773576000,
        "with Mar 8 deleted, the next alert is Mar 15 at 08:00 EDT");
}

void testDueTogetherAndSettle() {
  State& s = fresh();
  const int64_t t = at(2026, 12, 16, 15 * 60);
  Event e = event(day(2026, 12, 16), Repeat::None, 15 * 60 - 1);
  addEvent(s, e);
  addReminder(s, reminder(day(2026, 12, 16), 15 * 60));
  s.lastCheckUtc = t - 300;
  DueRef due[4];
  check(collectDue(s, t, kNewYork, true, due, 4) == 2, "an event and a reminder due in the same window ring together");
  settle(s, due, 2, t, /*snooze=*/false, true);
  check(collectDue(s, t + 1, kNewYork, true, due, 4) == 0, "after a dismiss nothing is due");
  check(nextAlertUtc(s, t, kNewYork, true) == 0, "and nothing is next");
}

void testSnooze() {
  State& s = fresh();
  addEvent(s, event(day(2026, 12, 16), Repeat::Daily, 8 * 60));
  const int64_t t = at(2026, 12, 16, 8 * 60);
  s.lastCheckUtc = t - 10;
  DueRef due[2];
  check(collectDue(s, t, kNewYork, true, due, 2) == 1, "the daily event is due");
  settle(s, due, 1, t, /*snooze=*/true, true);
  check(s.events[0].snoozeUntilUtc == t + clockcore::kSnoozeSec, "snooze is its own instant");
  check(nextAlertUtc(s, t, kNewYork, true) == t + clockcore::kSnoozeSec, "the snooze is next");
  check(collectDue(s, t + clockcore::kSnoozeSec, kNewYork, true, due, 2) == 1, "the snooze rings");
  settle(s, due, 1, t + clockcore::kSnoozeSec, /*snooze=*/false, true);
  check(s.events[0].snoozeUntilUtc == 0, "a dismiss clears the snooze");
  check(nextAlertUtc(s, t + clockcore::kSnoozeSec, kNewYork, true) == at(2026, 12, 17, 8 * 60),
        "tomorrow's occurrence is untouched");
}

void testMissedAtBoot() {
  State& s = fresh();
  addEvent(s, event(day(2026, 12, 16), Repeat::None, 8 * 60));
  const int64_t alert = at(2026, 12, 16, 8 * 60);
  s.lastCheckUtc = alert - 1000;
  classifyAtBoot(s, alert + 300, kNewYork, true);
  DueRef due[2];
  check(s.missedCount == 1 && s.missed[0].atUtc == alert && s.missed[0].kind == KindEvent, "five minutes late is missed");
  check(collectDue(s, alert + 300, kNewYork, true, due, 2) == 0, "and not rung late");
  clearMissed(s);
  check(s.missedCount == 0, "missed alerts clear");

  State& again = fresh();
  addEvent(again, event(day(2026, 12, 16), Repeat::None, 8 * 60));
  again.lastCheckUtc = alert - 1000;
  classifyAtBoot(again, alert + 30, kNewYork, true);
  check(again.missedCount == 0 && collectDue(again, alert + 30, kNewYork, true, due, 2) == 1,
        "thirty seconds late still rings");
}

void testUntrustedClock() {
  State& s = fresh();
  addEvent(s, event(day(2026, 12, 16), Repeat::Daily, 8 * 60));
  DueRef due[2];
  check(nextAlertUtc(s, at(2026, 12, 16, 0), kNewYork, false) == 0, "an untrusted clock schedules nothing");
  check(collectDue(s, at(2026, 12, 16, 9 * 60), kNewYork, false, due, 2) == 0, "and nothing is due");
}

void testOverdueReminderRingsOnce() {
  State& s = fresh();
  addReminder(s, reminder(day(2026, 12, 15), 9 * 60));
  s.lastCheckUtc = at(2026, 12, 15, 10 * 60);
  DueRef due[2];
  check(collectDue(s, at(2026, 12, 16, 10 * 60), kNewYork, true, due, 2) == 0, "yesterday's reminder does not ring today");
  check(nextAlertUtc(s, at(2026, 12, 16, 0), kNewYork, true) == 0, "nor later");

  State& d = fresh();
  Reminder r = reminder(day(2026, 12, 16), 9 * 60, Repeat::Daily);
  r.doneAhead[0] = day(2026, 12, 16);
  r.doneAheadCount = 1;
  addReminder(d, r);
  check(nextAlertUtc(d, at(2026, 12, 16, 0), kNewYork, true) == at(2026, 12, 17, 9 * 60),
        "an occurrence already done does not alert");
}

// ---- Task 4: ticks, the bonus, reminders done ------------------------------------

uint32_t daily(State& s, const char* title, const uint8_t days = 0x7F) {
  DailyTask t{};
  t.days = days;
  std::strcpy(t.title, title);
  return addDaily(s, t);
}

bool pays(const TickResult r, const int32_t pay, const int32_t bonus) { return r.pay == pay && r.bonus == bonus; }

void testDailyTicksPayOnce() {
  State& s = fresh();
  const int32_t d = day(2026, 12, 16);
  const uint32_t a = daily(s, "make bed");
  const uint32_t b = daily(s, "feed cat");
  check(pays(tickDaily(s, a, d), wallet::kDailyTaskPay, 0), "the first tick pays $50");
  check(dailyTicked(s, a, d), "and is ticked");
  untickDaily(s, a, d);
  check(!dailyTicked(s, a, d), "unticked");
  check(pays(tickDaily(s, a, d), 0, 0), "ticking it again the same day pays nothing");
  check(pays(tickDaily(s, b, d), wallet::kDailyTaskPay, wallet::kDailyBonus), "the last task of the day pays the bonus");
  untickDaily(s, b, d);
  check(pays(tickDaily(s, b, d), 0, 0), "no second bonus, no second pay");
  check(pays(tickDaily(s, a, d + 1), wallet::kDailyTaskPay, 0), "a new day pays again");
}

void testDeleteAndReaddDoesNotPay() {
  State& s = fresh();
  const int32_t d = day(2026, 12, 16);
  const uint32_t a = daily(s, "make bed");
  daily(s, "feed cat");
  tickDaily(s, a, d);
  removeById(s, a);
  const uint32_t again = daily(s, "make bed");
  check(again != a, "re-adding makes a new task");
  check(pays(tickDaily(s, again, d), 0, 0), "a deleted task added back under its title pays nothing more today");
  const uint32_t c = daily(s, "trash out");
  check(tickDaily(s, c, d).pay == wallet::kDailyTaskPay, "a different task still pays");
}

void testRenamedTaskDoesNotPayAgain() {
  State& s = fresh();
  const int32_t d = day(2026, 12, 16);
  const uint32_t a = daily(s, "make bed");
  daily(s, "feed cat");
  tickDaily(s, a, d);
  std::strcpy(findDaily(s, a)->title, "make the bed");
  untickDaily(s, a, d);
  check(pays(tickDaily(s, a, d), 0, 0), "renaming a paid task does not pay it again");
}

void testWeekdaysEditedAfterTick() {
  State& s = fresh();
  const int32_t wed = day(2026, 12, 16);
  const uint32_t a = daily(s, "piano");
  const uint32_t b = daily(s, "feed cat");
  check(tickDaily(s, a, wed).pay == wallet::kDailyTaskPay, "ticked on Wednesday");
  findDaily(s, a)->days = 0x7F & ~(1u << 3);
  check(dailyTicked(s, a, wed), "taking Wednesday off its days leaves today's tick");
  check(pays(tickDaily(s, b, wed), wallet::kDailyTaskPay, wallet::kDailyBonus),
        "the bonus then needs only the tasks still on today");

  State& s2 = fresh();
  const uint32_t x = daily(s2, "piano");
  tickDaily(s2, x, wed);
  check(s2.bonusDay == wed, "a single task earns the bonus");
  findDaily(s2, x)->days = 0;
  check(s2.bonusDay == wed, "a bonus already paid stays paid");
}

void testClockSetBackPaysNothing() {
  State& s = fresh();
  const int32_t d = day(2026, 12, 16);
  const uint32_t a = daily(s, "make bed");
  const uint32_t b = daily(s, "feed cat");
  tickDaily(s, a, d);
  check(tickDaily(s, b, d).bonus == wallet::kDailyBonus, "the bonus is paid on day D");
  const uint32_t c = daily(s, "trash out");
  const int32_t paidDay = s.paidDay;
  const uint8_t paidCount = s.paidCount;
  check(pays(tickDaily(s, c, d - 1), 0, 0), "with the clock set back a day, a tick pays nothing");
  check(s.paidDay == paidDay && s.paidCount == paidCount && s.bonusDay == d, "and the ledger and bonus are untouched");
  untickDaily(s, a, d);
  check(pays(tickDaily(s, a, d), 0, 0), "back on day D, a paid task still pays nothing");
  check(pays(tickDaily(s, c, d), wallet::kDailyTaskPay, 0), "an unpaid one pays, with no second bonus");
  pruneHistory(s, d - 1);
  check(dailyTicked(s, c, d), "pruning from the earlier day keeps day D's ticks");
}

// Set time mistyped a year ahead, one task ticked, then the clock corrected:
// the year-ahead ledger is a mistake, not a day already paid.
void testForwardClockErrorRecovers() {
  State& s = fresh();
  const int32_t d = day(2026, 12, 16);
  const uint32_t a = daily(s, "make bed");
  const uint32_t b = daily(s, "feed cat");
  check(pays(tickDaily(s, a, d + 365), wallet::kDailyTaskPay, 0), "a tick on the mistyped day pays");
  check(pays(tickDaily(s, a, d), wallet::kDailyTaskPay, 0), "back on the real day, the same task pays");
  check(pays(tickDaily(s, b, d), wallet::kDailyTaskPay, wallet::kDailyBonus), "and finishing the day pays the bonus");
  check(s.paidDay == d && s.bonusDay == d, "the ledger is the real day's again");
}

void testHistoryWindow() {
  State& s = fresh();
  const int32_t d = day(2026, 12, 16);
  const uint32_t a = daily(s, "make bed");
  for (int i = 0; i < kHistoryDays + 5; ++i) tickDaily(s, a, d + i);
  const int32_t last = d + kHistoryDays + 4;
  check(dailyTicked(s, a, last) && dailyTicked(s, a, last - kHistoryDays + 1), "the last 35 days are kept");
  check(!dailyTicked(s, a, last - kHistoryDays), "older days are not");
  pruneHistory(s, last + 1);
  check(!dailyTicked(s, a, last - kHistoryDays + 1), "pruning drops the day that fell out of the window");
}

void testOneOffs() {
  State& s = fresh();
  const int32_t mon = day(2026, 12, 14);
  const int32_t tue = mon + 1;
  const int32_t wed = mon + 2;
  OneOff o{};
  o.day = mon;
  std::strcpy(o.title, "clean backpack");
  const uint32_t id = addOneOff(s, o);
  uint32_t out[4];
  check(oneOffsOn(s, wed, wed, out, 4) == 1 && out[0] == id, "an open one-off carries over to today");
  check(oneOffsOn(s, tue, wed, out, 4) == 0, "it is not listed on the days in between");
  check(oneOffsOn(s, mon, wed, out, 4) == 1, "it is still listed, open, on its own day");
  check(pays(tickOneOff(s, id, wed), wallet::kOneOffTaskPay, 0), "a one-off pays $50");
  check(oneOffsOn(s, wed, wed, out, 4) == 1, "done today, it stays on today");
  check(oneOffsOn(s, mon, wed, out, 4) == 0, "and leaves its own day");
  untickOneOff(s, id);
  check(findOneOff(s, id)->doneDay == -1, "unticking reopens it");
  check(pays(tickOneOff(s, id, wed), 0, 0), "ticking it again pays nothing");
  check(oneOffsOn(s, wed + 1, wed, out, 4) == 0, "a done one-off is not on tomorrow");
}

void testReminderDoneAndOverdue() {
  State& s = fresh();
  const int32_t mon = day(2026, 12, 14);
  const uint32_t id = addReminder(s, reminder(mon, 9 * 60, Repeat::Daily));
  Occurrence out[8];
  const uint8_t n = overdueReminders(s, mon + 3, out, 8);
  check(n == 3 && out[0].day == mon && out[1].day == mon + 1 && out[2].day == mon + 2,
        "Monday's daily reminder, never done, is overdue Monday to Wednesday on Thursday");
  markReminderDone(s, id, mon + 1);
  check(overdueReminders(s, mon + 3, out, 8) == 2 && out[0].day == mon && out[1].day == mon + 2,
        "marking Tuesday done leaves Monday and Wednesday");
  markReminderDone(s, id, mon);
  check(findReminder(s, id)->doneBefore == mon + 2 && findReminder(s, id)->doneAheadCount == 0,
        "marking Monday done moves doneBefore past Tuesday");
  check(unmarkReminderDone(s, id, mon + 1) && overdueReminders(s, mon + 3, out, 8) == 2,
        "unmarking Tuesday makes it overdue again");

  Reminder once = reminder(mon, kNoTime);
  const uint32_t one = addReminder(s, once);
  markReminderDone(s, one, mon);
  check(reminderDone(*findReminder(s, one), mon), "a one-time reminder is done");
}

void testDoneAheadOverflow() {
  State& s = fresh();
  const int32_t mon = day(2026, 12, 14);
  const uint32_t id = addReminder(s, reminder(mon, 9 * 60, Repeat::Daily));
  bool marked = true;
  for (int i = 1; i <= kMaxDoneAhead; ++i) marked = markReminderDone(s, id, mon + 2 * i) && marked;
  check(marked, "occurrences ahead of an open one are marked done up to the cap");
  const int32_t past = mon + 2 * (kMaxDoneAhead + 1);
  check(!markReminderDone(s, id, past), "one more past the cap is refused");
  const Reminder& r = *findReminder(s, id);
  check(!reminderDone(r, mon) && !reminderDone(r, past),
        "a refused mark clears nothing older and marks nothing (the spec: the newest does not clear older ones)");
  check(markReminderDone(s, id, mon) && markReminderDone(s, id, mon + 1) && markReminderDone(s, id, past),
        "closing the gap up to the first listed day makes room again");
}

// Moving a reminder's date or repeat starts its done-tracking afresh: the old
// marks belong to days it no longer falls on.
void testEditedReminderStartsOpen() {
  State& s = fresh();
  const int32_t fri = day(2026, 12, 18);
  const uint32_t id = addReminder(s, reminder(fri, 9 * 60));
  Reminder edited = *findReminder(s, id);
  edited.day = fri - 2;
  check(updateReminder(s, edited), "the edit is saved");
  const Reminder& r = *findReminder(s, id);
  check(!reminderDone(r, fri - 2), "moved two days earlier, it is not done");
  Occurrence out[4];
  check(overdueReminders(s, fri - 1, out, 4) == 1 && out[0].day == fri - 2, "and it goes overdue the day after");
  check(nextAlertUtc(s, localUtc(fri - 3, 0, kNewYork), kNewYork, true) == localUtc(fri - 2, 9 * 60, kNewYork),
        "and it alerts on its new day");

  const uint32_t pills = addReminder(s, reminder(fri - 7, 8 * 60, Repeat::Daily));
  markReminderDone(s, pills, fri - 7);
  markReminderDone(s, pills, fri - 5);
  Reminder weekly = *findReminder(s, pills);
  weekly.repeat = Repeat::Weekly;
  updateReminder(s, weekly);
  check(findReminder(s, pills)->doneAheadCount == 0 && !reminderDone(*findReminder(s, pills), fri),
        "a new repeat drops the old marks");

  markReminderDone(s, pills, fri - 7);
  Reminder renamed = *findReminder(s, pills);
  std::snprintf(renamed.title, sizeof(renamed.title), "%s", "VITAMINS");
  updateReminder(s, renamed);
  check(reminderDone(*findReminder(s, pills), fri - 7), "a new title alone keeps what was done");
  Reminder ghost;
  ghost.id = 999;
  check(!updateReminder(s, ghost), "an unknown id is refused");
}

void testUnsetClockTicksNothing() {
  State& s = fresh();
  const uint32_t a = daily(s, "make bed");
  check(pays(tickDaily(s, a, -1), 0, 0) && !dailyTicked(s, a, -1) && s.paidCount == 0, "no day, no tick, no pay");
  OneOff o{};
  o.day = day(2026, 12, 14);
  const uint32_t id = addOneOff(s, o);
  check(pays(tickOneOff(s, id, -1), 0, 0) && findOneOff(s, id)->doneDay == -1, "a one-off is not ticked either");
}

// ---- Task 6: what clockring combines ------------------------------------------------

void testEarliest() {
  check(earliest(0, 5) == 5 && earliest(7, 5) == 5 && earliest(5, 7) == 5 && earliest(0, 0) == 0,
        "earliest ignores none and takes the sooner");
}

void testWindowStart() {
  State& s = fresh();
  const int64_t now = at(2026, 12, 16, 12 * 60);
  check(windowStartUtc(s, now) == now - 1, "no window yet: it opens just before now");
  s.lastCheckUtc = now - 600;
  check(windowStartUtc(s, now) == now - 600, "otherwise at the last check");
  s.lastCheckUtc = now + 600;
  check(windowStartUtc(s, now) == now - 1, "a check in the future (the clock went back) reopens at now");
}

void testSameMinuteAsAClockAlarm() {
  // CLOCK's alarm at 07:00 is clockcore's; the calendar's half is that its
  // own alert in the same minute is due, and one dismiss clears it.
  State& s = fresh();
  Event e = event(day(2026, 12, 16), Repeat::None, 7 * 60);
  addEvent(s, e);
  const int64_t alarm = at(2026, 12, 16, 7 * 60);
  s.lastCheckUtc = alarm - 30;
  DueRef due[2];
  check(collectDue(s, alarm + 5, kNewYork, true, due, 2) == 1 && due[0].kind == KindEvent,
        "the event due in the alarm's minute is collected");
  settle(s, due, 1, alarm + 5, /*snooze=*/true, true);
  check(collectDue(s, alarm + 6, kNewYork, true, due, 2) == 0, "a snooze from the shared screen settles it");
  check(nextAlertUtc(s, windowStartUtc(s, alarm + 6), kNewYork, true) == alarm + 5 + clockcore::kSnoozeSec,
        "and it rings again nine minutes on");
}

// ---- The week and the month grid -----------------------------------------------

void testWeekAndGridStart() {
  const int32_t wed = day(2026, 12, 16);  // a Wednesday
  check(weekStart(wed, false) == day(2026, 12, 13), "a Sunday week starts on the Sunday before");
  check(weekStart(wed, true) == day(2026, 12, 14), "a Monday week starts on the Monday before");
  check(weekStart(day(2026, 12, 13), true) == day(2026, 12, 7), "a Sunday in a Monday week belongs to the week before");
  check(weekStart(day(2026, 12, 13), false) == day(2026, 12, 13), "a Sunday starts its own Sunday week");
  // December 2026 starts on a Tuesday.
  check(gridStart(wed, false) == day(2026, 11, 29), "the grid opens on the Sunday before the 1st");
  check(gridStart(wed, true) == day(2026, 11, 30), "or the Monday, in a Monday week");
  // February 2026 starts on a Sunday: no leading days in a Sunday grid.
  check(gridStart(day(2026, 2, 20), false) == day(2026, 2, 1), "a month that starts on the week's first day fills row one");
}

}  // namespace

int main() {
  testWeekday();
  testCivilRoundTrip();
  testRepeats();
  testExceptions();
  testPastExceptionsMakeRoom();
  testLocalUtc();
  testDailyOn();
  testAddAndRemove();
  testReminderDoneFields();
  testAlertTimes();
  testNextAlertSkipsSilent();
  testNextAlertWeekly();
  testNextAlertAcrossDstWithException();
  testDueTogetherAndSettle();
  testSnooze();
  testMissedAtBoot();
  testUntrustedClock();
  testOverdueReminderRingsOnce();
  testDailyTicksPayOnce();
  testDeleteAndReaddDoesNotPay();
  testRenamedTaskDoesNotPayAgain();
  testWeekdaysEditedAfterTick();
  testClockSetBackPaysNothing();
  testForwardClockErrorRecovers();
  testHistoryWindow();
  testOneOffs();
  testReminderDoneAndOverdue();
  testDoneAheadOverflow();
  testEditedReminderStartsOpen();
  testUnsetClockTicksNothing();
  testEarliest();
  testWindowStart();
  testSameMinuteAsAClockAlarm();
  testWeekAndGridStart();
  std::printf("%s  calendar core: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
