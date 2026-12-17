#include "CalendarActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <new>

#include "../../CrossPointSettings.h"
#include "../../activities/ActivityResult.h"
#include "../../activities/util/KeyboardEntryActivity.h"
#include "../Shelf.h"
#include "../clock/ClockCore.h"
#include "../clock/ClockRing.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "../wallet/WalletCore.h"
#include "../wallet/WalletStore.h"
#include "CalendarRing.h"
#include "CalendarSleep.h"

namespace fui = freeink::ui;

namespace {

constexpr const char* kMonths[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                   "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
constexpr const char* kMonthNames[] = {"JANUARY", "FEBRUARY", "MARCH",     "APRIL",   "MAY",      "JUNE",
                                       "JULY",    "AUGUST",   "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
constexpr const char* kWeekdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
constexpr const char* kLetters[] = {"S", "M", "T", "W", "T", "F", "S"};
constexpr const char* kRepeats[] = {"NO REPEAT", "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
constexpr const char* kLeads[] = {"NO ALERT",       "AT ITS TIME",    "5 MIN BEFORE", "10 MIN BEFORE",
                                  "15 MIN BEFORE",  "30 MIN BEFORE",  "1 HOUR BEFORE", "1 DAY BEFORE"};

// Back to its defaults in place: `model = Model{}` builds the whole model as a
// temporary on the loop task's stack first.
template <typename T>
void renew(T& model) {
  model.~T();
  new (&model) T();
}

bool twelveHour() { return SETTINGS.clockFormat == 1; }

void formatDate(const int32_t day, char* out, const size_t size) {
  int y = 0;
  int m = 0;
  int d = 0;
  calcore::civilOf(day, y, m, d);
  std::snprintf(out, size, "%s %d %s", kWeekdays[calcore::weekday(day)], d, kMonths[m - 1]);
}

// The month `delta` months from `day`'s, on the same day of the month where
// it has one, else its last day.
int32_t addMonths(const int32_t day, const int delta) {
  int y = 0;
  int m = 0;
  int d = 0;
  calcore::civilOf(day, y, m, d);
  int index = y * 12 + (m - 1) + delta;
  y = index / 12;
  m = index % 12 + 1;
  const int last = clockcore::daysInMonth(y, m);
  return wallet::dayNumber(y, m, d < last ? d : last);
}

}  // namespace

std::unique_ptr<Activity> CalendarActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<CalendarActivity>(renderer, mappedInput);
}

int32_t CalendarActivity::today() const {
  return calcore::dayOf(clockring::nowUtc(), clockring::deviceTz().c_str());
}

void CalendarActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  rows_ = makeUniqueNoThrow<calui::DayRows>();
  if (!rows_) LOG_ERR("CALENDAR", "OOM: the day's rows");
  calring::begin();
  shownDay_ = today();
  refresh();
  requestUpdate();
}

void CalendarActivity::show(const Mode mode) {
  mode_ = mode;
  refresh();
  interactionsReady_ = false;
  requestUpdate();
}

bool CalendarActivity::commit() {
  if (calring::commit()) return true;
  notice_ = tr(STR_CAL_NOT_SAVED);
  return false;
}

// --- Models ---------------------------------------------------------------------

void CalendarActivity::refresh() {
  switch (mode_) {
    case Mode::View:
      fillView();
      break;
    case Mode::Form:
      fillForm();
      break;
    case Mode::Settings: {
      const calcore::State& s = calring::state();
      settings_ = calui::SettingsModel{};
      settings_.weekStartsMonday = s.weekStartsMonday;
      settings_.defaultLead = kLeads[static_cast<int>(s.defaultLead)];
      settings_.defaultBeep = s.defaultBeep;
      settings_.agenda = calendar::agendaOn();
      for (const calcore::DailyTask& t : s.daily) settings_.dailyCount = static_cast<uint8_t>(settings_.dailyCount + t.used);
      break;
    }
    case Mode::DailyList: {
      const calcore::State& s = calring::state();
      renew(dailyList_);
      const int32_t day = today();
      for (const calcore::DailyTask& t : s.daily) {
        if (!t.used) continue;
        calui::DailyRow& row = dailyList_.rows[dailyList_.count++];
        row.title = t.title;
        row.days = t.days;
        for (int d = 0; d < 14; ++d) row.history[d] = calcore::dailyTicked(s, t.id, day - 14 + d);
      }
      dailyList_.first = dailyFirst_;
      dailyList_.canAdd = dailyList_.count < calcore::kMaxDaily;
      break;
    }
    case Mode::DailyEdit:
      dailyEdit_ = calui::DailyEditModel{};
      dailyEdit_.title = daily_.title[0] != '\0' ? daily_.title : nullptr;
      dailyEdit_.days = daily_.days;
      dailyEdit_.weekStartsMonday = calring::state().weekStartsMonday;
      dailyEdit_.canSave = daily_.title[0] != '\0' && daily_.days != 0;
      dailyEdit_.canDelete = dailyId_ != 0;
      break;
  }
}

void CalendarActivity::fillView() {
  switch (view_) {
    case calui::View::Day: {
      formatDate(shownDay_, title_, sizeof(title_));
      renew(day_);
      if (rows_) {
        calui::fillDay(calring::state(), shownDay_, calring::today(), clockring::clockTrusted(), twelveHour(), *rows_);
        for (uint8_t i = 0; i < rows_->count; ++i) day_.rows[i] = rows_->rows[i];
        day_.count = rows_->count;
      }
      if (firstRow_ >= day_.count) firstRow_ = 0;
      day_.first = firstRow_;
      const calcore::State& s = calring::state();
      if (notice_ != nullptr) {
        day_.missed = notice_;
      } else if (s.missedCount > 0) {
        std::snprintf(missed_, sizeof(missed_), "%u MISSED: %s", s.missedCount, s.missed[s.missedCount - 1].title);
        day_.missed = missed_;
      }
      break;
    }
    case calui::View::Week:
      fillWeek();
      break;
    case calui::View::Month:
      fillMonth();
      break;
  }
}

void CalendarActivity::fillWeek() {
  const calcore::State& s = calring::state();
  firstShownDay_ = calcore::weekStart(shownDay_, s.weekStartsMonday);
  int y = 0;
  int m = 0;
  int d = 0;
  calcore::civilOf(firstShownDay_, y, m, d);
  int y2 = 0;
  int m2 = 0;
  int d2 = 0;
  calcore::civilOf(firstShownDay_ + 6, y2, m2, d2);
  std::snprintf(title_, sizeof(title_), "%d %s - %d %s", d, kMonths[m - 1], d2, kMonths[m2 - 1]);
  renew(week_);
  const int32_t now = calring::today();
  for (int i = 0; i < 7; ++i) {
    const int32_t day = firstShownDay_ + i;
    calui::WeekDay& wd = week_.days[i];
    calui::formatShortDay(day, weekLabels_[i], sizeof(weekLabels_[i]));
    wd.label = weekLabels_[i];
    wd.today = day == now;
    if (!rows_) continue;
    calui::fillDay(s, day, now, false, twelveHour(), *rows_);
    for (uint8_t r = 0; r < rows_->count; ++r) {
      const calui::RowKind kind = rows_->rows[r].kind;
      if (kind != calui::RowKind::Event && kind != calui::RowKind::Reminder) continue;
      if (wd.lineCount < calui::kWeekLines) {
        wd.lines[wd.lineCount++] = rows_->rows[r].title;
      } else {
        ++wd.more;
      }
    }
    wd.tasks = rows_->dailyDue;
    wd.ticked = rows_->dailyTicked;
  }
}

void CalendarActivity::fillMonth() {
  const calcore::State& s = calring::state();
  int y = 0;
  int m = 0;
  int d = 0;
  calcore::civilOf(shownDay_, y, m, d);
  std::snprintf(title_, sizeof(title_), "%s %d", kMonthNames[m - 1], y);
  firstShownDay_ = calcore::gridStart(shownDay_, s.weekStartsMonday);
  renew(month_);
  for (int c = 0; c < 7; ++c) month_.weekdayLetters[c] = kLetters[(c + (s.weekStartsMonday ? 1 : 0)) % 7];
  const int32_t now = calring::today();
  for (int i = 0; i < 42; ++i) {
    const int32_t day = firstShownDay_ + i;
    int cy = 0;
    int cm = 0;
    int cd = 0;
    calcore::civilOf(day, cy, cm, cd);
    calui::MonthCell& cell = month_.cells[i];
    if (cm != m) continue;
    cell.dayOfMonth = static_cast<uint8_t>(cd);
    cell.today = day == now;
    int items = 0;
    for (const calcore::Event& e : s.events) items += e.used && calcore::eventOn(e, day);
    for (const calcore::Reminder& r : s.reminders) items += r.used && calcore::reminderOn(r, day);
    cell.items = static_cast<uint8_t>(items > 255 ? 255 : items);
    int due = 0;
    int ticked = 0;
    for (const calcore::DailyTask& t : s.daily) {
      if (!t.used || !calcore::dailyOn(t, day)) continue;
      ++due;
      ticked += calcore::dailyTicked(s, t.id, day);
    }
    cell.allTicked = day <= now && due > 0 && ticked == due;
  }
}

void CalendarActivity::fillForm() {
  form_ = calui::FormModel{};
  form_.kind = formKind_;
  form_.canChangeKind = formId_ == 0;
  form_.title = draftTitle_[0] != '\0' ? draftTitle_ : nullptr;
  form_.canSave = draftTitle_[0] != '\0';
  form_.canDelete = formId_ != 0;
  form_.askThisOrAll = askingThisOrAll_;
  switch (formKind_) {
    case calui::Kind::Event: {
      formatDate(event_.day, date_, sizeof(date_));
      form_.allDay = event_.startMin == calcore::kNoTime;
      if (!form_.allDay) {
        calui::formatMinute(event_.startMin, twelveHour(), time_, sizeof(time_));
        const int length = event_.endMin - event_.startMin;
        std::snprintf(length_, sizeof(length_), "%d H %02d", length / 60, length % 60);
        form_.time = time_;
        form_.length = length_;
      }
      form_.repeat = kRepeats[static_cast<int>(event_.repeat)];
      form_.lead = kLeads[static_cast<int>(event_.lead)];
      form_.beep = event_.beep;
      break;
    }
    case calui::Kind::Reminder:
      formatDate(reminder_.day, date_, sizeof(date_));
      form_.allDay = reminder_.timeMin == calcore::kNoTime;
      if (!form_.allDay) {
        calui::formatMinute(reminder_.timeMin, twelveHour(), time_, sizeof(time_));
        form_.time = time_;
      }
      form_.repeat = kRepeats[static_cast<int>(reminder_.repeat)];
      // A reminder alerts at its own time (09:00 untimed): it has no lead.
      form_.lead = form_.allDay ? "AT 09:00" : "AT ITS TIME";
      form_.beep = reminder_.beep;
      break;
    case calui::Kind::Task:
      formatDate(oneOff_.day, date_, sizeof(date_));
      break;
  }
  form_.date = date_;
}

// --- Input ----------------------------------------------------------------------

void CalendarActivity::step(const int delta) {
  switch (view_) {
    case calui::View::Day:
      shownDay_ += delta;
      firstRow_ = 0;
      break;
    case calui::View::Week:
      shownDay_ += delta * 7;
      break;
    case calui::View::Month:
      shownDay_ = addMonths(shownDay_, delta);
      break;
  }
  show(Mode::View);
}

void CalendarActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    switch (mode_) {
      case Mode::View:
        shelf::leave(renderer, mappedInput);
        return;
      case Mode::DailyEdit:
        show(Mode::DailyList);
        return;
      case Mode::DailyList:
        show(Mode::Settings);
        return;
      default:
        askingThisOrAll_ = false;
        show(Mode::View);
        return;
    }
  }
  const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down);
  const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up);
  if (mode_ == Mode::View && (next || prev)) {
    step(next ? 1 : -1);
    return;
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y) || !interactionsReady_) return;
  fui::InputSnapshot input{};
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(x);
  input.touchY = static_cast<int16_t>(y);
  onAction(interactions_.route(input), x, y);
}

