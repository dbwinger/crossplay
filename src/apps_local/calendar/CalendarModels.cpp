#include "CalendarModels.h"

#include <cstdio>
#include <cstring>

namespace calui {
namespace {

constexpr const char* kWeekdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

struct Filler {
  DayRows& out;

  bool full() const { return out.count >= kMaxDayRows; }

  uint8_t add(const RowKind kind, const char* title, const uint32_t id, const int32_t day) {
    const uint8_t i = out.count++;
    out.rows[i] = Row{};
    out.rows[i].kind = kind;
    out.rows[i].title = title;
    out.refs[i] = RowRef{kind, id, day};
    out.text[i][0] = '\0';
    return i;
  }

  void section(const char* title) {
    if (!full()) add(RowKind::Section, title, 0, 0);
  }
};

}  // namespace

void formatMinute(const int minute, const bool twelveHour, char* out, const int size) {
  const int h = minute / 60;
  const int m = minute % 60;
  if (twelveHour) {
    std::snprintf(out, static_cast<size_t>(size), "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, m, h < 12 ? "AM" : "PM");
  } else {
    std::snprintf(out, static_cast<size_t>(size), "%02d:%02d", h, m);
  }
}

void formatShortDay(const int32_t day, char* out, const int size) {
  int year = 0;
  int month = 0;
  int dayOfMonth = 0;
  calcore::civilOf(day, year, month, dayOfMonth);
  std::snprintf(out, static_cast<size_t>(size), "%s %d", kWeekdays[calcore::weekday(day)], dayOfMonth);
}

void fillDay(const calcore::State& s, const int32_t day, const int32_t today, const bool trusted, const bool twelveHour,
             DayRows& out) {
  out.count = 0;
  out.dailyDue = 0;
  out.dailyTicked = 0;
  out.oneOffsDone = 0;
  Filler f{out};
  const bool live = trusted && day == today;

  if (day == today) {
    calcore::Overdue* overdue = out.scratch.overdue;
    uint8_t total = 0;
    const uint8_t n = calcore::overdueByReminder(s, today, overdue, kMaxOverdueRows, total);
    if (n > 0) {
      const uint8_t heading = out.count;
      f.section("OVERDUE");
      if (total > n) {
        std::snprintf(out.text[heading], sizeof(out.text[heading]), "%u OF %u", n, total);
        out.rows[heading].time = out.text[heading];
      }
    }
    for (uint8_t k = 0; k < n && !f.full(); ++k) {
      const calcore::Reminder* r = calcore::findReminder(s, overdue[k].id);
      if (r == nullptr) continue;
      const uint8_t i = f.add(RowKind::Overdue, r->title, r->id, overdue[k].oldest);
      formatShortDay(overdue[k].oldest, out.text[i], sizeof(out.text[i]));
      if (overdue[k].count > 1) {
        const size_t used = std::strlen(out.text[i]);
        std::snprintf(out.text[i] + used, sizeof(out.text[i]) - used, " +%u", overdue[k].count - 1u);
      }
      out.rows[i].time = out.text[i];
      out.rows[i].tickable = trusted;
    }
  }

  uint8_t taskSection = 0;
  bool anyTask = false;
  for (const calcore::DailyTask& t : s.daily) {
    if (!t.used || !calcore::dailyOn(t, day)) continue;
    if (!anyTask) {
      if (f.full()) break;
      taskSection = out.count;
      f.section("TASKS");
      anyTask = true;
    }
    ++out.dailyDue;
    const bool ticked = calcore::dailyTicked(s, t.id, day);
    if (ticked) ++out.dailyTicked;
    if (f.full()) continue;
    const uint8_t i = f.add(RowKind::Daily, t.title, t.id, day);
    out.rows[i].ticked = ticked;
    out.rows[i].tickable = live;
  }
  uint32_t* oneOffs = out.scratch.oneOffs;
  const uint8_t oneOffCount = calcore::oneOffsOn(s, day, today, oneOffs, calcore::kMaxOneOff);
  for (uint8_t k = 0; k < oneOffCount && !f.full(); ++k) {
    const calcore::OneOff* o = calcore::findOneOff(s, oneOffs[k]);
    if (o == nullptr) continue;
    if (!anyTask) {
      taskSection = out.count;
      f.section("TASKS");
      anyTask = true;
      if (f.full()) break;
    }
    const uint8_t i = f.add(RowKind::OneOff, o->title, o->id, day);
    out.rows[i].ticked = o->doneDay == day;
    out.rows[i].tickable = live;
    if (out.rows[i].ticked) ++out.oneOffsDone;
  }
  if (anyTask && out.dailyDue > 0) {
    std::snprintf(out.text[taskSection], sizeof(out.text[taskSection]), "%u/%u", out.dailyTicked, out.dailyDue);
    out.rows[taskSection].time = out.text[taskSection];
  }

  // All-day events, then untimed reminders, then the rest by minute.
  uint16_t* slots = out.scratch.slots;
  int16_t* keys = out.scratch.keys;
  int slotCount = 0;
  for (int k = 0; k < calcore::kMaxEvents; ++k) {
    const calcore::Event& e = s.events[k];
    if (!e.used || !calcore::eventOn(e, day)) continue;
    keys[slotCount] = static_cast<int16_t>(e.startMin == calcore::kNoTime ? -2 : e.startMin);
    slots[slotCount++] = static_cast<uint16_t>(k);
  }
  for (int k = 0; k < calcore::kMaxReminders; ++k) {
    const calcore::Reminder& r = s.reminders[k];
    if (!r.used || !calcore::reminderOn(r, day)) continue;
    keys[slotCount] = static_cast<int16_t>(r.timeMin == calcore::kNoTime ? -1 : r.timeMin);
    slots[slotCount++] = static_cast<uint16_t>(calcore::kMaxEvents + k);
  }
  // Insertion sort: stable, so items at one time keep the file's order.
  for (int a = 1; a < slotCount; ++a) {
    const uint16_t slot = slots[a];
    const int16_t key = keys[a];
    int b = a - 1;
    for (; b >= 0 && keys[b] > key; --b) {
      slots[b + 1] = slots[b];
      keys[b + 1] = keys[b];
    }
    slots[b + 1] = slot;
    keys[b + 1] = key;
  }
  if (slotCount > 0) f.section("SCHEDULE");
  for (int k = 0; k < slotCount && !f.full(); ++k) {
    if (slots[k] < calcore::kMaxEvents) {
      const calcore::Event& e = s.events[slots[k]];
      const uint8_t i = f.add(RowKind::Event, e.title, e.id, day);
      if (e.startMin == calcore::kNoTime) {
        std::snprintf(out.text[i], sizeof(out.text[i]), "ALL DAY");
      } else {
        formatMinute(e.startMin, twelveHour, out.text[i], sizeof(out.text[i]));
      }
      out.rows[i].time = out.text[i];
    } else {
      const calcore::Reminder& r = s.reminders[slots[k] - calcore::kMaxEvents];
      const uint8_t i = f.add(RowKind::Reminder, r.title, r.id, day);
      if (r.timeMin == calcore::kNoTime) {
        std::snprintf(out.text[i], sizeof(out.text[i]), "ANY TIME");
      } else {
        formatMinute(r.timeMin, twelveHour, out.text[i], sizeof(out.text[i]));
      }
      out.rows[i].time = out.text[i];
      out.rows[i].ticked = calcore::reminderDone(r, day);
      out.rows[i].tickable = trusted;
    }
  }
}

}  // namespace calui
