// /.crosspoint/clock.cfg: what a full state writes and reads back, and what a
// torn, hand-edited or foreign file does. The format fails open: the worst a
// bad file can do is forget things, never crash or ring a garbage alarm.

#include <cstdio>
#include <cstring>

#include "../../src/apps_local/clock/ClockCore.h"
#include "../../src/apps_local/clock/ClockStore.h"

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

bool sameState(const clockcore::State& a, const clockcore::State& b) {
  for (int i = 0; i < clockcore::kMaxTimers; ++i) {
    const auto& x = a.timers[i];
    const auto& y = b.timers[i];
    if (x.used != y.used) return false;
    if (x.used && (x.endUtc != y.endUtc || x.durationSec != y.durationSec || std::strcmp(x.label, y.label) != 0))
      return false;
  }
  for (int i = 0; i < clockcore::kMaxAlarms; ++i) {
    const auto& x = a.alarms[i];
    const auto& y = b.alarms[i];
    if (x.used != y.used) return false;
    if (x.used && (x.hour != y.hour || x.minute != y.minute || x.days != y.days || x.enabled != y.enabled ||
                   x.snoozeUntilUtc != y.snoozeUntilUtc || std::strcmp(x.label, y.label) != 0))
      return false;
  }
  const auto& w = a.stopwatch;
  const auto& v = b.stopwatch;
  if (w.startMs != v.startMs || w.accumMs != v.accumMs || w.running != v.running || w.lapCount != v.lapCount)
    return false;
  for (int i = 0; i < w.lapCount; ++i)
    if (w.laps[i] != v.laps[i]) return false;
  if (a.zoneCount != b.zoneCount) return false;
  for (int i = 0; i < a.zoneCount; ++i)
    if (std::strcmp(a.zones[i], b.zones[i]) != 0) return false;
  if (a.missedCount != b.missedCount) return false;
  for (int i = 0; i < a.missedCount; ++i) {
    if (a.missed[i].kind != b.missed[i].kind || a.missed[i].atUtc != b.missed[i].atUtc ||
        std::strcmp(a.missed[i].label, b.missed[i].label) != 0)
      return false;
  }
  return a.lastDurationSec == b.lastDurationSec && a.lastCheckUtc == b.lastCheckUtc;
}

clockcore::State fullState() {
  clockcore::State s{};
  for (int i = 0; i < clockcore::kMaxTimers; ++i) {
    s.timers[i].used = true;
    s.timers[i].endUtc = 1796000000 + i * 61;
    s.timers[i].durationSec = 300 + i;
    std::snprintf(s.timers[i].label, sizeof(s.timers[i].label), "TIMER %d", i);
  }
  for (int i = 0; i < clockcore::kMaxAlarms; ++i) {
    auto& a = s.alarms[i];
    a.used = true;
    a.hour = static_cast<uint8_t>(i * 3);
    a.minute = static_cast<uint8_t>(i * 7);
    a.days = static_cast<uint8_t>(0x7F >> i);
    a.enabled = (i % 2) == 0;
    a.snoozeUntilUtc = i == 3 ? 1796001234 : 0;
    std::snprintf(a.label, sizeof(a.label), i == 5 ? "" : "WAKE UP %d", i);
  }
  s.stopwatch.running = true;
  s.stopwatch.startMs = 1796000000123LL;
  s.stopwatch.accumMs = 4567;
  s.stopwatch.lapCount = clockcore::kMaxLaps;
  for (int i = 0; i < clockcore::kMaxLaps; ++i) s.stopwatch.laps[i] = 1000LL * (i + 1);
  const char* zones[] = {"Tokyo", "London", "Los Angeles", "Sao Paulo"};
  for (int i = 0; i < clockcore::kMaxZones; ++i) std::strcpy(s.zones[i], zones[i]);
  s.zoneCount = clockcore::kMaxZones;
  s.lastDurationSec = 1200;
  for (int i = 0; i < clockcore::kMaxMissed; ++i) {
    s.missed[i].kind = static_cast<uint8_t>(i % 2);
    s.missed[i].atUtc = 1795000000 + i;
    std::snprintf(s.missed[i].label, sizeof(s.missed[i].label), "MISSED %d", i);
  }
  s.missedCount = clockcore::kMaxMissed;
  s.lastCheckUtc = 1796000001;
  return s;
}

int countUsedAlarms(const clockcore::State& s) {
  int n = 0;
  for (const auto& a : s.alarms) n += a.used ? 1 : 0;
  return n;
}