void CalendarActivity::onAction(const fui::ActionEvent& event, const int x, const int y) {
  if (event.action == fui::NO_ACTION) return;
  if (mode_ == Mode::Form) return formAction(event);
  if (mode_ == Mode::DailyList || mode_ == Mode::DailyEdit) return dailyAction(event);
  if (mode_ == Mode::Settings) return settingsAction(event.action);

  switch (event.action) {
    case calui::ActionTab:
      view_ = static_cast<calui::View>(event.value);
      firstRow_ = 0;
      break;
    case calui::ActionPrev:
      return step(-1);
    case calui::ActionNext:
      return step(1);
    case calui::ActionAdd:
      return openNewItem();
    case calui::ActionSettings:
      return show(Mode::Settings);
    case calui::ActionSetTime:
      shelf::openByTitle("CLOCK", renderer, mappedInput);
      return;
    case calui::ActionClearMissed:
      if (notice_ != nullptr) {
        notice_ = nullptr;
      } else {
        calcore::clearMissed(calring::edit());
        commit();
      }
      break;
    case calui::ActionMore:
      firstRow_ = static_cast<uint8_t>(firstRow_ + shownRows_);
      break;
    case calui::ActionRow: {
      const uint8_t row = static_cast<uint8_t>(event.value);
      if (row >= day_.count) return;
      const calui::RowTap tap = calui::rowTap(day_.rows[row], dayBody_, x);
      if (tap == calui::RowTap::Open) return openRow(row);
      if (tap != calui::RowTap::Tick) return;
      tick(row);
      break;
    }
    case calui::ActionGrid: {
      const int cell = calui::monthCellAt(monthGrid_, x, y);
      if (cell < 0 || month_.cells[cell].dayOfMonth == 0) return;
      shownDay_ = firstShownDay_ + cell;
      view_ = calui::View::Day;
      firstRow_ = 0;
      break;
    }
    case calui::ActionWeekDay:
      shownDay_ = firstShownDay_ + event.value;
      view_ = calui::View::Day;
      firstRow_ = 0;
      break;
    default:
      return;
  }
  show(Mode::View);
}

