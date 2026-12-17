#pragma once

// CALENDAR's screens. Freestanding builders in the ClockScreens mould: a model
// in, a drawn frame out, no renderer and no Activity, so host-tests/calendar
// can assert what they drew and what they made tappable.
//
// Rows are one action each with the row's index as the value, so a list costs
// one interaction a row; the month grid is one interaction in all, and the
// activity asks monthCellAt() which day a tap landed on.

#include <cstdint>

#include "../ui/ToyboxScreen.h"
#include "CalendarCore.h"

namespace calui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionTab = 800,  // value: View
  ActionPrev = 801,
  ActionNext = 802,
  ActionAdd = 803,
  ActionSettings = 804,
  ActionClearMissed = 805,
  ActionSetTime = 806,
  ActionMore = 807,
  ActionRow = 810,   // value: the row's index in the model
  ActionGrid = 812,  // the month grid; monthCellAt says which day
  ActionWeekDay = 813,  // value: 0..6 from the week's first day
  // The form.
  ActionKind = 820,  // value: Kind
  ActionTitle = 821,
  ActionDateDown = 822,
  ActionDateUp = 823,
  ActionTimeDown = 824,  // value: minutes
  ActionTimeUp = 825,    // value: minutes
  ActionAllDay = 826,
  ActionLengthDown = 827,
  ActionLengthUp = 828,
  ActionRepeat = 829,
  ActionLead = 830,
  ActionBeep = 831,
  ActionSave = 832,
  ActionDelete = 833,
  ActionDay = 834,  // value: weekday 0..6, Sunday first
  // Settings and the daily list.
  ActionWeekStart = 840,
  ActionDefaultLead = 841,
  ActionDefaultBeep = 842,
  ActionAgenda = 843,
  ActionDailyTasks = 844,
};

enum class View : uint8_t { Day, Week, Month };
constexpr int kViewCount = 3;

// The band and, under it, DAY WEEK MONTH. Returns the rect left for the view.
// `timeNotSet` replaces the tabs with a SET TIME row while the clock is
// untrusted.
fui::Rect buildChrome(toybox::Screen& screen, const char* title, View view, const char* timeNotSet);

// --- Day ----------------------------------------------------------------------
enum class RowKind : uint8_t { Section, Missed, Overdue, Daily, OneOff, Event, Reminder };
struct Row {
  RowKind kind = RowKind::Section;
  const char* time = nullptr;  // "09:00", "ALL DAY", "MON 14"; nullptr for none
  const char* title = nullptr;
  bool ticked = false;
  bool tickable = false;  // a task on today, with the clock trusted
};
constexpr int kMaxDayRows = 64;
struct DayModel {
  // "2 MISSED: DENTIST 16:00", or a notice, in a band with OK.
  const char* missed = nullptr;
  Row rows[kMaxDayRows];
  uint8_t count = 0;
  uint8_t first = 0;  // the first row shown, for MORE
};
// Draws rows from `first` while they fit and returns how many it drew; with
// rows left over it draws MORE, which the activity answers by moving `first`.
uint8_t buildDay(toybox::Screen& screen, const fui::Rect& body, const DayModel& model);
// A row registers one ActionRow; where in it the tap landed says what it does:
// its box ticks it, its words open it, and a daily task's words tick it too
// (it is edited from MENU). `body` is the rect buildDay drew into.
enum class RowTap : uint8_t { None, Open, Tick };
RowTap rowTap(const Row& row, const fui::Rect& body, int x);

// --- Week ---------------------------------------------------------------------
constexpr int kWeekLines = 4;
struct WeekDay {
  const char* label = nullptr;  // "MON 14"
  const char* lines[kWeekLines] = {};
  uint8_t lineCount = 0;
  uint8_t more = 0;      // items past the lines shown
  uint8_t ticked = 0;    // daily tasks ticked that day
  uint8_t tasks = 0;     // daily tasks due that day
  bool today = false;
};
struct WeekModel {
  WeekDay days[7];
};
void buildWeek(toybox::Screen& screen, const fui::Rect& body, const WeekModel& model);

// --- Month --------------------------------------------------------------------
struct MonthCell {
  uint8_t dayOfMonth = 0;  // 0: a cell outside the month
  uint8_t items = 0;       // events and reminders that day
  bool allTicked = false;  // every daily task that day was ticked
  bool today = false;
};
struct MonthModel {
  const char* weekdayLetters[7] = {};  // from the week's first day
  MonthCell cells[42];
};
// Returns the grid's rect; monthCellAt(grid, x, y) is the cell under a tap.
fui::Rect buildMonth(toybox::Screen& screen, const fui::Rect& body, const MonthModel& model);
int monthCellAt(const fui::Rect& grid, int x, int y);  // -1: outside

// --- The item form: an event, a reminder or a one-off task --------------------
enum class Kind : uint8_t { Event, Reminder, Task };
struct FormModel {
  Kind kind = Kind::Event;
  bool canChangeKind = true;  // a new item; an existing one keeps its kind
  const char* title = nullptr;  // nullptr: none yet
  const char* date = nullptr;   // "WED 16 DEC"
  bool allDay = false;
  const char* time = nullptr;    // "09:00"
  const char* length = nullptr;  // "1 H 30"
  const char* repeat = nullptr;  // "WEEKLY"
  const char* lead = nullptr;    // "10 MIN BEFORE"
  bool beep = true;
  bool canSave = false;
  bool canDelete = false;
  // Deleting a repeating event: THIS ONE (ActionDelete, value 1) or ALL
  // (value 2) in place of DELETE and SAVE.
  bool askThisOrAll = false;
};
void buildForm(toybox::Screen& screen, const FormModel& model);

// --- Daily tasks --------------------------------------------------------------
struct DailyRow {
  const char* title = nullptr;
  uint8_t days = 0x7F;           // bit d: weekday d, Sunday first
  const char* streak = nullptr;  // "12 DAYS"
  bool history[14] = {};         // ticked, oldest first, ending yesterday
};
struct DailyListModel {
  DailyRow rows[calcore::kMaxDaily];
  uint8_t count = 0;
  uint8_t first = 0;
  bool canAdd = true;
};
uint8_t buildDailyList(toybox::Screen& screen, const DailyListModel& model);

struct DailyEditModel {
  const char* title = nullptr;
  uint8_t days = 0x7F;
  bool weekStartsMonday = false;
  bool canSave = false;
  bool canDelete = false;
};
void buildDailyEdit(toybox::Screen& screen, const DailyEditModel& model);

// --- Settings -----------------------------------------------------------------
struct SettingsModel {
  bool weekStartsMonday = false;
  const char* defaultLead = nullptr;
  bool defaultBeep = true;
  bool agenda = false;
  uint8_t dailyCount = 0;
};
void buildSettings(toybox::Screen& screen, const SettingsModel& model);

// --- The Agenda, on the sleep screen ------------------------------------------
struct AgendaModel {
  const char* weekday = nullptr;  // "WEDNESDAY"
  const char* date = nullptr;     // "16 DECEMBER 2026"
  const char* earned = nullptr;   // "3/5 DONE  $150 TODAY"
  Row rows[kMaxDayRows];
  uint8_t count = 0;
};
void buildAgenda(toybox::Screen& screen, const AgendaModel& model);

}  // namespace calui
