// CALENDAR's screens, built against the real cuts the app binds
// (toybox::proseMenuFaces): what each one draws, what it makes tappable, and
// that nothing it says is cut short or lands off the panel, every model at its
// fullest.

#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/ui/fonts/toybox_14.h"
#include "../../src/apps_local/ui/fonts/toybox_20.h"
#include "../../src/apps_local/ui/fonts/toybox_30.h"
#include "../fittedtitle/real_target.h"
#include "CalendarModels.h"
#include "CalendarScreens.h"
#include "WalletCore.h"

static int checks = 0;
static int failures = 0;

static void check(const bool ok, const std::string& what) {
  ++checks;
  if (ok) return;
  ++failures;
  std::printf("  FAIL: %s\n", what.c_str());
}

namespace {

fui::DeviceContext device() {
  fui::DeviceContext ctx;
  ctx.width = 480;
  ctx.height = 800;
  ctx.hasTouch = true;
  return ctx;
}

const fitted::Faces kAppFaces{&toybox_14, &toybox_20, &toybox_30};

struct Built {
  Built() : target(kAppFaces) {}
  fitted::RealTarget target;
  toybox::Interactions interactions;
  fui::InputSnapshot noInput{};

  fui::ActionEvent tap(const int x, const int y) {
    fui::InputSnapshot input;
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(x);
    input.touchY = static_cast<int16_t>(y);
    return interactions.route(input);
  }

  const fui::Interaction* find(const fui::ActionId action, const int16_t value = -1) const {
    for (size_t i = 0; i < interactions.count(); ++i) {
      const fui::Interaction& it = interactions.data()[i];
      if (it.action == action && (value < 0 || it.value == value)) return &it;
    }
    return nullptr;
  }

  bool routes(const fui::ActionId action, const int16_t value = -1) {
    const fui::Interaction* hit = find(action, value);
    if (!hit) return false;
    const fui::ActionEvent e = tap(hit->rect.x + hit->rect.width / 2, hit->rect.y + hit->rect.height / 2);
    return e.action == action && (value < 0 || e.value == value);
  }

  bool drew(const char* text) const {
    for (const fitted::TextRun& run : target.texts) {
      if (run.drawn.find(text) != std::string::npos) return true;
    }
    return false;
  }

  // Nothing cut by the renderer, nothing off the panel, and the table never
  // overflowed.
  void sound(const std::string& where) const {
    const fui::Rect panel = fui::makeRect(0, 0, 480, 800);
    for (const fitted::TextRun& run : target.texts) {
      check(!run.cut(), where + " cuts \"" + run.asked + "\"");
      const bool on = run.rect.x >= panel.x && run.rect.y >= panel.y && run.rect.right() <= panel.right() &&
                      run.rect.bottom() <= panel.bottom();
      check(on, where + ": \"" + run.asked + "\" lands off the panel");
    }
    check(!interactions.overflowed(), where + " overflows the interaction table");
  }
};

// The longest title a calendar keeps: kTitleMax less its terminator.
const char* kLong = "QUARTERLY PLANNING WITH THE WHOLE EXTENDED FAMI";

calui::DayModel fullDay() {
  calui::DayModel m;
  m.missed = "8 MISSED: DENTIST APPOINTMENT AT THE NEW PLACE 16:00";
  const calui::RowKind kinds[] = {calui::RowKind::Overdue, calui::RowKind::Daily, calui::RowKind::OneOff,
                                  calui::RowKind::Event, calui::RowKind::Reminder};
  for (int i = 0; i < calui::kMaxDayRows; ++i) {
    calui::Row& r = m.rows[i];
    if (i % 9 == 0) {
      r.kind = calui::RowKind::Section;
      r.title = "SCHEDULE";
      r.time = "12/32";
    } else {
      r.kind = kinds[i % 5];
      r.title = kLong;
      r.time = r.kind == calui::RowKind::Event ? "ALL DAY" : (r.kind == calui::RowKind::Reminder ? "23:45" : nullptr);
      r.tickable = true;
      r.ticked = i % 2 == 0;
    }
  }
  m.count = calui::kMaxDayRows;
  return m;
}

void testDayAtItsFullest() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = calui::buildChrome(screen, "WED 16 DEC", calui::View::Day, nullptr);
  const calui::DayModel m = fullDay();
  const uint8_t shown = calui::buildDay(screen, body, m);
  b.sound("day at its fullest");
  check(shown > 4 && shown < m.count, "day: some rows shown, the rest behind MORE");
  check(b.routes(calui::ActionMore), "day: MORE is tappable when rows are left over");
  check(b.routes(calui::ActionClearMissed), "day: a missed alert's OK is tappable");
  check(b.routes(calui::ActionTab, 2), "day: the MONTH tab routes with its view");
  check(b.routes(calui::ActionAdd) && b.routes(calui::ActionPrev) && b.routes(calui::ActionNext),
        "day: ADD and the arrows are tappable");
}

