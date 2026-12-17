// /.crosspoint/calendar.cfg: everything CALENDAR keeps round-trips, a damaged
// line costs that line only, and a full calendar still fits its budget.

#include <cstdio>
#include <cstring>
#include <memory>

#include "../../src/apps_local/calendar/CalendarCore.h"
#include "../../src/apps_local/calendar/CalendarStore.h"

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

constexpr int32_t kWed = 20438;  // 2025-12-17

std::unique_ptr<char[]> gBufA(new char[calstore::kMaxFileBytes]);
std::unique_ptr<char[]> gBufB(new char[calstore::kMaxFileBytes]);
State gA;
State gB;

void title(char* out, const char* text) {
  std::strncpy(out, text, kTitleMax - 1);
  out[kTitleMax - 1] = '\0';
}

void fillSample(State& s) {
  s = State{};
  Event e{};
  e.day = kWed;
  e.startMin = 15 * 60;
  e.endMin = 16 * 60;
  e.repeat = Repeat::Weekly;
  e.lead = Lead::Min15;
  e.beep = true;
  e.snoozeUntilUtc = 1765990000;
  title(e.title, "Dentist with Dr. Ruiz — room 4");
  const uint32_t eid = addEvent(s, e);
  exceptEvent(s, eid, kWed + 7, kWed);
  exceptEvent(s, eid, kWed + 21, kWed);

  Reminder r{};
  r.day = kWed - 3;
  r.timeMin = kNoTime;
  r.repeat = Repeat::Daily;
  r.beep = false;
  title(r.title, "take vitamins");
  const uint32_t rid = addReminder(s, r);
  markReminderDone(s, rid, kWed - 1);

  DailyTask t{};
  t.days = 0x3E;
  title(t.title, "make bed");
  const uint32_t tid = addDaily(s, t);
  tickDaily(s, tid, kWed);

  OneOff o{};
  o.day = kWed - 2;
  title(o.title, "clean backpack");
  const uint32_t oid = addOneOff(s, o);
  tickOneOff(s, oid, kWed);

  s.missed[0].kind = KindReminder;
  s.missed[0].id = rid;
  s.missed[0].atUtc = 1765900000;
  title(s.missed[0].title, "take vitamins");
  s.missedCount = 1;
  s.lastCheckUtc = 1765995555;
  s.weekStartsMonday = true;
  s.defaultLead = Lead::Hour1;
  s.defaultBeep = false;
}

size_t writeA(const State& s) { return calstore::write(s, gBufA.get(), calstore::kMaxFileBytes); }

bool roundTrips(const State& s) {
  const size_t n = writeA(s);
  if (n == 0 || !calstore::parse(gBufA.get(), n, gB)) return false;
  const size_t m = calstore::write(gB, gBufB.get(), calstore::kMaxFileBytes);
  return m == n && std::memcmp(gBufA.get(), gBufB.get(), n) == 0;
}

void testRoundTrip() {
  fillSample(gA);
  check(roundTrips(gA), "a sample calendar writes and reads back identically");
  const Event& e = gB.events[0];
  check(e.used && e.id == gA.events[0].id && e.startMin == 15 * 60 && e.repeat == Repeat::Weekly &&
            e.lead == Lead::Min15 && e.beep && e.exceptionCount == 2 && e.exceptions[1] == kWed + 21 &&
            e.snoozeUntilUtc == 1765990000,
        "an event's fields survive");
  check(std::strcmp(e.title, "Dentist with Dr. Ruiz — room 4") == 0, "a title with spaces and UTF-8 survives");
  check(gB.reminders[0].doneBefore == gA.reminders[0].doneBefore &&
            gB.reminders[0].doneAheadCount == gA.reminders[0].doneAheadCount,
        "a reminder's done state survives");
  check(dailyTicked(gB, gB.daily[0].id, kWed) && gB.paidDay == kWed && gB.paidCount == 1, "ticks and the ledger survive");
  check(gB.oneOffs[0].paid && gB.oneOffs[0].doneDay == kWed, "a one-off's state survives");
  check(gB.missedCount == 1 && gB.lastCheckUtc == 1765995555, "missed alerts and the window survive");
  check(gB.weekStartsMonday && gB.defaultLead == Lead::Hour1 && !gB.defaultBeep, "settings survive");
  check(gB.nextId == gA.nextId, "the next id survives, so no id is reused");
}

