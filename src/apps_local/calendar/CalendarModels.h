#pragma once

// What CALENDAR's Day and the Agenda list for a day, read from the calendar:
// freestanding, so host-tests/calendar can hold the order the spec sets.

#include <cstdint>

#include "CalendarCore.h"
#include "CalendarScreens.h"

namespace calui {

// The item behind a row: its kind, its id and, for a reminder, the
// occurrence's day.
struct RowRef {
  RowKind kind = RowKind::Section;
  uint32_t id = 0;
  int32_t day = 0;
};

// The most overdue reminders listed on today; the rest are counted in the
// section's heading, so the day's own tasks are never pushed off.
constexpr uint8_t kMaxOverdueRows = 5;

struct DayRows {
  Row rows[kMaxDayRows];
  RowRef refs[kMaxDayRows];
  char text[kMaxDayRows][12] = {};  // each row's time
  uint8_t count = 0;
  uint8_t dailyDue = 0;
  uint8_t dailyTicked = 0;
  uint8_t oneOffsDone = 0;  // done on this day
  // fillDay's working space: kilobytes, so it lives here, wherever the caller
  // allocated this (the activity, once), rather than on a task's stack.
  struct Scratch {
    calcore::Overdue overdue[kMaxOverdueRows];
    uint32_t oneOffs[calcore::kMaxOneOff];
    uint16_t slots[calcore::kMaxEvents + calcore::kMaxReminders];  // event i, or kMaxEvents + reminder i
    int16_t keys[calcore::kMaxEvents + calcore::kMaxReminders];
  } scratch;
};

// The spec's order: on today, the overdue reminders (oldest first, one row
// each, with how many more days it was missed); then the
// day's tasks, daily before one-off; then its schedule, all-day items first
// and the rest by time. A section with nothing in it is left out. Ticks can be
// changed only on today with the clock trusted; a reminder can be marked done
// on any day while the clock is trusted.
void fillDay(const calcore::State& s, int32_t day, int32_t today, bool trusted, bool twelveHour, DayRows& out);

// "09:00", or "9:00 AM" on a twelve-hour clock.
void formatMinute(int minute, bool twelveHour, char* out, int size);
// "MON 14".
void formatShortDay(int32_t day, char* out, int size);

}  // namespace calui