// --- Ticks and money --------------------------------------------------------------

void CalendarActivity::tick(const uint8_t row) {
  if (!rows_ || row >= rows_->count || !day_.rows[row].tickable) return;
  const calui::RowRef ref = rows_->refs[row];
  const bool ticked = day_.rows[row].ticked;
  calcore::State& s = calring::edit();
  const int32_t now = calring::today();
  calcore::TickResult result;
  switch (ref.kind) {
    case calui::RowKind::Daily:
      if (ticked) {
        calcore::untickDaily(s, ref.id, now);
      } else {
        result = calcore::tickDaily(s, ref.id, now);
      }
      break;
    case calui::RowKind::OneOff:
      if (ticked) {
        calcore::untickOneOff(s, ref.id);
      } else {
        result = calcore::tickOneOff(s, ref.id, now);
      }
      break;
    case calui::RowKind::Overdue:
    case calui::RowKind::Reminder:
      if (ticked) {
        calcore::unmarkReminderDone(s, ref.id, ref.day);
      } else if (!calcore::markReminderDone(s, ref.id, ref.day)) {
        notice_ = tr(STR_CAL_DONE_OLDER_FIRST);
        return;
      }
      break;
    default:
      return;
  }
  // The calendar first: a tick that is saved and paid nowhere is one the
  // ledger can still pay; money paid for a tick that was not saved is paid
  // again on the next tick.
  if (!commit()) return;
  pay(ref.kind, result);
}

