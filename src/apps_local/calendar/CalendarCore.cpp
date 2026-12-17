#include "CalendarCore.h"

#include <climits>
#include <cstring>
#include <ctime>
#include <new>

#include "../clock/ClockCore.h"
#include "../clock/ClockZone.h"
#include "../wallet/WalletCore.h"

namespace calcore {
namespace {

// Howard Hinnant's days_from_civil / civil_from_days.
int32_t daysFromCivil(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2) / 5 + static_cast<unsigned>(d) - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

bool repeatsOn(const int32_t start, const Repeat repeat, const int32_t day) {
  if (day < start) return false;
  if (day == start) return true;
  switch (repeat) {
    case Repeat::None:
      return false;
    case Repeat::Daily:
      return true;
    case Repeat::Weekly:
      return (day - start) % 7 == 0;
    case Repeat::Monthly:
    case Repeat::Yearly: {
      int sy = 0, sm = 0, sd = 0, y = 0, m = 0, d = 0;
      civilOf(start, sy, sm, sd);
      civilOf(day, y, m, d);
      if (d != sd) return false;
      return repeat == Repeat::Monthly || m == sm;
    }
  }
  return false;
}

template <typename T, int N>
T* findIn(T (&items)[N], const uint32_t id) {
  if (id == 0) return nullptr;
  for (T& item : items) {
    if (item.used && item.id == id) return &item;
  }
  return nullptr;
}

template <typename T, int N>
uint32_t addTo(State& s, T (&items)[N], const T& item) {
  for (T& slot : items) {
    if (slot.used) continue;
    slot = item;
    slot.used = true;
    slot.id = s.nextId++;
    if (s.nextId == 0) s.nextId = 1;
    return slot.id;
  }
  return 0;
}


constexpr int32_t kNoDay = INT32_MIN;
// How far ahead an alert is looked for: a yearly event's next occurrence,
// and Feb 29's, is always within this.
constexpr int kMaxLookYears = 8;
// 2020-01-01: no window opened before this was opened on a clock that knew
// the date (as clockcore's).
constexpr int64_t kWindowFloorUtc = 1577836800;

// The first occurrence of `start`'s series on or after `from`, or kNoDay.
int32_t nextOccurrence(const int32_t start, const Repeat repeat, const int32_t from) {
  if (from <= start) return start;
  switch (repeat) {
    case Repeat::None:
      return kNoDay;
    case Repeat::Daily:
      return from;
    case Repeat::Weekly:
      return start + (from - start + 6) / 7 * 7;
    case Repeat::Monthly:
    case Repeat::Yearly: {
      int sy = 0, sm = 0, sd = 0, y = 0, m = 0, d = 0;
      civilOf(start, sy, sm, sd);
      civilOf(from, y, m, d);
      const bool monthly = repeat == Repeat::Monthly;
      if (!monthly) m = sm;
      for (int step = 0; step < (monthly ? 12 * kMaxLookYears : kMaxLookYears + 1); ++step) {
        if (sd <= clockcore::daysInMonth(y, m)) {
          const int32_t candidate = daysFromCivil(y, m, sd);
          if (candidate >= from) return candidate;
        }
        if (monthly) {
          if (++m > 12) {
            m = 1;
            ++y;
          }
        } else {
          ++y;
        }
      }
      return kNoDay;
    }
  }
  return kNoDay;
}

int64_t leadSeconds(const Lead lead) {
  switch (lead) {
    case Lead::Min5:
      return 5 * 60;
    case Lead::Min10:
      return 10 * 60;
    case Lead::Min15:
      return 15 * 60;
    case Lead::Min30:
      return 30 * 60;
    case Lead::Hour1:
      return 60 * 60;
    default:
      return 0;
  }
}

int64_t windowStart(const State& s, const int64_t nowUtc) {
  const bool none = s.lastCheckUtc < kWindowFloorUtc || s.lastCheckUtc > nowUtc;
  return none ? nowUtc - 1 : s.lastCheckUtc;
}

// The item's first alert strictly after `fromUtc`, and the occurrence it is
// for. Snoozes are not considered here.
template <typename Item, typename OnFn, typename SkipFn>
int64_t nextItemAlert(const Item& item, const int64_t fromUtc, const char* tz, int32_t& occurrence, OnFn on,
                      SkipFn skip) {
  // An alert is never after its occurrence's own day ends, so no occurrence
  // before the day of `fromUtc` can alert after it.
  int32_t d = dayOf(fromUtc, tz);
  for (int tries = 0; tries < kMaxExceptions + kMaxDoneAhead + 4; ++tries) {
    const int32_t occ = nextOccurrence(item.day, item.repeat, d);
    if (occ == kNoDay) return 0;
    if (on(item, occ) && !skip(item, occ)) {
      const int64_t a = alertUtc(item, occ, tz);
      if (a == 0) return 0;
      if (a > fromUtc) {
        occurrence = occ;
        return a;
      }
    }
    d = occ + 1;
  }
  return 0;
}

int64_t nextEventAlert(const Event& e, const int64_t fromUtc, const char* tz, int32_t& occ) {
  if (!e.used || !e.beep || e.lead == Lead::None) return 0;
  return nextItemAlert(e, fromUtc, tz, occ, eventOn, [](const Event&, int32_t) { return false; });
}

int64_t nextReminderAlert(const Reminder& r, const int64_t fromUtc, const char* tz, int32_t& occ) {
  if (!r.used || !r.beep) return 0;
  return nextItemAlert(r, fromUtc, tz, occ, reminderOn, reminderDone);
}

void addMissed(State& s, const uint8_t kind, const uint32_t id, const int64_t atUtc, const char* title) {
  if (s.missedCount == kMaxMissed) {
    std::memmove(&s.missed[0], &s.missed[1], sizeof(Missed) * (kMaxMissed - 1));
    --s.missedCount;
  }
  Missed& m = s.missed[s.missedCount++];
  m.kind = kind;
  m.id = id;
  m.atUtc = atUtc;
  std::strncpy(m.title, title, kTitleMax - 1);
  m.title[kTitleMax - 1] = '\0';
}

int64_t* snoozeOf(State& s, const DueRef& ref) {
  if (ref.kind == KindEvent) {
    Event* e = findIn(s.events, ref.id);
    return e ? &e->snoozeUntilUtc : nullptr;
  }
  Reminder* r = findIn(s.reminders, ref.id);
  return r ? &r->snoozeUntilUtc : nullptr;
}

DayTicks* ticksFor(State& s, const int32_t day, const bool create) {
  DayTicks* oldest = &s.history[0];
  for (DayTicks& h : s.history) {
    if (h.day == day) return &h;
    if (h.day < oldest->day) oldest = &h;
  }
  if (!create) return nullptr;
  if (day < oldest->day) return nullptr;  // older than everything kept
  *oldest = DayTicks{};
  oldest->day = day;
  return oldest;
}

const DayTicks* ticksFor(const State& s, const int32_t day) {
  for (const DayTicks& h : s.history) {
    if (h.day == day && day >= 0) return &h;
  }
  return nullptr;
}

bool ledgerHas(const State& s, const uint32_t id, const uint32_t hash) {
  for (uint8_t i = 0; i < s.paidCount; ++i) {
    if (s.paid[i].id == id || s.paid[i].titleHash == hash) return true;
  }
  return false;
}

bool allDailyTicked(const State& s, const int32_t day) {
  bool any = false;
  for (const DailyTask& t : s.daily) {
    if (!t.used || !dailyOn(t, day)) continue;
    any = true;
    if (!dailyTicked(s, t.id, day)) return false;
  }
  return any;
}

void dropAhead(Reminder& r, const uint8_t i) {
  r.doneAhead[i] = r.doneAhead[--r.doneAheadCount];
  r.doneAhead[r.doneAheadCount] = 0;
}

int findAhead(const Reminder& r, const int32_t day) {
  for (uint8_t i = 0; i < r.doneAheadCount; ++i) {
    if (r.doneAhead[i] == day) return i;
  }
  return -1;
}

// Moves doneBefore past `occ` and every done occurrence that follows it.
void advanceDoneBefore(Reminder& r, const int32_t occ) {
  r.doneBefore = occ + 1;
  for (;;) {
    const int32_t next = nextOccurrence(r.day, r.repeat, r.doneBefore);
    const int i = next == kNoDay ? -1 : findAhead(r, next);
    if (i < 0) return;
    dropAhead(r, static_cast<uint8_t>(i));
    r.doneBefore = next + 1;
  }
}

}  // namespace

int weekday(const int32_t day) {
  const int w = (day + 4) % 7;
  return w < 0 ? w + 7 : w;
}

void civilOf(int32_t z, int& year, int& month, int& dayOfMonth) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  dayOfMonth = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe) + era * 400 + (month <= 2);
}

