// The Clock app's model: when each alarm and timer rings next, what is due,
// what snooze and dismiss do, and what a boot classifies as missed.
//
// Times are written as local civil times in a named zone and converted with
// timegm plus the zone's known offset, so a wrong DST rule in the code under
// test cannot also be the rule the expectation was built with.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "../../src/apps_local/clock/ClockCore.h"
#include "../../src/apps_local/clock/ClockZone.h"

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

constexpr const char* NY = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char* UTC = "UTC0";

// The UTC instant of a civil time `offsetHours` from UTC (EST is -5, EDT -4).
int64_t at(int y, int mo, int d, int h, int mi, int offsetHours) {
  struct tm t{};
  t.tm_year = y - 1900;
  t.tm_mon = mo - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min = mi;
  return static_cast<int64_t>(timegm(&t)) - offsetHours * 3600LL;
}

clockcore::Alarm alarm(uint8_t hour, uint8_t minute, uint8_t days) {
  clockcore::Alarm a{};
  a.used = true;
  a.enabled = true;
  a.hour = hour;
  a.minute = minute;
  a.days = days;
  return a;
}

constexpr uint8_t kEveryDay = 0x7F;
constexpr uint8_t kWeekdays = 0x3E;  // Mon..Fri

void testAlarmNextTodayAndTomorrow() {
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  check(clockcore::nextAlarmUtc(alarm(7, 30, kEveryDay), now, NY) == at(2026, 12, 8, 7, 30, -5),
        "a 07:30 daily alarm at 08:00 rings tomorrow");
  check(clockcore::nextAlarmUtc(alarm(9, 0, kEveryDay), now, NY) == at(2026, 12, 7, 9, 0, -5),
        "a 09:00 daily alarm at 08:00 rings today");
  check(clockcore::nextAlarmUtc(alarm(8, 0, kEveryDay), now, NY) == at(2026, 12, 8, 8, 0, -5),
        "an alarm AT now rings tomorrow: strictly after");
}

void testAlarmWeekdaysSkipWeekend() {
  const int64_t friEvening = at(2026, 12, 11, 18, 0, -5);
  check(clockcore::nextAlarmUtc(alarm(7, 0, kWeekdays), friEvening, NY) == at(2026, 12, 14, 7, 0, -5),
        "a weekday alarm on Friday evening rings Monday");
  check(clockcore::nextAlarmUtc(alarm(7, 0, 0), friEvening, NY) == at(2026, 12, 12, 7, 0, -5),
        "a once alarm rings on the next day at all");
}

void testAlarmDstGap() {
  const int64_t now = at(2027, 3, 14, 0, 0, -5);
  check(clockcore::nextAlarmUtc(alarm(2, 30, kEveryDay), now, NY) == at(2027, 3, 14, 3, 0, -4),
        "02:30 on spring-forward day rings at 03:00 EDT");
}

void testAlarmDstOverlapOnce() {
  const int64_t now = at(2026, 11, 1, 0, 0, -4);
  const int64_t first = clockcore::nextAlarmUtc(alarm(1, 30, kEveryDay), now, NY);
  check(first == at(2026, 11, 1, 1, 30, -4), "01:30 on fall-back day rings at the first 01:30 (EDT)");
  check(clockcore::nextAlarmUtc(alarm(1, 30, kEveryDay), first + 1, NY) == at(2026, 11, 2, 1, 30, -5),
        "and not again at the second 01:30 that night");
}

void testSnoozeWinsUntilPassed() {
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  clockcore::Alarm a = alarm(7, 0, kEveryDay);
  a.snoozeUntilUtc = now + 300;
  check(clockcore::nextAlarmUtc(a, now, NY) == now + 300, "a pending snooze is the next ring");
  check(clockcore::nextAlarmUtc(a, now + 301, NY) == at(2026, 12, 8, 7, 0, -5),
        "a passed snooze gives way to the schedule");
  a.enabled = false;
  a.snoozeUntilUtc = 0;
  check(clockcore::nextAlarmUtc(a, now, NY) == 0, "a disabled alarm never rings");
}

void testUntrustedClockSkipsAlarmsNotTimers() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.alarms[0] = alarm(8, 1, kEveryDay);
  check(clockcore::nextRingUtc(s, now, NY, true) == now + 60, "trusted: the alarm is next");
  check(clockcore::nextRingUtc(s, now, NY, false) == 0, "untrusted: no alarm is scheduled");
  s.timers[0].used = true;
  s.timers[0].endUtc = now + 600;
  check(clockcore::nextRingUtc(s, now, NY, false) == now + 600, "untrusted: a timer still is");
}