void CalendarActivity::pay(const calui::RowKind kind, const calcore::TickResult& result) {
  if (result.pay == 0 && result.bonus == 0) return;
  auto purse = makeUniqueNoThrow<wallet::Wallet>();
  if (!purse || !walletstore::load(*purse)) {
    LOG_ERR("CALENDAR", "the wallet would not load; $%ld not paid", static_cast<long>(result.pay + result.bonus));
    notice_ = tr(STR_CAL_MONEY_NOT_PAID);
    return;
  }
  const int32_t day = walletstore::today();
  if (result.pay != 0) {
    wallet::recordCalendar(*purse, kind == calui::RowKind::Daily ? wallet::CalendarPay::Daily : wallet::CalendarPay::OneOff,
                           day);
  }
  if (result.bonus != 0) wallet::recordCalendar(*purse, wallet::CalendarPay::Bonus, day);
  if (!walletstore::save(*purse)) notice_ = tr(STR_CAL_MONEY_NOT_PAID);
  LOG_INF("CALENDAR", "paid $%ld into the wallet", static_cast<long>(result.pay + result.bonus));
}

// --- The item form ----------------------------------------------------------------

void CalendarActivity::openNewItem() {
  const calcore::State& s = calring::state();
  formKind_ = calui::Kind::Event;
  formId_ = 0;
  askingThisOrAll_ = false;
  draftTitle_[0] = '\0';
  event_ = calcore::Event{};
  event_.day = shownDay_;
  event_.startMin = 9 * 60;
  event_.endMin = 10 * 60;
  event_.lead = s.defaultLead;
  event_.beep = s.defaultBeep;
  reminder_ = calcore::Reminder{};
  reminder_.day = shownDay_;
  reminder_.beep = s.defaultBeep;
  oneOff_ = calcore::OneOff{};
  oneOff_.day = shownDay_;
  show(Mode::Form);
}

