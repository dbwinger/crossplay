#include "ClockCore.h"

#include <cstring>
#include <ctime>

#include "ClockZone.h"

namespace clockcore {
namespace {

// Days since 1970-01-01 of a proleptic Gregorian date, and back.
// (Howard Hinnant's days_from_civil / civil_from_days.)
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civilFromDays(int64_t z, int& y, int& m, int& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  y = static_cast<int>(yoe + era * 400 + (m <= 2));
}

// 0 Sunday .. 6 Saturday. 1970-01-01 was a Thursday.
int weekdayOfDays(int64_t days) {
  const int64_t w = (days + 4) % 7;
  return static_cast<int>(w < 0 ? w + 7 : w);
}

// Wall-clock minutes since the epoch: a total order on local times that is
// blind to the zone, for comparing what a clock face shows.
int64_t wallMinutes(const struct tm& t) {
  return (daysFromCivil(t.tm_year + 1900, static_cast<unsigned>(t.tm_mon + 1), static_cast<unsigned>(t.tm_mday)) * 24 +
          t.tm_hour) *
             60 +
         t.tm_min;
}

// The first instant whose local wall time is at or after `target`'s, given a
// starting guess at or before it. Only reached in a DST gap, where the wall
// time asked for never happens; the gap is at most a few hours.
int64_t firstInstantAtOrAfter(const struct tm& target, int64_t guess, const char* tz) {
  const int64_t want = wallMinutes(target);
  int64_t t = guess - (guess % 60);
  for (int step = 0; step < 6 * 60; ++step, t += 60) {
    struct tm local{};
    if (clockzone::toLocal(t, tz, local) && wallMinutes(local) >= want) return t;
  }
  return guess;
}

// The instant the local `y-m-d h:mi` first shows on the clock.
int64_t firstInstantOf(int y, int m, int d, int h, int mi, const char* tz) {
  struct tm want{};
  want.tm_year = y - 1900;
  want.tm_mon = m - 1;
  want.tm_mday = d;
  want.tm_hour = h;
  want.tm_min = mi;

  int64_t best = 0;
  int64_t lowest = 0;
  for (int isdst = 0; isdst <= 1; ++isdst) {
    struct tm guess = want;
    guess.tm_isdst = isdst;
    const int64_t t = clockzone::fromLocal(guess, tz);
    if (lowest == 0 || t < lowest) lowest = t;
    struct tm back{};
    if (!clockzone::toLocal(t, tz, back)) continue;
    const bool shows = back.tm_year == want.tm_year && back.tm_mon == want.tm_mon && back.tm_mday == want.tm_mday &&
                       back.tm_hour == want.tm_hour && back.tm_min == want.tm_min;
    if (shows && (best == 0 || t < best)) best = t;
  }
  return best != 0 ? best : firstInstantAtOrAfter(want, lowest, tz);
}

// 2020-01-01: no window opened before this was opened on a clock that knew
// the date.
constexpr int64_t kWindowFloorUtc = 1577836800;

// Where the alarm window opens: the last check, or just before now when there
// is none, when it predates any real date, or when the clock has been set
// back behind it.
int64_t windowStart(const State& s, int64_t nowUtc) {
  const bool none = s.lastCheckUtc < kWindowFloorUtc || s.lastCheckUtc > nowUtc;
  return none ? nowUtc - 1 : s.lastCheckUtc;
}

void addMissed(State& s, uint8_t kind, int64_t atUtc, const char* label) {
  if (s.missedCount == kMaxMissed) {
    std::memmove(&s.missed[0], &s.missed[1], sizeof(Missed) * (kMaxMissed - 1));
    --s.missedCount;
  }
  Missed& m = s.missed[s.missedCount++];
  m.kind = kind;
  m.atUtc = atUtc;
  std::strncpy(m.label, label, kLabelMax - 1);
  m.label[kLabelMax - 1] = '\0';
}

}  // namespace

int64_t nextAlarmUtc(const Alarm& a, const int64_t fromUtc, const char* posixTz) {
  if (!a.used || !a.enabled) return 0;
  if (a.snoozeUntilUtc > fromUtc) return a.snoozeUntilUtc;

  struct tm today{};
  if (!clockzone::toLocal(fromUtc, posixTz, today)) return 0;
  const int64_t day0 = daysFromCivil(today.tm_year + 1900, static_cast<unsigned>(today.tm_mon + 1),
                                     static_cast<unsigned>(today.tm_mday));

  for (int offset = 0; offset <= 8; ++offset) {
    const int64_t day = day0 + offset;
    if (a.days != 0 && !(a.days & (1u << weekdayOfDays(day)))) continue;
    int y = 0;
    int m = 0;
    int d = 0;
    civilFromDays(day, y, m, d);
    const int64_t t = firstInstantOf(y, m, d, a.hour, a.minute, posixTz);
    if (t > fromUtc) return t;
  }
  return 0;
}

int64_t nextRingUtc(const State& s, const int64_t nowUtc, const char* posixTz, const bool clockTrusted) {
  int64_t next = 0;
  for (const Timer& t : s.timers) {
    if (t.used && (next == 0 || t.endUtc < next)) next = t.endUtc;
  }
  if (clockTrusted) {
    const int64_t from = windowStart(s, nowUtc);
    for (const Alarm& a : s.alarms) {
      const int64_t r = nextAlarmUtc(a, from, posixTz);
      if (r != 0 && (next == 0 || r < next)) next = r;
    }
  }
  return next;
}

uint8_t collectDue(const State& s, const int64_t nowUtc, const char* posixTz, const bool clockTrusted, DueItem* out,
                   const uint8_t cap) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < kMaxTimers && n < cap; ++i) {
    if (s.timers[i].used && s.timers[i].endUtc <= nowUtc) out[n++] = DueItem{KindTimer, i};
  }
  if (!clockTrusted) return n;
  const int64_t from = windowStart(s, nowUtc);
  for (uint8_t i = 0; i < kMaxAlarms && n < cap; ++i) {
    const int64_t r = nextAlarmUtc(s.alarms[i], from, posixTz);
    if (r != 0 && r <= nowUtc) out[n++] = DueItem{KindAlarm, i};
  }
  return n;
}