void testDueCollectsAllSameSecond() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.timers[0].used = true;
  s.timers[0].endUtc = now;
  s.timers[2].used = true;
  s.timers[2].endUtc = now;
  s.alarms[1] = alarm(8, 0, kEveryDay);
  clockcore::DueItem items[8];
  const uint8_t n = clockcore::collectDue(s, now, NY, true, items, 8);
  check(n == 3, "two timers and an alarm at the same second are all due");
  s.timers[1].used = true;
  s.timers[1].endUtc = now + 1;
  check(clockcore::collectDue(s, now, NY, true, items, 8) == 3, "a timer a second later is not due yet");
  check(clockcore::collectDue(s, now, NY, true, items, 2) == 2, "the cap is honored");
}

void testDueIncludesExpiredSnooze() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.lastCheckUtc = now - 10;
  s.alarms[0] = alarm(6, 0, kEveryDay);
  s.alarms[0].snoozeUntilUtc = now - 5;
  s.timers[0].used = true;
  s.timers[0].endUtc = now - 30;
  clockcore::DueItem items[8];
  check(clockcore::collectDue(s, now, NY, true, items, 8) == 2, "an expired snooze joins a timer already ringing");
}

void testSettleDismissFreesAndDisablesOnce() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.timers[0].used = true;
  s.timers[0].endUtc = now;
  s.alarms[0] = alarm(8, 0, 0);
  s.alarms[1] = alarm(8, 0, kEveryDay);
  s.alarms[1].snoozeUntilUtc = now;
  clockcore::DueItem items[8];
  const uint8_t n = clockcore::collectDue(s, now, NY, true, items, 8);
  clockcore::settle(s, items, n, now, /*snooze=*/false, true);
  check(!s.timers[0].used, "dismiss frees a timer");
  check(!s.alarms[0].enabled, "dismiss disables a once alarm");
  check(s.alarms[1].enabled && s.alarms[1].snoozeUntilUtc == 0, "dismiss clears a repeating alarm's snooze");
  check(clockcore::collectDue(s, now, NY, true, items, 8) == 0, "nothing is due after dismiss");
}

void testSettleSnoozeTimerBecomesNewTimer() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.timers[0].used = true;
  s.timers[0].endUtc = now;
  s.timers[0].durationSec = 600;
  s.alarms[0] = alarm(8, 0, kEveryDay);
  clockcore::DueItem items[8];
  const uint8_t n = clockcore::collectDue(s, now, NY, true, items, 8);
  clockcore::settle(s, items, n, now, /*snooze=*/true, true);
  check(s.timers[0].used && s.timers[0].endUtc == now + clockcore::kSnoozeSec, "a snoozed timer rings again later");
  check(s.alarms[0].snoozeUntilUtc == now + clockcore::kSnoozeSec, "a snoozed alarm rings again later");
  check(clockcore::nextRingUtc(s, now, NY, true) == now + clockcore::kSnoozeSec, "the next ring is the snooze");
}

void testClassifyBootMissedAfterLateWindow() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.timers[0].used = true;
  s.timers[0].endUtc = now - 61;
  std::strcpy(s.timers[0].label, "TEA");
  s.timers[1].used = true;
  s.timers[1].endUtc = now - 59;
  clockcore::classifyAtBoot(s, now, NY, true);
  check(!s.timers[0].used, "61 s late is not rung");
  check(s.missedCount == 1 && s.missed[0].kind == 0 && std::strcmp(s.missed[0].label, "TEA") == 0,
        "and is recorded as missed");
  check(s.timers[1].used, "59 s late is still due");
}

void testClassifyBootMissedAlarmMovesOn() {
  clockcore::State s{};
  // Last checked at 06:00; the device was flat until 09:00, past both 07:00s.
  s.lastCheckUtc = at(2026, 12, 7, 6, 0, -5);
  s.alarms[0] = alarm(7, 0, kEveryDay);
  s.alarms[1] = alarm(7, 0, 0);
  s.alarms[2] = alarm(8, 59, kEveryDay);
  const int64_t nine = at(2026, 12, 7, 9, 0, -5);
  clockcore::classifyAtBoot(s, nine, NY, true);
  check(s.missedCount == 2, "both alarms two hours late are missed");
  check(s.alarms[0].enabled, "a repeating alarm stays on, for tomorrow");
  check(!s.alarms[1].enabled, "a once alarm is spent");
  clockcore::DueItem items[4];
  const uint8_t n = clockcore::collectDue(s, nine, NY, true, items, 4);
  check(n == 1 && items[0].kind == 1 && items[0].index == 2, "the alarm a minute late still rings, alone");
}