void CalendarActivity::openRow(const uint8_t row) {
  if (!rows_ || row >= rows_->count) return;
  const calui::RowRef ref = rows_->refs[row];
  calcore::State& s = calring::edit();
  formId_ = ref.id;
  formOccurrence_ = ref.day;
  askingThisOrAll_ = false;
  if (ref.kind == calui::RowKind::Event) {
    const calcore::Event* e = calcore::findEvent(s, ref.id);
    if (e == nullptr) return;
    event_ = *e;
    formKind_ = calui::Kind::Event;
    std::snprintf(draftTitle_, sizeof(draftTitle_), "%s", e->title);
  } else if (ref.kind == calui::RowKind::Reminder || ref.kind == calui::RowKind::Overdue) {
    const calcore::Reminder* r = calcore::findReminder(s, ref.id);
    if (r == nullptr) return;
    reminder_ = *r;
    formKind_ = calui::Kind::Reminder;
    std::snprintf(draftTitle_, sizeof(draftTitle_), "%s", r->title);
  } else if (ref.kind == calui::RowKind::OneOff) {
    const calcore::OneOff* o = calcore::findOneOff(s, ref.id);
    if (o == nullptr) return;
    oneOff_ = *o;
    formKind_ = calui::Kind::Task;
    std::snprintf(draftTitle_, sizeof(draftTitle_), "%s", o->title);
  } else {
    return;
  }
  show(Mode::Form);
}

// Typed with the keyboard; drawn in Jersey, which is capitals, so what is
// typed is shouted, and anything outside printable ASCII is dropped.
void CalendarActivity::askTitle(char* into) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "TITLE", std::string(into),
                                                           calcore::kTitleMax - 1);
  if (!keyboard) {
    LOG_ERR("CALENDAR", "OOM: keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this, into](const ActivityResult& result) {
    interactionsReady_ = false;
    if (!result.isCancelled) {
      const auto& entered = std::get<KeyboardResult>(result.data);
      size_t n = 0;
      for (const char c : entered.text) {
        if (n + 1 >= calcore::kTitleMax) break;
        if (c >= 0x20 && c < 0x7F) into[n++] = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
      }
      into[n] = '\0';
    }
    refresh();
  });
}