void testRoundtripFullState() {
  static char buf[clockstore::kMaxFileBytes];
  const clockcore::State s = fullState();
  const size_t n = clockstore::write(s, buf, sizeof(buf));
  check(n > 0, "a full state fits the file budget");
  clockcore::State back{};
  check(clockstore::parse(buf, n, back), "and parses");
  check(sameState(s, back), "and comes back equal");
}

void testMissingHeaderIsEmpty() {
  const char text[] = "A 7 0 127 1 0 WAKE\n";
  clockcore::State s{};
  check(!clockstore::parse(text, sizeof(text) - 1, s), "no header: refused");
  check(countUsedAlarms(s) == 0, "and nothing loaded");
  check(!clockstore::parse("", 0, s), "an empty file: refused");
  check(!clockstore::parse("CLOCK 2\n", 8, s), "a later format: refused, not misread");
}

void testTornLastLineKeepsTheRest() {
  const char text[] = "CLOCK 1\nA 7 0 127 1 0 WAKE\nA 8 30 62 1 0 GYM\nA 9 1";
  clockcore::State s{};
  check(clockstore::parse(text, sizeof(text) - 1, s), "a torn file still parses");
  check(countUsedAlarms(s) == 2, "every whole line is kept, the torn one dropped");
  check(std::strcmp(s.alarms[1].label, "GYM") == 0, "in order");
}

void testJunkLinesSkipped() {
  const char text[] =
      "CLOCK 1\r\n"
      "A 25 0 127 1 0 BAD HOUR\r\n"
      "A 7 60 127 1 0 BAD MINUTE\r\n"
      "A 7 0 200 1 0 BAD DAYS\r\n"
      "A seven 0 127 1 0 NOT A NUMBER\r\n"
      "Q 1 2 3\r\n"
      "\r\n"
      "T -5 300 NEGATIVE END\r\n"
      "M 9 100 BAD KIND\r\n"
      "A 7 0 127 1 0 GOOD\r\n";
  clockcore::State s{};
  check(clockstore::parse(text, sizeof(text) - 1, s), "a file with junk parses");
  check(countUsedAlarms(s) == 1 && std::strcmp(s.alarms[0].label, "GOOD") == 0, "only the good alarm loads");
  check(!s.timers[0].used, "a negative timer end is dropped");
  check(s.missedCount == 0, "an unknown missed kind is dropped");
}

void testOverCapRecordsDropped() {
  char text[1024];
  size_t len = static_cast<size_t>(std::snprintf(text, sizeof(text), "CLOCK 1\n"));
  for (int i = 0; i < clockcore::kMaxAlarms + 1; ++i) {
    len += static_cast<size_t>(std::snprintf(text + len, sizeof(text) - len, "A %d 0 127 1 0 A%d\n", i, i));
  }
  clockcore::State s{};
  check(clockstore::parse(text, len, s), "an over-full file parses");
  check(countUsedAlarms(s) == clockcore::kMaxAlarms, "it keeps the first kMaxAlarms");
}

void testLabelWithSpacesSurvives() {
  clockcore::State s{};
  s.alarms[0].used = true;
  s.alarms[0].enabled = true;
  s.alarms[0].hour = 6;
  std::strcpy(s.alarms[0].label, "TAKE  THE BINS OUT");
  char buf[256];
  const size_t n = clockstore::write(s, buf, sizeof(buf));
  clockcore::State back{};
  check(clockstore::parse(buf, n, back) && std::strcmp(back.alarms[0].label, "TAKE  THE BINS OUT") == 0,
        "a label with spaces, doubled ones too, survives");
}

void testOverlongLabelTruncated() {
  const char text[] = "CLOCK 1\nA 7 0 127 1 0 THIS LABEL IS FAR LONGER THAN TWENTY THREE BYTES\n";
  clockcore::State s{};
  check(clockstore::parse(text, sizeof(text) - 1, s), "an overlong label parses");
  check(std::strlen(s.alarms[0].label) == clockcore::kLabelMax - 1, "truncated to fit");
}

void testWriteTooSmallReturnsZero() {
  char buf[16];
  const clockcore::State s = fullState();
  check(clockstore::write(s, buf, sizeof(buf)) == 0, "a buffer too small writes nothing");
}

}  // namespace

int main() {
  testRoundtripFullState();
  testMissingHeaderIsEmpty();
  testTornLastLineKeepsTheRest();
  testJunkLinesSkipped();
  testOverCapRecordsDropped();
  testLabelWithSpacesSurvives();
  testOverlongLabelTruncated();
  testWriteTooSmallReturnsZero();
  std::printf("%s  clockstore: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