void testMissedCapDropsOldest() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  for (int i = 0; i < clockcore::kMaxMissed + 2; ++i) {
    s.timers[0].used = true;
    s.timers[0].endUtc = now - 1000 + i;
    std::snprintf(s.timers[0].label, sizeof(s.timers[0].label), "T%d", i);
    clockcore::classifyAtBoot(s, now, NY, true);
  }
  check(s.missedCount == clockcore::kMaxMissed, "missed stops at its cap");
  check(std::strcmp(s.missed[clockcore::kMaxMissed - 1].label, "T9") == 0, "the newest is kept");
  check(std::strcmp(s.missed[0].label, "T2") == 0, "the oldest are dropped");
}

void testGiveUpRecordsMissedAndDismisses() {
  clockcore::State s{};
  const int64_t now = at(2026, 12, 7, 8, 0, -5);
  s.timers[0].used = true;
  s.timers[0].endUtc = now;
  std::strcpy(s.timers[0].label, "EGGS");
  s.alarms[0] = alarm(8, 0, kWeekdays);
  clockcore::DueItem items[4];
  const uint8_t n = clockcore::collectDue(s, now, NY, true, items, 4);
  clockcore::giveUp(s, items, n, now, now + clockcore::kRingGiveUpSec, NY, true);
  check(s.missedCount == 2, "a ring nobody answered is missed, every item of it");
  check(s.missed[0].kind == clockcore::KindTimer && s.missed[0].atUtc == now &&
            std::strcmp(s.missed[0].label, "EGGS") == 0,
        "the timer is missed at the instant it rang");
  check(s.missed[1].kind == clockcore::KindAlarm && s.missed[1].atUtc == now, "and so is the alarm");
  check(!s.timers[0].used && s.alarms[0].enabled, "and both are dismissed: the timer freed, the alarm kept");
  check(clockcore::collectDue(s, now + clockcore::kRingGiveUpSec, NY, true, items, 4) == 0, "nothing rings again");
}

void testClockSetForwardDoesNotFireAlarm() {
  clockcore::State s{};
  s.lastCheckUtc = at(2026, 12, 7, 6, 0, -5);
  s.alarms[0] = alarm(7, 0, kEveryDay);
  const int64_t eight = at(2026, 12, 7, 8, 0, -5);
  clockcore::DueItem items[4];
  check(clockcore::collectDue(s, eight, NY, true, items, 4) == 1,
        "without a mark, an alarm the clock ran past is due (rung late)");
  clockcore::markChecked(s, eight, true);
  check(clockcore::collectDue(s, eight, NY, true, items, 4) == 0, "Set time marks the jump: nothing is due");
  check(clockcore::nextRingUtc(s, eight, NY, true) == at(2026, 12, 8, 7, 0, -5), "the alarm is tomorrow's");
}

void testEarliestSeconds() {
  check(clockcore::earliestSeconds(0, 0) == 0, "none and none is none");
  check(clockcore::earliestSeconds(0, 5) == 5, "none and 5 is 5");
  check(clockcore::earliestSeconds(7, 0) == 7, "7 and none is 7");
  check(clockcore::earliestSeconds(7, 5) == 5, "7 and 5 is 5");
}

void testStopwatchAcrossPause() {
  clockcore::Stopwatch w{};
  check(clockcore::stopwatchElapsedMs(w, 5000) == 0, "a fresh stopwatch reads zero");
  w.running = true;
  w.startMs = 1000;
  check(clockcore::stopwatchElapsedMs(w, 4500) == 3500, "running: now minus start");
  w.running = false;
  w.accumMs = 3500;
  check(clockcore::stopwatchElapsedMs(w, 999999) == 3500, "paused: frozen at what accumulated");
  w.running = true;
  w.startMs = 10000;
  check(clockcore::stopwatchElapsedMs(w, 12000) == 5500, "resumed: accumulated plus the new run");
}

