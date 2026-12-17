#include "CalendarStore.h"

#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace calstore {
namespace {

using namespace calcore;

constexpr char kHeader[] = "CALENDAR ";
constexpr int kVersion = 1;
constexpr int64_t kMaxDay = 200000;  // far past 2099
constexpr int64_t kMinDay = -1;

// A cursor over one line (no newline).
struct Line {
  const char* p;
  const char* end;

  bool token(char* tmp, const size_t cap, size_t& n) {
    if (p < end && *p == ' ') ++p;
    if (p >= end || *p == ' ') return false;
    n = 0;
    while (p < end && *p != ' ' && n < cap - 1) tmp[n++] = *p++;
    if (p < end && *p != ' ') return false;  // longer than anything we write
    tmp[n] = '\0';
    return true;
  }

  bool number(int64_t& out, const int64_t lo, const int64_t hi) {
    char tmp[24];
    size_t n = 0;
    if (!token(tmp, sizeof(tmp), n)) return false;
    char* stop = nullptr;
    out = std::strtoll(tmp, &stop, 10);
    return stop == tmp + n && out >= lo && out <= hi;
  }

  // "-" or "a,b,c"; each in [lo, hi]. Pairs ("id:hash") when `second` is set.
  template <typename Fn>
  bool list(const int64_t lo, const int64_t hi, const int max, Fn each, const bool pairs = false) {
    // The longest list is the ledger: kMaxPaid pairs of up to 10 digits each.
    static char tmp[kMaxPaid * 22 + 16];
    size_t n = 0;
    if (!token(tmp, sizeof(tmp), n)) return false;
    if (n == 1 && tmp[0] == '-') return true;
    int count = 0;
    char* q = tmp;
    while (*q != '\0') {
      if (count == max) return false;
      char* stop = nullptr;
      const int64_t a = std::strtoll(q, &stop, 10);
      if (stop == q || a < lo || a > hi) return false;
      int64_t b = 0;
      if (pairs) {
        if (*stop != ':') return false;
        q = stop + 1;
        b = std::strtoll(q, &stop, 10);
        if (stop == q || b < 0 || b > UINT32_MAX) return false;
      }
      if (*stop != ',' && *stop != '\0') return false;
      each(a, b);
      ++count;
      q = *stop == ',' ? stop + 1 : stop;
    }
    return true;
  }

  void title(char* out) {
    if (p < end && *p == ' ') ++p;
    size_t n = static_cast<size_t>(end - p);
    if (n > kTitleMax - 1) n = kTitleMax - 1;
    std::memcpy(out, p, n);
    out[n] = '\0';
    p = end;
  }