void settle(State& s, const DueItem* items, const uint8_t n, const int64_t nowUtc, const bool snooze,
            const bool clockTrusted) {
  for (uint8_t i = 0; i < n; ++i) {
    if (items[i].kind == KindTimer && items[i].index < kMaxTimers) {
      Timer& t = s.timers[items[i].index];
      if (snooze) {
        t.endUtc = nowUtc + kSnoozeSec;
      } else {
        t = Timer{};
      }
    } else if (items[i].kind == KindAlarm && items[i].index < kMaxAlarms) {
      Alarm& a = s.alarms[items[i].index];
      if (snooze) {
        a.snoozeUntilUtc = nowUtc + kSnoozeSec;
      } else {
        a.snoozeUntilUtc = 0;
        if (a.days == 0) a.enabled = false;
      }
    }
  }
  if (clockTrusted) s.lastCheckUtc = nowUtc;
}

void giveUp(State& s, const DueItem* items, const uint8_t n, const int64_t ringStartUtc, const int64_t nowUtc,
            const char* posixTz, const bool clockTrusted) {
  const int64_t from = windowStart(s, ringStartUtc);
  for (uint8_t i = 0; i < n; ++i) {
    if (items[i].kind == KindTimer && items[i].index < kMaxTimers) {
      const Timer& t = s.timers[items[i].index];
      if (t.used) addMissed(s, KindTimer, t.endUtc, t.label);
    } else if (items[i].kind == KindAlarm && items[i].index < kMaxAlarms) {
      const Alarm& a = s.alarms[items[i].index];
      const int64_t r = nextAlarmUtc(a, from, posixTz);
      if (r != 0) addMissed(s, KindAlarm, r, a.label);
    }
  }
  settle(s, items, n, nowUtc, /*snooze=*/false, clockTrusted);
}

void markChecked(State& s, const int64_t nowUtc, const bool clockTrusted) {
  if (clockTrusted) s.lastCheckUtc = nowUtc;
}