void testZoneCallsRestoreTz() {
  setenv("TZ", UTC, 1);
  tzset();
  struct tm out{};
  check(clockzone::toLocal(at(2026, 7, 1, 12, 0, 0), NY, out) && out.tm_hour == 8, "noon UTC in July is 08:00 NY");
  const char* tz = getenv("TZ");
  check(tz != nullptr && std::strcmp(tz, UTC) == 0, "toLocal puts TZ back");
  struct tm local{};
  local.tm_year = 2026 - 1900;
  local.tm_mon = 0;
  local.tm_mday = 15;
  local.tm_hour = 9;
  check(clockzone::fromLocal(local, NY) == at(2026, 1, 15, 9, 0, -5), "09:00 NY in January is 14:00 UTC");
  tz = getenv("TZ");
  check(tz != nullptr && std::strcmp(tz, UTC) == 0, "fromLocal puts TZ back");
  char zone[64];
  clockzone::currentZone(zone, sizeof(zone));
  check(std::strcmp(zone, UTC) == 0, "currentZone reads the device's zone");
  unsetenv("TZ");
  tzset();
  clockzone::currentZone(zone, sizeof(zone));
  check(std::strcmp(zone, "UTC0") == 0, "an unset TZ reads as UTC");
  clockzone::toLocal(0, NY, out);
  check(getenv("TZ") == nullptr, "an unset TZ stays unset");
}

void testSettimeDayClampsToMonth() {
  clockcore::Civil c{2026, 1, 31, 9, 0};
  clockcore::stepField(c, clockcore::FieldMonth, 1);
  check(c.month == 2 && c.day == 28, "31 Jan stepped to February is 28 Feb");
  c = clockcore::Civil{2028, 1, 31, 9, 0};
  clockcore::stepField(c, clockcore::FieldMonth, 1);
  check(c.day == 29, "and 29 Feb in a leap year");
  c = clockcore::Civil{2028, 2, 29, 9, 0};
  clockcore::stepField(c, clockcore::FieldYear, 1);
  check(c.year == 2029 && c.day == 28, "29 Feb stepped a year on is 28 Feb");
  c = clockcore::Civil{2026, 12, 31, 23, 59};
  clockcore::stepField(c, clockcore::FieldDay, 1);
  check(c.day == 1 && c.month == 12, "a day wraps within its month, the month stays");
  clockcore::stepField(c, clockcore::FieldMinute, 1);
  clockcore::stepField(c, clockcore::FieldHour, 1);
  check(c.minute == 0 && c.hour == 0 && c.day == 1, "minute and hour wrap alone");
  clockcore::stepField(c, clockcore::FieldMonth, 1);
  check(c.month == 1 && c.year == 2026, "the month wraps and leaves the year alone");
  c = clockcore::Civil{clockcore::kMinYear, 1, 1, 0, 0};
  clockcore::stepField(c, clockcore::FieldYear, -1);
  check(c.year == clockcore::kMinYear, "the year stops at its floor");
}

void testSettimeUntrustedStartsAtBuildDate() {
  // The build day is 2026-11-18; the RTC reads 2026-02-06, nine months behind.
  const int64_t floor = at(2026, 11, 18, 0, 0, 0);
  const int64_t rtc = at(2026, 2, 6, 12, 0, 0);
  const clockcore::Civil c = clockcore::setTimeStart(rtc, /*trusted=*/false, floor, UTC);
  check(c.year == 2026 && c.month == 11 && c.day == 18, "untrusted: Set time starts on the build day");
  const clockcore::Civil d = clockcore::setTimeStart(at(2026, 12, 7, 8, 30, -5), true, floor, NY);
  check(d.year == 2026 && d.month == 12 && d.day == 7 && d.hour == 8 && d.minute == 30,
        "trusted: Set time starts at now, in the device's zone");
}

void testSettimeRoundTripsThroughZone() {
  const clockcore::Civil c{2026, 7, 4, 12, 0};
  check(clockcore::civilToUtc(c, NY) == at(2026, 7, 4, 12, 0, -4), "noon on 4 July in NY is 16:00 UTC");
}

// C1: the sleep timer runs on the RC oscillator, about 1% off (docs/apps/fridge.md),
// so a wake is armed early by a margin and re-sleeps the rest.
void testArmSecondsLeadsTheRing() {
  check(clockcore::armSeconds(0) == 0, "nothing to ring: no wake");
  check(clockcore::armSeconds(3) == 1, "a ring 3 s out: wake at once");
  check(clockcore::armSeconds(120) == 115, "two minutes out: 5 s early");
  check(clockcore::armSeconds(8 * 3600) == 8 * 3600 - 576, "eight hours out: 2% early");
  const uint32_t wait = 8 * 3600;
  const uint32_t slowWake = clockcore::armSeconds(wait) * 101 / 100;
  check(slowWake <= wait, "a 1% slow oscillator still wakes before the ring");
}