void testTornAndGarbled() {
  fillSample(gA);
  size_t n = writeA(gA);
  check(n > 2 && calstore::parse(gBufA.get(), n - 1, gB), "a torn file still loads");
  const char text[] =
      "CALENDAR 1\n"
      "E 5 20438 900 960 2 3 1 0 - Good event\n"
      "E 6 20438 nine 960 2 3 1 0 - Bad event\n"
      "D 7 127 make bed\n"
      "O 8 20437 -1 0 torn one-off";
  check(calstore::parse(text, sizeof(text) - 1, gB), "a file with a bad line loads");
  check(gB.events[0].used && gB.events[0].id == 5 && !gB.events[1].used, "the garbled event is dropped, the good one kept");
  check(gB.daily[0].used && std::strcmp(gB.daily[0].title, "make bed") == 0, "lines after it still load");
  check(!gB.oneOffs[0].used, "an unterminated last line is dropped");
  check(gB.nextId == 8, "the next id is past every id loaded (the torn one-off never loaded)");
}

void testHeaders() {
  const char bad[] = "CLOCK 1\nD 7 127 make bed\n";
  check(!calstore::parse(bad, sizeof(bad) - 1, gB) && !gB.daily[0].used, "a wrong header loads nothing");
  const char newer[] = "CALENDAR 2\nD 7 127 make bed\n";
  check(calstore::parse(newer, sizeof(newer) - 1, gB) && gB.daily[0].used, "a newer file is read");
  check(!calstore::writable(newer, sizeof(newer) - 1), "but never written");
  const char ours[] = "CALENDAR 1\n";
  check(calstore::writable(ours, sizeof(ours) - 1), "our own version is writable");
}

void fillFull(State& s) {
  s = State{};
  char t[kTitleMax];
  std::memset(t, 'x', kTitleMax - 1);
  t[kTitleMax - 1] = '\0';
  for (int i = 0; i < kMaxEvents; ++i) {
    Event e{};
    e.day = kWed + i;
    e.startMin = 1439;
    e.endMin = 1439;
    e.repeat = Repeat::Monthly;
    e.lead = Lead::Day1;
    e.beep = true;
    e.snoozeUntilUtc = 4102444799;
    std::memcpy(e.title, t, kTitleMax);
    const uint32_t id = addEvent(s, e);
    for (int x = 0; x < kMaxExceptions; ++x) exceptEvent(s, id, kWed + 1000 + x, kWed);
  }
  for (int i = 0; i < kMaxReminders; ++i) {
    Reminder r{};
    r.day = kWed - 400;
    r.timeMin = 1439;
    r.repeat = Repeat::Daily;
    r.beep = true;
    r.snoozeUntilUtc = 4102444799;
    std::memcpy(r.title, t, kTitleMax);
    const uint32_t id = addReminder(s, r);
    for (int x = 0; x < kMaxDoneAhead; ++x) markReminderDone(s, id, kWed - 300 + 2 * x);
  }
  for (int i = 0; i < kMaxDaily; ++i) {
    DailyTask d{};
    std::memcpy(d.title, t, kTitleMax);
    addDaily(s, d);
  }
  for (int i = 0; i < kMaxOneOff; ++i) {
    OneOff o{};
    o.day = kWed;
    std::memcpy(o.title, t, kTitleMax);
    addOneOff(s, o);
  }
  for (int day = 0; day < kHistoryDays; ++day) {
    for (const DailyTask& d : s.daily) tickDaily(s, d.id, kWed + day);
  }
  for (int i = 0; i < kMaxMissed; ++i) {
    s.missed[i].kind = KindEvent;
    s.missed[i].id = s.events[i].id;
    s.missed[i].atUtc = 4102444799;
    std::memcpy(s.missed[i].title, t, kTitleMax);
  }
  s.missedCount = kMaxMissed;
  s.lastCheckUtc = 4102444799;
}

void testFullCalendarFits() {
  fillFull(gA);
  check(writeA(gA) > 0, "a calendar at every cap fits kMaxFileBytes");
  check(roundTrips(gA), "and reads back identically");
}

void testOverCapDropped() {
  fillFull(gA);
  size_t n = writeA(gA);
  const char extra[] = "E 99999 20438 900 960 0 1 1 0 - one too many\n";
  std::memcpy(gBufA.get() + n, extra, sizeof(extra) - 1);
  n += sizeof(extra) - 1;
  check(calstore::parse(gBufA.get(), n, gB), "a file with one event past the cap loads");
  bool found = false;
  for (const Event& e : gB.events) found = found || e.id == 99999;
  check(!found, "the event past the cap is dropped");
}

}  // namespace

int main() {
  testRoundTrip();
  testTornAndGarbled();
  testHeaders();
  testFullCalendarFits();
  testOverCapDropped();
  std::printf("%s  calendar store: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