// Wherever a section header falls, it is never the last row above MORE: a
// heading with nothing under it until the next page reads as an empty day.
void testSectionNeverEndsAPage() {
  for (int before = 0; before < 16; ++before) {
    Built b;
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    const fui::Rect body = calui::buildChrome(screen, "TODAY", calui::View::Day, nullptr);
    calui::DayModel m;
    for (int i = 0; i < before; ++i) m.rows[m.count++] = calui::Row{calui::RowKind::Event, "09:00", "STANDUP"};
    m.rows[m.count++] = calui::Row{calui::RowKind::Section, nullptr, "SCHEDULE"};
    for (int i = 0; i < 20; ++i) m.rows[m.count++] = calui::Row{calui::RowKind::Event, "10:00", "LUNCH"};
    const uint8_t shown = calui::buildDay(screen, body, m);
    char what[64];
    std::snprintf(what, sizeof(what), "day: a section after %d rows does not end the page", before);
    check(shown > 0 && m.rows[shown - 1].kind != calui::RowKind::Section, what);
  }
}

// Ten tickable rows fit the panel; the interaction table must not be what
// sends them behind MORE.
void testTenTasksFit() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = calui::buildChrome(screen, "TODAY", calui::View::Day, nullptr);
  calui::DayModel m;
  m.rows[0] = calui::Row{calui::RowKind::Section, "4/9", "TASKS"};
  for (int i = 1; i < 10; ++i) m.rows[i] = calui::Row{calui::RowKind::OneOff, nullptr, "RETURN THE PARCEL", false, true};
  m.count = 10;
  const uint8_t shown = calui::buildDay(screen, body, m);
  b.sound("day, ten rows");
  check(shown == 10, "day: ten rows of tasks all show");
  check(b.find(calui::ActionMore) == nullptr, "day: no MORE when everything fits");
}

void testTickRoutesItsRow() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = calui::buildChrome(screen, "TODAY", calui::View::Day, nullptr);
  calui::DayModel m;
  m.rows[0] = calui::Row{calui::RowKind::Event, "09:00", "STANDUP"};
  m.rows[1] = calui::Row{calui::RowKind::OneOff, nullptr, "RETURN THE PARCEL", false, true};
  m.rows[2] = calui::Row{calui::RowKind::Daily, nullptr, "MAKE THE BED", false, false};
  m.rows[3] = calui::Row{calui::RowKind::Reminder, "19:00", "RECYCLING", false, true};
  m.count = 4;
  calui::buildDay(screen, body, m);
  b.sound("day, three rows");
  check(b.routes(calui::ActionRow, 0), "day: an event's row is tappable");
  check(b.routes(calui::ActionRow, 1) && b.routes(calui::ActionRow, 3), "day: a task's and a reminder's rows are tappable");
  check(b.find(calui::ActionRow, 2) == nullptr, "day: a daily task that cannot be ticked (not today) is not tappable");
  const int16_t inBox = static_cast<int16_t>(body.x + 4);
  const int16_t inWords = static_cast<int16_t>(body.x + 200);
  check(calui::rowTap(m.rows[1], body, inBox) == calui::RowTap::Tick, "day: a one-off's box ticks it");
  check(calui::rowTap(m.rows[1], body, inWords) == calui::RowTap::Open, "day: a one-off's words open it");
  check(calui::rowTap(m.rows[3], body, inBox) == calui::RowTap::Tick, "day: a reminder's box marks it done");
  check(calui::rowTap(m.rows[3], body, inWords) == calui::RowTap::Open, "day: a reminder's words open it");
  check(calui::rowTap(m.rows[0], body, inBox) == calui::RowTap::Open, "day: an event has no box; any tap opens it");
  check(calui::rowTap(m.rows[2], body, inBox) == calui::RowTap::None, "day: an untickable daily task does nothing");
  const calui::Row daily{calui::RowKind::Daily, nullptr, "MAKE THE BED", false, true};
  check(calui::rowTap(daily, body, inWords) == calui::RowTap::Tick, "day: a daily task's words tick it too");
  const calui::Row lateReminder{calui::RowKind::Reminder, "19:00", "RECYCLING", false, false};
  check(calui::rowTap(lateReminder, body, inBox) == calui::RowTap::Open, "day: an untickable reminder only opens");
  check(b.drew("STANDUP") && b.drew("09:00"), "day: an event draws its time and title");
  check(b.drew("19:00"), "day: a reminder draws its time beside its box");
}

