#include "ClockStore.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace clockstore {
namespace {

constexpr char kHeader[] = "CLOCK 1";

// A cursor over one line (no newline, no CR).
struct Line {
  const char* p;
  const char* end;

  // Reads " <integer>" (or "<integer>" at the start) into `out`.
  bool number(int64_t& out) {
    if (p < end && *p == ' ') ++p;
    if (p >= end || *p == ' ') return false;
    char tmp[24];
    size_t n = 0;
    while (p < end && *p != ' ' && n < sizeof(tmp) - 1) tmp[n++] = *p++;
    if (p < end && *p != ' ') return false;  // longer than any number we write
    tmp[n] = '\0';
    char* stop = nullptr;
    out = std::strtoll(tmp, &stop, 10);
    return stop == tmp + n;
  }

  bool number(int64_t& out, int64_t lo, int64_t hi) { return number(out) && out >= lo && out <= hi; }

  // The rest of the line after one separating space, truncated to fit.
  void label(char* out, size_t cap) {
    if (p < end && *p == ' ') ++p;
    size_t n = static_cast<size_t>(end - p);
    if (n > cap - 1) n = cap - 1;
    std::memcpy(out, p, n);
    out[n] = '\0';
    p = end;
  }

  bool done() const { return p >= end; }
};

template <typename T, int N>
T* freeSlot(T (&slots)[N]) {
  for (T& s : slots)
    if (!s.used) return &s;
  return nullptr;
}

void parseLine(Line l, clockcore::State& s) {
  if (l.done()) return;
  const char tag = *l.p++;
  if (l.p < l.end && *l.p != ' ') return;  // tags are one letter
  int64_t a = 0, b = 0, c = 0, d = 0, e = 0;
  switch (tag) {
    case 'T': {
      clockcore::Timer t{};
      if (!l.number(a, 1, INT64_MAX) || !l.number(b, 0, UINT32_MAX)) return;
      l.label(t.label, sizeof(t.label));
      clockcore::Timer* slot = freeSlot(s.timers);
      if (!slot) return;
      t.endUtc = a;
      t.durationSec = static_cast<uint32_t>(b);
      t.used = true;
      *slot = t;
      return;
    }
    case 'A': {
      clockcore::Alarm al{};
      if (!l.number(a, 0, 23) || !l.number(b, 0, 59) || !l.number(c, 0, 0x7F) || !l.number(d, 0, 1) ||
          !l.number(e, 0, INT64_MAX))
        return;
      l.label(al.label, sizeof(al.label));
      clockcore::Alarm* slot = freeSlot(s.alarms);
      if (!slot) return;
      al.hour = static_cast<uint8_t>(a);
      al.minute = static_cast<uint8_t>(b);
      al.days = static_cast<uint8_t>(c);
      al.enabled = d == 1;
      al.snoozeUntilUtc = e;
      al.used = true;
      *slot = al;
      return;
    }
    case 'W': {
      clockcore::Stopwatch w{};
      if (!l.number(a, 0, INT64_MAX) || !l.number(b, 0, INT64_MAX) || !l.number(c, 0, 1)) return;
      w.startMs = a;
      w.accumMs = b;
      w.running = c == 1;
      while (!l.done() && w.lapCount < clockcore::kMaxLaps) {
        if (!l.number(d, 0, INT64_MAX)) return;
        w.laps[w.lapCount++] = d;
      }
      s.stopwatch = w;
      return;
    }
    case 'Z': {
      if (s.zoneCount >= clockcore::kMaxZones) return;
      char name[clockcore::kZoneNameMax];
      l.label(name, sizeof(name));
      if (name[0] == '\0') return;
      std::memcpy(s.zones[s.zoneCount++], name, sizeof(name));
      return;
    }
    case 'M': {
      if (s.missedCount >= clockcore::kMaxMissed) return;
      clockcore::Missed m{};
      if (!l.number(a, 0, 1) || !l.number(b, 1, INT64_MAX)) return;
      l.label(m.label, sizeof(m.label));
      m.kind = static_cast<uint8_t>(a);
      m.atUtc = b;
      s.missed[s.missedCount++] = m;
      return;
    }
    case 'L':
      if (l.number(a, 0, UINT32_MAX) && l.done()) s.lastDurationSec = static_cast<uint32_t>(a);
      return;
    case 'C':
      if (l.number(a, 0, INT64_MAX) && l.done()) s.lastCheckUtc = a;
      return;
    default:
      return;
  }
}

// snprintf onto the end of a buffer, remembering whether anything overflowed.
struct Out {
  char* buf;
  size_t cap;
  size_t len = 0;
  bool overflow = false;

  template <typename... Args>
  void put(const char* fmt, Args... args) {
    if (overflow) return;
    const int n = std::snprintf(buf + len, cap - len, fmt, args...);
    if (n < 0 || static_cast<size_t>(n) >= cap - len) {
      overflow = true;
      return;
    }
    len += static_cast<size_t>(n);
  }
};

}  // namespace

bool parse(const char* text, const size_t len, clockcore::State& out) {
  out = clockcore::State{};
  const char* p = text;
  const char* const end = text + len;
  bool first = true;
  while (p < end) {
    const char* nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    if (!nl) break;  // a line with no newline is a torn write
    const char* lineEnd = nl;
    if (lineEnd > p && lineEnd[-1] == '\r') --lineEnd;
    if (first) {
      const size_t n = static_cast<size_t>(lineEnd - p);
      if (n != sizeof(kHeader) - 1 || std::memcmp(p, kHeader, n) != 0) return false;
      first = false;
    } else {
      parseLine(Line{p, lineEnd}, out);
    }
    p = nl + 1;
  }
  return !first;
}

size_t write(const clockcore::State& s, char* buf, const size_t cap) {
  if (cap == 0) return 0;
  Out o{buf, cap};
  o.put("%s\n", kHeader);
  for (const auto& t : s.timers) {
    if (t.used) o.put("T %" PRId64 " %" PRIu32 " %s\n", t.endUtc, t.durationSec, t.label);
  }
  o.put("L %" PRIu32 "\n", s.lastDurationSec);
  for (const auto& a : s.alarms) {
    if (a.used) {
      o.put("A %u %u %u %u %" PRId64 " %s\n", a.hour, a.minute, a.days, a.enabled ? 1u : 0u, a.snoozeUntilUtc, a.label);
    }
  }
  const auto& w = s.stopwatch;
  o.put("W %" PRId64 " %" PRId64 " %u", w.startMs, w.accumMs, w.running ? 1u : 0u);
  for (int i = 0; i < w.lapCount && i < clockcore::kMaxLaps; ++i) o.put(" %" PRId64, w.laps[i]);
  o.put("%s", "\n");
  for (int i = 0; i < s.zoneCount && i < clockcore::kMaxZones; ++i) o.put("Z %s\n", s.zones[i]);
  for (int i = 0; i < s.missedCount && i < clockcore::kMaxMissed; ++i) {
    o.put("M %u %" PRId64 " %s\n", s.missed[i].kind, s.missed[i].atUtc, s.missed[i].label);
  }
  o.put("C %" PRId64 "\n", s.lastCheckUtc);
  return o.overflow ? 0 : o.len;
}

}  // namespace clockstore