int32_t dayOf(const int64_t utc, const char* posixTz) {
  struct tm local{};
  if (!clockzone::toLocal(utc, posixTz, local)) return static_cast<int32_t>(utc / 86400);
  return daysFromCivil(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

int64_t localUtc(const int32_t day, const int minute, const char* posixTz) {
  clockcore::Civil c;
  civilOf(day, c.year, c.month, c.day);
  c.hour = minute / 60;
  c.minute = minute % 60;
  return clockcore::civilToUtc(c, posixTz);
}

bool eventOn(const Event& e, const int32_t day) {
  if (!repeatsOn(e.day, e.repeat, day)) return false;
  for (uint8_t i = 0; i < e.exceptionCount; ++i) {
    if (e.exceptions[i] == day) return false;
  }
  return true;
}

bool reminderOn(const Reminder& r, const int32_t day) { return repeatsOn(r.day, r.repeat, day); }

bool reminderDone(const Reminder& r, const int32_t occurrenceDay) {
  if (occurrenceDay < r.doneBefore) return true;
  for (uint8_t i = 0; i < r.doneAheadCount; ++i) {
    if (r.doneAhead[i] == occurrenceDay) return true;
  }
  return false;
}

bool dailyOn(const DailyTask& t, const int32_t day) { return (t.days >> weekday(day)) & 1u; }

uint32_t titleHash(const char* title) {
  uint32_t h = 2166136261u;
  for (const char* p = title; *p != '\0'; ++p) {
    h ^= static_cast<uint8_t>(*p);
    h *= 16777619u;
  }
  return h;
}

uint32_t addEvent(State& s, const Event& e) { return addTo(s, s.events, e); }
uint32_t addReminder(State& s, const Reminder& r) {
  Reminder copy = r;
  if (copy.doneBefore < copy.day) copy.doneBefore = copy.day;
  return addTo(s, s.reminders, copy);
}
bool updateReminder(State& s, const Reminder& edited) {
  Reminder* r = findReminder(s, edited.id);
  if (r == nullptr) return false;
  const bool moved = edited.day != r->day || edited.repeat != r->repeat;
  *r = edited;
  r->used = true;
  r->snoozeUntilUtc = 0;
  if (moved) {
    r->doneBefore = r->day;
    r->doneAheadCount = 0;
  }
  return true;
}
uint32_t addDaily(State& s, const DailyTask& t) { return addTo(s, s.daily, t); }
uint32_t addOneOff(State& s, const OneOff& o) { return addTo(s, s.oneOffs, o); }

Event* findEvent(State& s, const uint32_t id) { return findIn(s.events, id); }
Reminder* findReminder(State& s, const uint32_t id) { return findIn(s.reminders, id); }
DailyTask* findDaily(State& s, const uint32_t id) { return findIn(s.daily, id); }
OneOff* findOneOff(State& s, const uint32_t id) { return findIn(s.oneOffs, id); }
const Event* findEvent(const State& s, const uint32_t id) { return findIn(s.events, id); }
const Reminder* findReminder(const State& s, const uint32_t id) { return findIn(s.reminders, id); }
const DailyTask* findDaily(const State& s, const uint32_t id) { return findIn(s.daily, id); }
const OneOff* findOneOff(const State& s, const uint32_t id) { return findIn(s.oneOffs, id); }

bool removeById(State& s, const uint32_t id) {
  if (Event* e = findEvent(s, id)) {
    *e = Event{};
    return true;
  }
  if (Reminder* r = findReminder(s, id)) {
    *r = Reminder{};
    return true;
  }
  if (DailyTask* t = findDaily(s, id)) {
    *t = DailyTask{};
    return true;
  }
  if (OneOff* o = findOneOff(s, id)) {
    *o = OneOff{};
    return true;
  }
  return false;
}

bool exceptEvent(State& s, const uint32_t id, const int32_t day, const int32_t today) {
  Event* e = findEvent(s, id);
  if (e == nullptr) return false;
  if (e->exceptionCount >= kMaxExceptions) {
    // A deleted day already past changes nothing ahead: those make room.
    uint8_t kept = 0;
    for (uint8_t i = 0; i < e->exceptionCount; ++i) {
      if (e->exceptions[i] >= today) e->exceptions[kept++] = e->exceptions[i];
    }
    for (uint8_t i = kept; i < e->exceptionCount; ++i) e->exceptions[i] = 0;
    e->exceptionCount = kept;
    if (kept >= kMaxExceptions) return false;
  }
  e->exceptions[e->exceptionCount++] = day;
  return true;
}

int64_t alertUtc(const Event& e, const int32_t occurrenceDay, const char* posixTz) {
  if (!e.beep || e.lead == Lead::None) return 0;
  const int minute = e.startMin == kNoTime ? kDefaultAlertMinute : e.startMin;
  if (e.lead == Lead::Day1) return localUtc(occurrenceDay - 1, minute, posixTz);
  return localUtc(occurrenceDay, minute, posixTz) - leadSeconds(e.lead);
}

int64_t alertUtc(const Reminder& r, const int32_t occurrenceDay, const char* posixTz) {
  if (!r.beep) return 0;
  return localUtc(occurrenceDay, r.timeMin == kNoTime ? kDefaultAlertMinute : r.timeMin, posixTz);
}

int32_t weekStart(const int32_t day, const bool weekStartsMonday) {
  const int back = (weekday(day) - (weekStartsMonday ? 1 : 0) + 7) % 7;
  return day - back;
}

int32_t gridStart(const int32_t day, const bool weekStartsMonday) {
  int year = 0;
  int month = 0;
  int dayOfMonth = 0;
  civilOf(day, year, month, dayOfMonth);
  return weekStart(day - (dayOfMonth - 1), weekStartsMonday);
}

int64_t windowStartUtc(const State& s, const int64_t nowUtc) { return windowStart(s, nowUtc); }

int64_t earliest(const int64_t a, const int64_t b) {
  if (a == 0) return b;
  if (b == 0) return a;
  return a < b ? a : b;
}

int64_t nextAlertUtc(const State& s, const int64_t fromUtc, const char* posixTz, const bool trusted) {
  if (!trusted) return 0;
  int64_t next = 0;
  int32_t occ = 0;
  for (const Event& e : s.events) {
    if (!e.used) continue;
    if (e.snoozeUntilUtc > fromUtc) next = earliest(next, e.snoozeUntilUtc);
    next = earliest(next, nextEventAlert(e, fromUtc, posixTz, occ));
  }
  for (const Reminder& r : s.reminders) {
    if (!r.used) continue;
    if (r.snoozeUntilUtc > fromUtc) next = earliest(next, r.snoozeUntilUtc);
    next = earliest(next, nextReminderAlert(r, fromUtc, posixTz, occ));
  }
  return next;
}

uint8_t collectDue(const State& s, const int64_t nowUtc, const char* posixTz, const bool trusted, DueRef* out,
                   const uint8_t cap) {
  if (!trusted) return 0;
  const int64_t from = windowStart(s, nowUtc);
  uint8_t n = 0;
  int32_t occ = 0;
  for (const Event& e : s.events) {
    if (n >= cap) break;
    if (!e.used) continue;
    if (e.snoozeUntilUtc != 0 && e.snoozeUntilUtc <= nowUtc) {
      out[n++] = DueRef{KindEvent, e.id, -1};
      continue;
    }
    const int64_t a = nextEventAlert(e, from, posixTz, occ);
    if (a != 0 && a <= nowUtc) out[n++] = DueRef{KindEvent, e.id, occ};
  }
  for (const Reminder& r : s.reminders) {
    if (n >= cap) break;
    if (!r.used) continue;
    if (r.snoozeUntilUtc != 0 && r.snoozeUntilUtc <= nowUtc) {
      out[n++] = DueRef{KindReminder, r.id, -1};
      continue;
    }
    const int64_t a = nextReminderAlert(r, from, posixTz, occ);
    if (a != 0 && a <= nowUtc) out[n++] = DueRef{KindReminder, r.id, occ};
  }
  return n;
}

void settle(State& s, const DueRef* items, const uint8_t n, const int64_t nowUtc, const bool snooze,
            const bool trusted) {
  for (uint8_t i = 0; i < n; ++i) {
    int64_t* snoozeUntil = snoozeOf(s, items[i]);
    if (snoozeUntil != nullptr) *snoozeUntil = snooze ? nowUtc + clockcore::kSnoozeSec : 0;
  }
  markChecked(s, nowUtc, trusted);
}

void giveUp(State& s, const DueRef* items, const uint8_t n, const int64_t ringStartUtc, const int64_t nowUtc,
            const char* posixTz, const bool trusted) {
  const int64_t from = windowStart(s, ringStartUtc);
  int32_t occ = 0;
  for (uint8_t i = 0; i < n; ++i) {
    if (items[i].kind == KindEvent) {
      const Event* e = findIn(s.events, items[i].id);
      if (e == nullptr) continue;
      const int64_t a = e->snoozeUntilUtc != 0 ? e->snoozeUntilUtc : nextEventAlert(*e, from, posixTz, occ);
      if (a != 0) addMissed(s, KindEvent, e->id, a, e->title);
    } else {
      const Reminder* r = findIn(s.reminders, items[i].id);
      if (r == nullptr) continue;
      const int64_t a = r->snoozeUntilUtc != 0 ? r->snoozeUntilUtc : nextReminderAlert(*r, from, posixTz, occ);
      if (a != 0) addMissed(s, KindReminder, r->id, a, r->title);
    }
  }
  settle(s, items, n, nowUtc, /*snooze=*/false, trusted);
}

void markChecked(State& s, const int64_t nowUtc, const bool trusted) {
  if (trusted) s.lastCheckUtc = nowUtc;
}

void classifyAtBoot(State& s, const int64_t nowUtc, const char* posixTz, const bool trusted) {
  if (!trusted) return;
  const int64_t cutoff = nowUtc - clockcore::kLateRingSec;
  const int64_t from = windowStart(s, nowUtc);
  int32_t occ = 0;
  for (Event& e : s.events) {
    if (!e.used) continue;
    const int64_t a = e.snoozeUntilUtc != 0 ? e.snoozeUntilUtc : nextEventAlert(e, from, posixTz, occ);
    if (a != 0 && a < cutoff) {
      addMissed(s, KindEvent, e.id, a, e.title);
      e.snoozeUntilUtc = 0;
    }
  }
  for (Reminder& r : s.reminders) {
    if (!r.used) continue;
    const int64_t a = r.snoozeUntilUtc != 0 ? r.snoozeUntilUtc : nextReminderAlert(r, from, posixTz, occ);
    if (a != 0 && a < cutoff) {
      addMissed(s, KindReminder, r.id, a, r.title);
      r.snoozeUntilUtc = 0;
    }
  }
  // The window opens just before the cutoff, so an alert exactly
  // kLateRingSec late is still in it.
  if (s.lastCheckUtc < cutoff - 1) s.lastCheckUtc = cutoff - 1;
}

void onClockJump(State& s, const int64_t nowUtc, const char* posixTz, const bool trustedBefore, const bool trustedNow) {
  if (!trustedNow) return;
  if (!trustedBefore) {
    markChecked(s, nowUtc, true);
    return;
  }
  classifyAtBoot(s, nowUtc, posixTz, true);
}

void clearMissed(State& s) { s.missedCount = 0; }

TickResult tickDaily(State& s, const uint32_t id, const int32_t today) {
  TickResult result;
  const DailyTask* task = findDaily(s, id);
  if (today < 0 || task == nullptr) return result;
  DayTicks* ticks = ticksFor(s, today, /*create=*/true);
  if (ticks != nullptr && !dailyTicked(s, id, today) && ticks->count < kMaxDaily) ticks->ids[ticks->count++] = id;

  // A day back is a clock set back, and pays nothing. More than that is a
  // clock that was wrong ahead and has been corrected: its ledger is not a
  // record of days already paid.
  if (today < s.paidDay - 1) {
    s.paidDay = today - 1;
    if (s.bonusDay >= today) s.bonusDay = today - 1;
  }
  if (today < s.paidDay) return result;
  if (today > s.paidDay) {
    s.paidDay = today;
    s.paidCount = 0;
  }
  const uint32_t hash = titleHash(task->title);
  if (!ledgerHas(s, id, hash) && s.paidCount < kMaxPaid) {
    s.paid[s.paidCount++] = Paid{id, hash};
    result.pay = wallet::kDailyTaskPay;
  }
  if (today > s.bonusDay && allDailyTicked(s, today)) {
    s.bonusDay = today;
    result.bonus = wallet::kDailyBonus;
  }
  return result;
}

void untickDaily(State& s, const uint32_t id, const int32_t today) {
  DayTicks* ticks = ticksFor(s, today, /*create=*/false);
  if (ticks == nullptr || today < 0) return;
  for (uint8_t i = 0; i < ticks->count; ++i) {
    if (ticks->ids[i] != id) continue;
    ticks->ids[i] = ticks->ids[--ticks->count];
    ticks->ids[ticks->count] = 0;
    return;
  }
}

bool dailyTicked(const State& s, const uint32_t id, const int32_t day) {
  const DayTicks* ticks = ticksFor(s, day);
  if (ticks == nullptr) return false;
  for (uint8_t i = 0; i < ticks->count; ++i) {
    if (ticks->ids[i] == id) return true;
  }
  return false;
}

TickResult tickOneOff(State& s, const uint32_t id, const int32_t today) {
  TickResult result;
  OneOff* o = findOneOff(s, id);
  if (o == nullptr || today < 0) return result;
  o->doneDay = today;
  if (!o->paid) {
    o->paid = true;
    result.pay = wallet::kOneOffTaskPay;
  }
  return result;
}

void untickOneOff(State& s, const uint32_t id) {
  if (OneOff* o = findOneOff(s, id)) o->doneDay = -1;
}

bool markReminderDone(State& s, const uint32_t id, const int32_t occ) {
  Reminder* r = findReminder(s, id);
  if (r == nullptr || reminderDone(*r, occ)) return true;
  const int32_t oldest = nextOccurrence(r->day, r->repeat, r->doneBefore);
  if (occ == oldest) {
    advanceDoneBefore(*r, occ);
    return true;
  }
  if (r->doneAheadCount == kMaxDoneAhead) return false;
  r->doneAhead[r->doneAheadCount++] = occ;
  return true;
}

bool unmarkReminderDone(State& s, const uint32_t id, const int32_t occ) {
  Reminder* r = findReminder(s, id);
  if (r == nullptr || !reminderDone(*r, occ)) return true;
  const int i = findAhead(*r, occ);
  if (i >= 0) {
    dropAhead(*r, static_cast<uint8_t>(i));
    return true;
  }
  // Below doneBefore: every occurrence between it and doneBefore has to be
  // listed as done instead.
  uint8_t need = 0;
  for (int32_t d = nextOccurrence(r->day, r->repeat, occ + 1); d != kNoDay && d < r->doneBefore;
       d = nextOccurrence(r->day, r->repeat, d + 1)) {
    ++need;
  }
  if (r->doneAheadCount + need > kMaxDoneAhead) return false;
  for (int32_t d = nextOccurrence(r->day, r->repeat, occ + 1); d != kNoDay && d < r->doneBefore;
       d = nextOccurrence(r->day, r->repeat, d + 1)) {
    r->doneAhead[r->doneAheadCount++] = d;
  }
  r->doneBefore = occ;
  return true;
}

uint8_t overdueReminders(const State& s, const int32_t today, Occurrence* out, const uint8_t cap) {
  uint8_t n = 0;
  for (const Reminder& r : s.reminders) {
    if (!r.used) continue;
    for (int32_t d = nextOccurrence(r.day, r.repeat, r.doneBefore); d != kNoDay && d < today;
         d = nextOccurrence(r.day, r.repeat, d + 1)) {
      if (reminderDone(r, d)) continue;
      // Kept oldest first: insert in place, dropping the newest past the cap.
      int at = n;
      while (at > 0 && out[at - 1].day > d) --at;
      if (at >= cap) break;
      const int last = n < cap ? n : cap - 1;
      for (int j = last; j > at; --j) out[j] = out[j - 1];
      out[at] = Occurrence{r.id, d};
      if (n < cap) ++n;
    }
  }
  return n;
}

uint8_t overdueByReminder(const State& s, const int32_t today, Overdue* out, const uint8_t cap, uint8_t& total) {
  uint8_t n = 0;
  total = 0;
  for (const Reminder& r : s.reminders) {
    if (!r.used) continue;
    Overdue o{r.id, kNoDay, 0};
    for (int32_t d = nextOccurrence(r.day, r.repeat, r.doneBefore); d != kNoDay && d < today;
         d = nextOccurrence(r.day, r.repeat, d + 1)) {
      if (reminderDone(r, d)) continue;
      if (o.count == 0) o.oldest = d;
      if (o.count < UINT16_MAX) ++o.count;
    }
    if (o.count == 0) continue;
    ++total;
    int at = n;
    while (at > 0 && out[at - 1].oldest > o.oldest) --at;
    if (at >= cap) continue;
    const int last = n < cap ? n : cap - 1;
    for (int j = last; j > at; --j) out[j] = out[j - 1];
    out[at] = o;
    if (n < cap) ++n;
  }
  return n;
}

uint8_t oneOffsOn(const State& s, const int32_t day, const int32_t today, uint32_t* out, const uint8_t cap) {
  uint8_t n = 0;
  for (const OneOff& o : s.oneOffs) {
    if (!o.used || n >= cap) continue;
    const bool open = o.doneDay < 0;
    bool listed = false;
    if (day == today) {
      listed = (open && o.day <= today) || o.doneDay == today;
    } else if (day < today) {
      listed = o.doneDay == day || (open && o.day == day);
    } else {
      listed = o.day == day;
    }
    if (listed) out[n++] = o.id;
  }
  return n;
}

void pruneHistory(State& s, const int32_t today) {
  for (DayTicks& h : s.history) {
    if (h.day >= 0 && h.day < today - kHistoryDays + 1) h = DayTicks{};
  }
}

void reset(State& s) {
  s.~State();
  new (&s) State();
}

}  // namespace calcore