void CalendarActivity::formAction(const fui::ActionEvent& event) {
  const bool isEvent = formKind_ == calui::Kind::Event;
  const bool isReminder = formKind_ == calui::Kind::Reminder;
  int32_t& day = isEvent ? event_.day : (isReminder ? reminder_.day : oneOff_.day);
  switch (event.action) {
    case calui::ActionKind:
      if (formId_ == 0) formKind_ = static_cast<calui::Kind>(event.value);
      break;
    case calui::ActionTitle:
      askTitle(draftTitle_);
      return;
    case calui::ActionDateDown:
      --day;
      break;
    case calui::ActionDateUp:
      ++day;
      break;
    case calui::ActionTimeDown:
    case calui::ActionTimeUp: {
      const int delta = (event.action == calui::ActionTimeUp ? 1 : -1) * (event.value > 0 ? event.value : 15);
      int16_t& minute = isEvent ? event_.startMin : reminder_.timeMin;
      if (minute == calcore::kNoTime) break;
      const int length = isEvent ? event_.endMin - event_.startMin : 0;
      minute = static_cast<int16_t>(((minute + delta) % 1440 + 1440) % 1440);
      if (isEvent) event_.endMin = static_cast<int16_t>(minute + length < 1440 ? minute + length : 1439);
      break;
    }
    case calui::ActionAllDay:
      if (isEvent) {
        const bool allDay = event_.startMin == calcore::kNoTime;
        event_.startMin = static_cast<int16_t>(allDay ? 9 * 60 : calcore::kNoTime);
        event_.endMin = static_cast<int16_t>(allDay ? 10 * 60 : calcore::kNoTime);
      } else if (isReminder) {
        reminder_.timeMin = static_cast<int16_t>(reminder_.timeMin == calcore::kNoTime ? 9 * 60 : calcore::kNoTime);
      }
      break;
    case calui::ActionLengthDown:
      if (event_.endMin - event_.startMin > 15) event_.endMin = static_cast<int16_t>(event_.endMin - 15);
      break;
    case calui::ActionLengthUp:
      if (event_.endMin + 15 < 1440) event_.endMin = static_cast<int16_t>(event_.endMin + 15);
      break;
    case calui::ActionRepeat: {
      calcore::Repeat& repeat = isEvent ? event_.repeat : reminder_.repeat;
      repeat = static_cast<calcore::Repeat>((static_cast<int>(repeat) + 1) % calcore::kRepeatCount);
      break;
    }
    case calui::ActionLead:
      if (isEvent) event_.lead = static_cast<calcore::Lead>((static_cast<int>(event_.lead) + 1) % calcore::kLeadCount);
      break;
    case calui::ActionBeep:
      if (isEvent) event_.beep = !event_.beep;
      if (isReminder) reminder_.beep = !reminder_.beep;
      break;
    case calui::ActionSave:
      return saveForm();
    case calui::ActionDelete:
      return deleteFromForm(event.value);
    default:
      return;
  }
  // Every kind's draft moves together on a new item, so switching kind keeps
  // the day.
  if (formId_ == 0) {
    event_.day = day;
    reminder_.day = day;
    oneOff_.day = day;
  }
  show(Mode::Form);
}

void CalendarActivity::saveForm() {
  if (draftTitle_[0] == '\0') return;
  calcore::State& s = calring::edit();
  bool ok = true;
  switch (formKind_) {
    case calui::Kind::Event: {
      std::snprintf(event_.title, sizeof(event_.title), "%s", draftTitle_);
      if (formId_ == 0) {
        ok = calcore::addEvent(s, event_) != 0;
      } else if (calcore::Event* e = calcore::findEvent(s, formId_)) {
        event_.snoozeUntilUtc = 0;
        *e = event_;
      }
      break;
    }
    case calui::Kind::Reminder: {
      std::snprintf(reminder_.title, sizeof(reminder_.title), "%s", draftTitle_);
      if (formId_ == 0) {
        ok = calcore::addReminder(s, reminder_) != 0;
      } else {
        reminder_.id = formId_;
        calcore::updateReminder(s, reminder_);
      }
      break;
    }
    case calui::Kind::Task: {
      std::snprintf(oneOff_.title, sizeof(oneOff_.title), "%s", draftTitle_);
      if (formId_ == 0) {
        ok = calcore::addOneOff(s, oneOff_) != 0;
      } else if (calcore::OneOff* o = calcore::findOneOff(s, formId_)) {
        *o = oneOff_;
      }
      break;
    }
  }
  if (!ok) {
    notice_ = tr(STR_CAL_FULL);
  } else {
    // An alert already in the past when it is saved is not rung.
    calcore::markChecked(s, clockring::nowUtc(), clockring::clockTrusted());
    commit();
    shownDay_ = formKind_ == calui::Kind::Event ? event_.day
                                                : (formKind_ == calui::Kind::Reminder ? reminder_.day : oneOff_.day);
  }
  show(Mode::View);
}

void CalendarActivity::deleteFromForm(const int16_t which) {
  if (formId_ == 0) return;
  calcore::State& s = calring::edit();
  const bool repeating = formKind_ == calui::Kind::Event && event_.repeat != calcore::Repeat::None;
  if (repeating && which == 0) {
    askingThisOrAll_ = true;
    show(Mode::Form);
    return;
  }
  if (repeating && which == 1) {
    if (!calcore::exceptEvent(s, formId_, formOccurrence_, calring::today())) notice_ = tr(STR_CAL_TOO_MANY_DELETED);
  } else {
    calcore::removeById(s, formId_);
  }
  askingThisOrAll_ = false;
  commit();
  show(Mode::View);
}