void testEmptyDaySaysSo() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = calui::buildChrome(screen, "TODAY", calui::View::Day, "TIME NOT SET");
  calui::buildDay(screen, body, calui::DayModel{});
  b.sound("empty day, clock unset");
  check(b.drew("NOTHING TODAY"), "day: an empty day says so");
  check(b.routes(calui::ActionSetTime), "untrusted clock: SET TIME replaces the tabs");
  check(b.find(calui::ActionTab) == nullptr, "untrusted clock: no tabs");
}

void testWeekAtItsFullest() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = calui::buildChrome(screen, "14-20 DEC", calui::View::Week, nullptr);
  calui::WeekModel m;
  const char* labels[] = {"MON 14", "TUE 15", "WED 16", "THU 17", "FRI 18", "SAT 19", "SUN 20"};
  for (int d = 0; d < 7; ++d) {
    calui::WeekDay& day = m.days[d];
    day.label = labels[d];
    for (int i = 0; i < calui::kWeekLines; ++i) day.lines[i] = kLong;
    day.lineCount = calui::kWeekLines;
    day.more = 12;
    day.ticked = 31;
    day.tasks = 32;
    day.today = d == 2;
  }
  calui::buildWeek(screen, body, m);
  b.sound("week at its fullest");
  for (int d = 0; d < 7; ++d) {
    check(b.routes(calui::ActionWeekDay, static_cast<int16_t>(d)), "week: every day opens");
  }
}

void testMonthGrid() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = calui::buildChrome(screen, "DECEMBER 2026", calui::View::Month, nullptr);
  calui::MonthModel m;
  const char* letters[] = {"M", "T", "W", "T", "F", "S", "S"};
  for (int c = 0; c < 7; ++c) m.weekdayLetters[c] = letters[c];
  for (int i = 0; i < 31; ++i) {
    m.cells[i + 1].dayOfMonth = static_cast<uint8_t>(i + 1);
    m.cells[i + 1].items = static_cast<uint8_t>(i % 5);
    m.cells[i + 1].allTicked = i % 3 == 0;
    m.cells[i + 1].today = i == 15;
  }
  const fui::Rect grid = calui::buildMonth(screen, body, m);
  b.sound("month, 31 days");
  check(b.drew("31") && b.drew("16"), "month: the days are numbered");
  check(b.routes(calui::ActionGrid), "month: the grid is one tappable region");
  check(calui::monthCellAt(grid, grid.x + 1, grid.y + 1) == 0, "month: the top left is cell 0");
  check(calui::monthCellAt(grid, grid.right() - 1, grid.bottom() - 1) == 41, "month: the bottom right is cell 41");
  check(calui::monthCellAt(grid, grid.x + grid.width / 7 * 3 + 2, grid.y + grid.height / 6 + 2) == 10,
        "month: second row, fourth column is cell 10");
  check(calui::monthCellAt(grid, grid.x - 1, grid.y) == -1, "month: off the grid is no cell");
}