  bool done() const { return p >= end; }
};

template <typename T, int N>
T* freeSlot(T (&slots)[N]) {
  for (T& s : slots) {
    if (!s.used) return &s;
  }
  return nullptr;
}

template <typename T, int N>
bool idTaken(const T (&slots)[N], const uint32_t id) {
  for (const T& s : slots) {
    if (s.used && s.id == id) return true;
  }
  return false;
}

bool idTaken(const State& s, const uint32_t id) {
  return idTaken(s.events, id) || idTaken(s.reminders, id) || idTaken(s.daily, id) || idTaken(s.oneOffs, id);
}

void parseLine(Line l, State& s, uint32_t& maxId) {
  if (l.done()) return;
  const char tag = *l.p++;
  if (l.p < l.end && *l.p != ' ') return;  // tags are one letter
  int64_t id = 0, a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0;
  switch (tag) {
    case 'E': {
      Event ev{};
      if (!l.number(id, 1, UINT32_MAX) || !l.number(a, 0, kMaxDay) || !l.number(b, -1, 1439) ||
          !l.number(c, -1, 1439) || !l.number(d, 0, kRepeatCount - 1) || !l.number(e, 0, kLeadCount - 1) ||
          !l.number(f, 0, 1) || !l.number(g, 0, INT64_MAX) ||
          !l.list(0, kMaxDay, kMaxExceptions,
                  [&](int64_t x, int64_t) { ev.exceptions[ev.exceptionCount++] = static_cast<int32_t>(x); })) {
        return;
      }
      l.title(ev.title);
      Event* slot = freeSlot(s.events);
      if (slot == nullptr || idTaken(s, static_cast<uint32_t>(id))) return;
      ev.id = static_cast<uint32_t>(id);
      ev.day = static_cast<int32_t>(a);
      ev.startMin = static_cast<int16_t>(b);
      ev.endMin = static_cast<int16_t>(c);
      ev.repeat = static_cast<Repeat>(d);
      ev.lead = static_cast<Lead>(e);
      ev.beep = f == 1;
      ev.snoozeUntilUtc = g;
      ev.used = true;
      *slot = ev;
      break;
    }
    case 'R': {
      Reminder r{};
      if (!l.number(id, 1, UINT32_MAX) || !l.number(a, 0, kMaxDay) || !l.number(b, -1, 1439) ||
          !l.number(c, 0, kRepeatCount - 1) || !l.number(d, 0, 1) || !l.number(e, 0, kMaxDay + 1) ||
          !l.list(0, kMaxDay, kMaxDoneAhead,
                  [&](int64_t x, int64_t) { r.doneAhead[r.doneAheadCount++] = static_cast<int32_t>(x); }) ||
          !l.number(f, 0, INT64_MAX)) {
        return;
      }
      l.title(r.title);
      Reminder* slot = freeSlot(s.reminders);
      if (slot == nullptr || idTaken(s, static_cast<uint32_t>(id))) return;
      r.id = static_cast<uint32_t>(id);
      r.day = static_cast<int32_t>(a);
      r.timeMin = static_cast<int16_t>(b);
      r.repeat = static_cast<Repeat>(c);
      r.beep = d == 1;
      r.doneBefore = static_cast<int32_t>(e);
      r.snoozeUntilUtc = f;
      r.used = true;
      *slot = r;
      break;
    }
    case 'D': {
      DailyTask t{};
      if (!l.number(id, 1, UINT32_MAX) || !l.number(a, 0, 0x7F)) return;
      l.title(t.title);
      DailyTask* slot = freeSlot(s.daily);
      if (slot == nullptr || idTaken(s, static_cast<uint32_t>(id))) return;
      t.id = static_cast<uint32_t>(id);
      t.days = static_cast<uint8_t>(a);
      t.used = true;
      *slot = t;
      break;
    }
    case 'O': {
      OneOff o{};
      if (!l.number(id, 1, UINT32_MAX) || !l.number(a, 0, kMaxDay) || !l.number(b, kMinDay, kMaxDay) ||
          !l.number(c, 0, 1)) {
        return;
      }
      l.title(o.title);
      OneOff* slot = freeSlot(s.oneOffs);
      if (slot == nullptr || idTaken(s, static_cast<uint32_t>(id))) return;
      o.id = static_cast<uint32_t>(id);
      o.day = static_cast<int32_t>(a);
      o.doneDay = static_cast<int32_t>(b);
      o.paid = c == 1;
      o.used = true;
      *slot = o;
      break;
    }
    case 'H': {
      DayTicks h{};
      if (!l.number(a, 0, kMaxDay) ||
          !l.list(1, UINT32_MAX, kMaxDaily, [&](int64_t x, int64_t) { h.ids[h.count++] = static_cast<uint32_t>(x); }) ||
          !l.done()) {
        return;
      }
      h.day = static_cast<int32_t>(a);
      for (DayTicks& slot : s.history) {
        if (slot.day == h.day) return;  // one line a day
      }
      for (DayTicks& slot : s.history) {
        if (slot.day < 0) {
          slot = h;
          return;
        }
      }
      return;
    }
    case 'P': {
      // Straight into the state: paidCount is what counts, and it is set only
      // once the whole line has read.
      uint8_t count = 0;
      if (!l.number(a, kMinDay, kMaxDay) ||
          !l.list(
              1, UINT32_MAX, kMaxPaid,
              [&](int64_t x, int64_t y) { s.paid[count++] = Paid{static_cast<uint32_t>(x), static_cast<uint32_t>(y)}; },
              /*pairs=*/true) ||
          !l.done()) {
        return;
      }
      s.paidDay = static_cast<int32_t>(a);
      s.paidCount = count;
      return;
    }
    case 'B':
      if (l.number(a, kMinDay, kMaxDay) && l.done()) s.bonusDay = static_cast<int32_t>(a);
      return;
    case 'M': {
      if (s.missedCount >= kMaxMissed) return;
      Missed m{};
      if (!l.number(a, 0, 1) || !l.number(id, 0, UINT32_MAX) || !l.number(b, 1, INT64_MAX)) return;
      l.title(m.title);
      m.kind = static_cast<uint8_t>(a);
      m.id = static_cast<uint32_t>(id);
      m.atUtc = b;
      s.missed[s.missedCount++] = m;
      return;
    }
    case 'C':
      if (l.number(a, 0, INT64_MAX) && l.done()) s.lastCheckUtc = a;
      return;
    case 'N':
      if (l.number(a, 1, UINT32_MAX) && l.done()) s.nextId = static_cast<uint32_t>(a);
      return;
    case 'S':
      if (l.number(a, 0, 1) && l.number(b, 0, kLeadCount - 1) && l.number(c, 0, 1) && l.done()) {
        s.weekStartsMonday = a == 1;
        s.defaultLead = static_cast<Lead>(b);
        s.defaultBeep = c == 1;
      }
      return;
    default:
      return;
  }
  if (static_cast<uint32_t>(id) > maxId) maxId = static_cast<uint32_t>(id);
}

// snprintf onto the end of a buffer, remembering whether anything overflowed.
struct Out {
  char* buf;
  size_t cap;
  size_t used = 0;
  bool ok = true;