// --- Daily tasks and settings -------------------------------------------------------

void CalendarActivity::dailyAction(const fui::ActionEvent& event) {
  calcore::State& s = calring::edit();
  if (mode_ == Mode::DailyList) {
    if (event.action == calui::ActionMore) {
      dailyFirst_ = static_cast<uint8_t>(dailyFirst_ + dailyShown_);
      if (dailyFirst_ >= dailyList_.count) dailyFirst_ = 0;
      return show(Mode::DailyList);
    }
    if (event.action == calui::ActionAdd) {
      daily_ = calcore::DailyTask{};
      dailyId_ = 0;
      return show(Mode::DailyEdit);
    }
    if (event.action != calui::ActionRow) return;
    int seen = 0;
    for (const calcore::DailyTask& t : s.daily) {
      if (!t.used) continue;
      if (seen++ == event.value) {
        daily_ = t;
        dailyId_ = t.id;
        return show(Mode::DailyEdit);
      }
    }
    return;
  }
  switch (event.action) {
    case calui::ActionTitle:
      askTitle(daily_.title);
      return;
    case calui::ActionDay:
      daily_.days = static_cast<uint8_t>(daily_.days ^ (1u << event.value));
      return show(Mode::DailyEdit);
    case calui::ActionSave:
      if (daily_.title[0] == '\0' || daily_.days == 0) return;
      if (dailyId_ == 0) {
        if (calcore::addDaily(s, daily_) == 0) notice_ = tr(STR_CAL_FULL);
      } else if (calcore::DailyTask* t = calcore::findDaily(s, dailyId_)) {
        *t = daily_;
      }
      commit();
      return show(Mode::DailyList);
    case calui::ActionDelete:
      if (dailyId_ != 0) {
        calcore::removeById(s, dailyId_);
        commit();
      }
      return show(Mode::DailyList);
    default:
      return;
  }
}

void CalendarActivity::settingsAction(const fui::ActionId action) {
  calcore::State& s = calring::edit();
  switch (action) {
    case calui::ActionDailyTasks:
      dailyFirst_ = 0;
      return show(Mode::DailyList);
    case calui::ActionWeekStart:
      s.weekStartsMonday = !s.weekStartsMonday;
      break;
    case calui::ActionDefaultLead:
      s.defaultLead = static_cast<calcore::Lead>((static_cast<int>(s.defaultLead) + 1) % calcore::kLeadCount);
      break;
    case calui::ActionDefaultBeep:
      s.defaultBeep = !s.defaultBeep;
      break;
    case calui::ActionAgenda:
      if (!calendar::setAgenda(!calendar::agendaOn())) notice_ = tr(STR_CAL_NOT_SAVED);
      return show(Mode::Settings);
    default:
      return;
  }
  commit();
  show(Mode::Settings);
}

// --- Drawing ----------------------------------------------------------------------

void CalendarActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::proseMenuFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);
  switch (mode_) {
    case Mode::View: {
      const char* unset = clockring::clockTrusted() ? nullptr : tr(STR_CAL_TIME_NOT_SET);
      const fui::Rect body = calui::buildChrome(screen, title_, view_, unset);
      if (view_ == calui::View::Day) {
        dayBody_ = body;
        shownRows_ = calui::buildDay(screen, body, day_);
      }
      if (view_ == calui::View::Week) calui::buildWeek(screen, body, week_);
      if (view_ == calui::View::Month) monthGrid_ = calui::buildMonth(screen, body, month_);
      break;
    }
    case Mode::Form:
      calui::buildForm(screen, form_);
      break;
    case Mode::Settings:
      calui::buildSettings(screen, settings_);
      break;
    case Mode::DailyList:
      dailyShown_ = calui::buildDailyList(screen, dailyList_);
      break;
    case Mode::DailyEdit:
      calui::buildDailyEdit(screen, dailyEdit_);
      break;
  }
  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Calendar");
  renderer.displayBuffer();
}