void testFormEveryKind() {
  for (int k = 0; k < 3; ++k) {
    Built b;
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    calui::FormModel m;
    m.kind = static_cast<calui::Kind>(k);
    m.title = kLong;
    m.date = "WED 30 SEP 2026";
    m.time = "23:45";
    m.length = "12 H 45";
    m.repeat = "MONTHLY";
    m.lead = "1 DAY BEFORE";
    m.canSave = true;
    m.canDelete = true;
    calui::buildForm(screen, m);
    const std::string where = "form, kind " + std::to_string(k);
    b.sound(where);
    check(b.routes(calui::ActionSave), where + ": SAVE routes");
    check(b.routes(calui::ActionDelete), where + ": DELETE routes");
    check(b.routes(calui::ActionTitle), where + ": the title opens the keyboard");
    check(b.routes(calui::ActionDateUp), where + ": the date steps");
    check((k == 2) == (b.find(calui::ActionLead) == nullptr), where + ": only an event or a reminder has an alert");
  }
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  calui::FormModel m;
  m.date = "WED 16 DEC";
  calui::buildForm(screen, m);
  check(b.drew("ADD A TITLE"), "form: an untitled item asks for one");
  m.title = "STANDUP";
  m.canDelete = true;
  m.askThisOrAll = true;
  Built asked;
  toybox::Frame askedFrame(asked.target, device(), asked.noInput, asked.interactions);
  toybox::Screen askedScreen(askedFrame);
  calui::buildForm(askedScreen, m);
  check(asked.routes(calui::ActionDelete, 1) && asked.routes(calui::ActionDelete, 2),
        "form: deleting a repeating event asks THIS ONE or ALL");
  check(asked.find(calui::ActionSave) == nullptr, "form: and offers no SAVE while it asks");
  check(b.find(calui::ActionSave) == nullptr, "form: SAVE is not tappable without a title");
}

void testDailyListAtItsFullest() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  calui::DailyListModel m;
  for (int i = 0; i < calcore::kMaxDaily; ++i) {
    m.rows[i].title = kLong;
    m.rows[i].days = static_cast<uint8_t>(i % 2 ? 0x7F : 0x55);
    m.rows[i].streak = "365 DAYS";
    for (int d = 0; d < 14; ++d) m.rows[i].history[d] = (d + i) % 3 != 0;
  }
  m.count = calcore::kMaxDaily;
  m.canAdd = false;
  const uint8_t shown = calui::buildDailyList(screen, m);
  b.sound("daily list, 32 tasks");
  check(shown > 0 && shown < m.count && b.routes(calui::ActionMore), "daily list: the rest behind MORE");
  check(b.routes(calui::ActionRow, 0), "daily list: a row opens its task");
  check(b.find(calui::ActionAdd) == nullptr, "daily list: no ADD at the cap");
}

void testDailyEditAndSettings() {
  {
    Built b;
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    calui::DailyEditModel m;
    m.title = kLong;
    m.days = 0x41;
    m.weekStartsMonday = true;
    m.canSave = true;
    m.canDelete = true;
    calui::buildDailyEdit(screen, m);
    b.sound("daily edit");
    const fui::Interaction* monday = b.find(calui::ActionDay, 1);
    const fui::Interaction* sunday = b.find(calui::ActionDay, 0);
    check(monday && sunday && monday->rect.x < sunday->rect.x, "daily edit: a Monday week puts Sunday last");
  }
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  calui::SettingsModel m;
  m.defaultLead = "1 DAY BEFORE";
  m.dailyCount = 32;
  calui::buildSettings(screen, m);
  b.sound("settings");
  check(b.routes(calui::ActionAgenda) && b.routes(calui::ActionDailyTasks) && b.routes(calui::ActionWeekStart),
        "settings: every row routes");
}