// I2: the window is never stamped from an untrusted clock.
void testUntrustedSettleKeepsTheWindow() {
  clockcore::State s{};
  s.lastCheckUtc = at(2026, 12, 7, 6, 0, -5);
  s.timers[0].used = true;
  s.timers[0].endUtc = 946684800;  // 2000-01-01: a timer run on an unset clock
  clockcore::DueItem items[2];
  const uint8_t n = clockcore::collectDue(s, 946684800, NY, false, items, 2);
  clockcore::settle(s, items, n, 946684800, /*snooze=*/false, /*clockTrusted=*/false);
  check(!s.timers[0].used, "the timer is answered");
  check(s.lastCheckUtc == at(2026, 12, 7, 6, 0, -5), "but the alarm window does not move to 2000");
  clockcore::markChecked(s, 946684800, /*clockTrusted=*/false);
  check(s.lastCheckUtc == at(2026, 12, 7, 6, 0, -5), "nor does a mark from an unset clock");
}

void testAncientWindowIsNoWindow() {
  clockcore::State s{};
  s.lastCheckUtc = 946684800;  // stamped on an unset clock by an older build
  s.alarms[0] = alarm(7, 0, kEveryDay);
  const int64_t now = at(2026, 12, 7, 9, 0, -5);
  clockcore::classifyAtBoot(s, now, NY, true);
  check(s.missedCount == 0, "a window opened in 2000 files nothing as missed");
  clockcore::DueItem items[2];
  check(clockcore::collectDue(s, now, NY, true, items, 2) == 0, "and rings nothing");
}

void testClockJumpDetection() {
  check(!clockcore::clockJumped(1000, 50000, 1010, 60000), "ten seconds on both clocks: no jump");
  check(clockcore::clockJumped(1000, 50000, 1000 + 3600, 60000), "an hour of wall time in ten seconds: a jump");
  check(clockcore::clockJumped(5000, 50000, 1000, 60000), "the wall clock going back: a jump");
  check(!clockcore::clockJumped(1000, 50000, 1013, 60000), "three seconds of slack is not a jump");
}

void testJumpOverOnceAlarmIsMissedNotRung() {
  clockcore::State s{};
  const int64_t six = at(2026, 12, 7, 6, 0, -5);
  s.lastCheckUtc = six;
  s.alarms[0] = alarm(7, 0, 0);
  const int64_t ten = at(2026, 12, 7, 10, 0, -5);
  clockcore::onClockJump(s, ten, NY, /*trustedBefore=*/true, /*trustedNow=*/true);
  check(s.missedCount == 1 && !s.alarms[0].enabled, "a once-alarm the clock jumped over is missed and spent");
  clockcore::DueItem items[2];
  check(clockcore::collectDue(s, ten, NY, true, items, 2) == 0, "and does not ring late");
}

void testJumpFromUnsetClockFilesNothing() {
  clockcore::State s{};
  s.alarms[0] = alarm(7, 0, kEveryDay);
  s.alarms[1] = alarm(8, 0, 0);
  const int64_t ten = at(2026, 12, 7, 10, 0, -5);
  clockcore::onClockJump(s, ten, NY, /*trustedBefore=*/false, /*trustedNow=*/true);
  check(s.missedCount == 0, "the clock becoming known misses nothing: nothing was knowable");
  check(s.alarms[1].enabled, "a once-alarm survives the clock being set");
  clockcore::DueItem items[2];
  check(clockcore::collectDue(s, ten, NY, true, items, 2) == 0, "and nothing rings on the spot");
}

}  // namespace

int main() {
  testArmSecondsLeadsTheRing();
  testUntrustedSettleKeepsTheWindow();
  testAncientWindowIsNoWindow();
  testClockJumpDetection();
  testJumpOverOnceAlarmIsMissedNotRung();
  testJumpFromUnsetClockFilesNothing();
  testSettimeDayClampsToMonth();
  testSettimeUntrustedStartsAtBuildDate();
  testSettimeRoundTripsThroughZone();
  testAlarmNextTodayAndTomorrow();
  testAlarmWeekdaysSkipWeekend();
  testAlarmDstGap();
  testAlarmDstOverlapOnce();
  testSnoozeWinsUntilPassed();
  testUntrustedClockSkipsAlarmsNotTimers();
  testDueCollectsAllSameSecond();
  testDueIncludesExpiredSnooze();
  testSettleDismissFreesAndDisablesOnce();
  testSettleSnoozeTimerBecomesNewTimer();
  testClassifyBootMissedAfterLateWindow();
  testClassifyBootMissedAlarmMovesOn();
  testMissedCapDropsOldest();
  testGiveUpRecordsMissedAndDismisses();
  testClockSetForwardDoesNotFireAlarm();
  testEarliestSeconds();
  testStopwatchAcrossPause();
  testZoneCallsRestoreTz();
  std::printf("%s  clockcore: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