bool clockJumped(const int64_t lastUtc, const int64_t lastMs, const int64_t nowUtc, const int64_t nowMs) {
  constexpr int64_t kSlackSec = 5;
  const int64_t drift = (nowUtc - lastUtc) - (nowMs - lastMs) / 1000;
  return drift > kSlackSec || drift < -kSlackSec;
}

void onClockJump(State& s, const int64_t nowUtc, const char* posixTz, const bool trustedBefore, const bool trustedNow) {
  if (!trustedNow) return;
  if (!trustedBefore) {
    markChecked(s, nowUtc, true);
    return;
  }
  classifyAtBoot(s, nowUtc, posixTz, true);
}

void classifyAtBoot(State& s, const int64_t nowUtc, const char* posixTz, const bool clockTrusted) {
  const int64_t cutoff = nowUtc - kLateRingSec;
  for (Timer& t : s.timers) {
    if (t.used && t.endUtc < cutoff) {
      addMissed(s, KindTimer, t.endUtc, t.label);
      t = Timer{};
    }
  }
  if (!clockTrusted) return;
  const int64_t from = windowStart(s, nowUtc);
  for (Alarm& a : s.alarms) {
    const int64_t r = nextAlarmUtc(a, from, posixTz);
    if (r != 0 && r < cutoff) {
      addMissed(s, KindAlarm, r, a.label);
      a.snoozeUntilUtc = 0;
      if (a.days == 0) a.enabled = false;
    }
  }
  // The window opens just before the cutoff, so an alarm exactly
  // kLateRingSec late is still in it.
  if (s.lastCheckUtc < cutoff - 1) s.lastCheckUtc = cutoff - 1;
}

uint32_t armSeconds(const uint32_t waitSec) {
  if (waitSec == 0) return 0;
  const uint32_t lead = waitSec / 50 > 5 ? waitSec / 50 : 5;
  return waitSec > lead ? waitSec - lead : 1;
}

uint32_t earliestSeconds(const uint32_t a, const uint32_t b) {
  if (a == 0) return b;
  if (b == 0) return a;
  return a < b ? a : b;
}

int64_t stopwatchElapsedMs(const Stopwatch& w, const int64_t nowMs) {
  return w.accumMs + (w.running ? nowMs - w.startMs : 0);
}

int daysInMonth(const int year, const int month) {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 31;
  const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  return kDays[month - 1] + (month == 2 && leap ? 1 : 0);
}

namespace {
int wrap(const int value, const int lo, const int hi) {
  const int span = hi - lo + 1;
  int v = (value - lo) % span;
  if (v < 0) v += span;
  return lo + v;
}
}  // namespace

void stepField(Civil& c, const Field field, const int delta) {
  switch (field) {
    case FieldYear:
      c.year += delta;
      if (c.year < kMinYear) c.year = kMinYear;
      if (c.year > kMaxYear) c.year = kMaxYear;
      break;
    case FieldMonth:
      c.month = wrap(c.month + delta, 1, 12);
      break;
    case FieldDay:
      c.day = wrap(c.day + delta, 1, daysInMonth(c.year, c.month));
      break;
    case FieldHour:
      c.hour = wrap(c.hour + delta, 0, 23);
      break;
    case FieldMinute:
      c.minute = wrap(c.minute + delta, 0, 59);
      break;
  }
  const int last = daysInMonth(c.year, c.month);
  if (c.day > last) c.day = last;
}

Civil setTimeStart(const int64_t nowUtc, const bool trusted, const int64_t floorUtc, const char* posixTz) {
  Civil c;
  if (trusted) {
    struct tm local{};
    if (clockzone::toLocal(nowUtc, posixTz, local)) {
      c.year = local.tm_year + 1900;
      c.month = local.tm_mon + 1;
      c.day = local.tm_mday;
      c.hour = local.tm_hour;
      c.minute = local.tm_min;
      return c;
    }
  }
  const int64_t days = (floorUtc >= 0 ? floorUtc : 0) / 86400;
  civilFromDays(days, c.year, c.month, c.day);
  if (c.year < kMinYear) c = Civil{};
  return c;
}

int64_t civilToUtc(const Civil& c, const char* posixTz) {
  return firstInstantOf(c.year, c.month, c.day, c.hour, c.minute, posixTz);
}

}  // namespace clockcore