void testAgendaAtItsFullest() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  calui::AgendaModel m;
  m.weekday = "WEDNESDAY";
  m.date = "30 SEPTEMBER 2026";
  m.earned = "31/32 DONE  $1600 TODAY";
  const calui::DayModel day = fullDay();
  for (int i = 0; i < calui::kMaxDayRows; ++i) m.rows[i] = day.rows[i];
  m.rows[3].time = "09:00";
  m.count = calui::kMaxDayRows;
  calui::buildAgenda(screen, m);
  b.sound("agenda at its fullest");
  check(b.interactions.count() == 0, "agenda: asleep, nothing is tappable");
  check(b.drew("WEDNESDAY"), "agenda: the day is named");
  const fitted::TextRun* earned = nullptr;
  for (const fitted::TextRun& run : b.target.texts) {
    if (run.asked.find("TODAY") != std::string::npos) earned = &run;
  }
  bool clear = earned != nullptr;
  for (const fui::Rect& f : b.target.fills) {
    const bool overlaps = earned != nullptr && f.x < earned->rect.right() && earned->rect.x < f.right() &&
                          f.y < earned->rect.bottom() && earned->rect.y < f.bottom();
    if (overlaps) clear = false;
  }
  check(clear, "agenda: nothing is painted over what was earned today");
}

// ---- What the Day and the Agenda list, from a calendar -----------------------

calcore::Event timed(const int32_t on, const int minute, const char* title) {
  calcore::Event e;
  e.day = on;
  e.startMin = static_cast<int16_t>(minute);
  e.endMin = static_cast<int16_t>(minute < 0 ? minute : minute + 60);
  std::snprintf(e.title, sizeof(e.title), "%s", title);
  return e;
}

// A month of ignored daily reminders must not push the day's tasks off the
// screen: one row per reminder, its oldest missed day, and at most five.
void testOverdueDoesNotFloodTheDay() {
  static calcore::State s;
  s = calcore::State{};
  const int32_t today = wallet::dayNumber(2026, 12, 16);
  for (int k = 0; k < 7; ++k) {
    calcore::Reminder r;
    r.day = today - 30 + k;
    r.timeMin = 8 * 60;
    r.repeat = k < 3 ? calcore::Repeat::Daily : calcore::Repeat::None;
    std::snprintf(r.title, sizeof(r.title), "REMINDER %d", k);
    calcore::addReminder(s, r);
  }
  for (const char* title : {"BED", "READ"}) {
    calcore::DailyTask task;
    std::snprintf(task.title, sizeof(task.title), "%s", title);
    calcore::addDaily(s, task);
  }
  static calui::DayRows out;
  calui::fillDay(s, today, today, true, false, out);
  int overdue = 0;
  bool repeated = false;
  bool tasks = false;
  for (uint8_t i = 0; i < out.count; ++i) {
    if (out.rows[i].kind == calui::RowKind::Overdue) {
      ++overdue;
      for (uint8_t j = 0; j < i; ++j) repeated = repeated || out.refs[j].id == out.refs[i].id;
    }
    if (out.rows[i].kind == calui::RowKind::Section && std::strcmp(out.rows[i].title, "TASKS") == 0) tasks = true;
  }
  const auto text = [](const char* s) { return std::string(s != nullptr ? s : "nothing"); };
  check(overdue == 5, "fillDay: at most five overdue rows");
  check(!repeated, "fillDay: a reminder overdue on many days takes one row");
  std::string order;
  for (uint8_t i = 0; i < out.count; ++i) order += text(out.rows[i].title) + "|";
  check(tasks && order.find("|TASKS|BED|READ|") != std::string::npos, "fillDay: the day's tasks still show; got " + order);
  check(out.count > 1 && text(out.rows[1].time) == "MON 16 +29",
        "fillDay: a daily reminder's row gives its oldest day and how many more; got " + text(out.rows[1].time));
  check(out.refs[1].day == today - 30, "fillDay: ticking it marks the oldest one done");
  check(text(out.rows[0].time) == "5 OF 7",
        "fillDay: the section says when reminders are left out; got " + text(out.rows[0].time));
}