  void put(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    if (!ok) return;
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(buf + used, cap - used, fmt, args);
    va_end(args);
    if (n < 0 || static_cast<size_t>(n) >= cap - used) {
      ok = false;
      return;
    }
    used += static_cast<size_t>(n);
  }

  // A title runs to the end of its line, so a newline inside one would
  // split the record: it is written as a space.
  void title(const char* t) {
    char clean[kTitleMax];
    size_t n = 0;
    for (; t[n] != '\0' && n < kTitleMax - 1; ++n) clean[n] = (t[n] == '\n' || t[n] == '\r') ? ' ' : t[n];
    clean[n] = '\0';
    put(" %s\n", clean);
  }

  template <typename T>
  void list(const T* items, const int count) {
    if (count == 0) {
      put(" -");
      return;
    }
    for (int i = 0; i < count; ++i) put(i == 0 ? " %" PRId64 : ",%" PRId64, static_cast<int64_t>(items[i]));
  }
};

}  // namespace

bool parse(const char* text, const size_t len, State& out) {
  calcore::reset(out);
  const char* end = text + len;
  const char* nl = static_cast<const char*>(std::memchr(text, '\n', len));
  const size_t headerLen = sizeof(kHeader) - 1;
  if (nl == nullptr || static_cast<size_t>(nl - text) <= headerLen || std::memcmp(text, kHeader, headerLen) != 0) {
    return false;
  }
  uint32_t maxId = 0;
  for (const char* p = nl + 1; p < end;) {
    nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    if (nl == nullptr) break;  // torn
    parseLine(Line{p, nl}, out, maxId);
    p = nl + 1;
  }
  if (out.nextId <= maxId) out.nextId = maxId + 1;
  return true;
}

size_t write(const State& s, char* buf, const size_t cap) {
  Out o{buf, cap};
  o.put("CALENDAR %d\n", kVersion);
  o.put("S %d %d %d\n", s.weekStartsMonday ? 1 : 0, static_cast<int>(s.defaultLead), s.defaultBeep ? 1 : 0);
  o.put("N %" PRIu32 "\n", s.nextId);
  o.put("C %" PRId64 "\n", s.lastCheckUtc);
  for (const Event& e : s.events) {
    if (!e.used) continue;
    o.put("E %" PRIu32 " %" PRId32 " %d %d %d %d %d %" PRId64, e.id, e.day, e.startMin, e.endMin,
          static_cast<int>(e.repeat), static_cast<int>(e.lead), e.beep ? 1 : 0, e.snoozeUntilUtc);
    o.list(e.exceptions, e.exceptionCount);
    o.title(e.title);
  }
  for (const Reminder& r : s.reminders) {
    if (!r.used) continue;
    o.put("R %" PRIu32 " %" PRId32 " %d %d %d %" PRId32, r.id, r.day, r.timeMin, static_cast<int>(r.repeat),
          r.beep ? 1 : 0, r.doneBefore);
    o.list(r.doneAhead, r.doneAheadCount);
    o.put(" %" PRId64, r.snoozeUntilUtc);
    o.title(r.title);
  }
  for (const DailyTask& t : s.daily) {
    if (!t.used) continue;
    o.put("D %" PRIu32 " %d", t.id, t.days);
    o.title(t.title);
  }
  for (const OneOff& x : s.oneOffs) {
    if (!x.used) continue;
    o.put("O %" PRIu32 " %" PRId32 " %" PRId32 " %d", x.id, x.day, x.doneDay, x.paid ? 1 : 0);
    o.title(x.title);
  }
  for (const DayTicks& h : s.history) {
    if (h.day < 0) continue;
    o.put("H %" PRId32, h.day);
    o.list(h.ids, h.count);
    o.put("\n");
  }
  o.put("P %" PRId32, s.paidDay);
  if (s.paidCount == 0) o.put(" -");
  for (uint8_t i = 0; i < s.paidCount; ++i) {
    o.put(i == 0 ? " %" PRIu32 ":%" PRIu32 : ",%" PRIu32 ":%" PRIu32, s.paid[i].id, s.paid[i].titleHash);
  }
  o.put("\n");
  o.put("B %" PRId32 "\n", s.bonusDay);
  for (uint8_t i = 0; i < s.missedCount; ++i) {
    const Missed& m = s.missed[i];
    o.put("M %d %" PRIu32 " %" PRId64, m.kind, m.id, m.atUtc);
    o.title(m.title);
  }
  return o.ok ? o.used : 0;
}

bool writable(const char* text, const size_t len) {
  const size_t headerLen = sizeof(kHeader) - 1;
  if (len <= headerLen || std::memcmp(text, kHeader, headerLen) != 0) return true;  // not ours: replaced
  return std::atoi(text + headerLen) <= kVersion;
}

}  // namespace calstore