void testFillDayOrder() {
  static calcore::State s;
  s = calcore::State{};
  const int32_t today = wallet::dayNumber(2026, 12, 16);
  calcore::addEvent(s, timed(today, 16 * 60, "DENTIST"));
  calcore::addEvent(s, timed(today, calcore::kNoTime, "BIRTHDAY"));
  calcore::addEvent(s, timed(today, 9 * 60, "STANDUP"));
  calcore::Reminder late;
  late.day = today - 2;
  late.timeMin = 9 * 60;
  std::snprintf(late.title, sizeof(late.title), "LIBRARY");
  calcore::addReminder(s, late);
  late.doneBefore = 0;
  calcore::Reminder tonight;
  tonight.day = today;
  tonight.timeMin = 19 * 60;
  std::snprintf(tonight.title, sizeof(tonight.title), "RECYCLING");
  calcore::addReminder(s, tonight);
  calcore::DailyTask bed;
  std::snprintf(bed.title, sizeof(bed.title), "BED");
  const uint32_t bedId = calcore::addDaily(s, bed);
  calcore::DailyTask read;
  std::snprintf(read.title, sizeof(read.title), "READ");
  calcore::addDaily(s, read);
  calcore::OneOff parcel;
  parcel.day = today - 1;
  std::snprintf(parcel.title, sizeof(parcel.title), "PARCEL");
  calcore::addOneOff(s, parcel);
  calcore::tickDaily(s, bedId, today);

  static calui::DayRows out;
  calui::fillDay(s, today, today, true, false, out);
  std::string order;
  for (uint8_t i = 0; i < out.count; ++i) order += std::string(out.rows[i].title) + "|";
  check(order == "OVERDUE|LIBRARY|TASKS|BED|READ|PARCEL|SCHEDULE|BIRTHDAY|STANDUP|DENTIST|RECYCLING|",
        "fillDay: overdue, then the tasks (daily, then one-off), then the schedule in time order; got " + order);
  check(out.rows[1].time != nullptr && std::strcmp(out.rows[1].time, "MON 14") == 0,
        "fillDay: an overdue reminder says which day it was for");
  check(out.rows[3].ticked && !out.rows[4].ticked, "fillDay: today's ticks show");
  check(out.rows[3].tickable && out.rows[5].tickable, "fillDay: today's tasks can be ticked");
  check(std::strcmp(out.rows[2].time, "1/2") == 0, "fillDay: the tasks section counts today's ticks");
  check(std::strcmp(out.rows[7].time, "ALL DAY") == 0 && std::strcmp(out.rows[8].time, "09:00") == 0,
        "fillDay: the schedule's times");
  check(out.refs[3].kind == calui::RowKind::Daily && out.refs[3].id == bedId, "fillDay: a row knows its item");
  check(out.refs[1].day == today - 2, "fillDay: an overdue row knows its occurrence");

  calui::fillDay(s, today, today, true, true, out);
  check(std::strcmp(out.rows[8].time, "9:00 AM") == 0, "fillDay: a 12-hour clock says AM and PM");

  calui::fillDay(s, today + 1, today, true, false, out);
  order.clear();
  for (uint8_t i = 0; i < out.count; ++i) order += std::string(out.rows[i].title) + "|";
  check(order == "TASKS|BED|READ|", "fillDay: another day has no overdue and no open one-offs; got " + order);
  check(!out.rows[1].tickable, "fillDay: a task on another day cannot be ticked");

  calui::fillDay(s, today, today, false, false, out);
  check(!out.rows[3].tickable, "fillDay: nothing can be ticked while the clock is unset");
}

}  // namespace

int main() {
  testDayAtItsFullest();
  testTickRoutesItsRow();
  testTenTasksFit();
  testSectionNeverEndsAPage();
  testEmptyDaySaysSo();
  testWeekAtItsFullest();
  testMonthGrid();
  testFormEveryKind();
  testDailyListAtItsFullest();
  testDailyEditAndSettings();
  testAgendaAtItsFullest();
  testFillDayOrder();
  testOverdueDoesNotFloodTheDay();
  std::printf("%s  calendar screens: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
