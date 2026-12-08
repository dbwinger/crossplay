#include "ClockActivity.h"

#include <Logging.h>
#include <Memory.h>

#include <cctype>
#include <cstdio>
#include <cstring>

#include "../../CrossPointSettings.h"
#include "../../activities/util/KeyboardEntryActivity.h"
#include "../../components/themes/BaseTheme.h"
#include "../../util/Timezones.h"
#include "../ClockFloor.h"
#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "ClockRing.h"
#include "ClockZone.h"

#if !defined(SIMULATOR)
#include <HalClock.h>
#endif

namespace fui = freeink::ui;

namespace {

constexpr const char* kWeekdays[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
constexpr const char* kMonths[] = {"JANUARY", "FEBRUARY", "MARCH",     "APRIL",   "MAY",      "JUNE",
                                   "JULY",    "AUGUST",   "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};

// The UI cut for rows, the large cut for the one big time, the display cut for
// the band. See ClockScreens.h.
toybox::Faces appFaces() { return toybox::Faces{toybox::kUiFontId, toybox::kLargeFontId, toybox::kDisplayFontId}; }

void formatTimeOfDay(const struct tm& local, char* out, const size_t size) {
  if (SETTINGS.clockFormat == 1) {
    const int h12 = local.tm_hour % 12 == 0 ? 12 : local.tm_hour % 12;
    std::snprintf(out, size, "%d:%02d %s", h12, local.tm_min, local.tm_hour < 12 ? "AM" : "PM");
  } else {
    std::snprintf(out, size, "%02d:%02d", local.tm_hour, local.tm_min);
  }
}

// H:MM:SS past an hour, M:SS under one.
void formatDuration(const int64_t seconds, char* out, const size_t size) {
  const int64_t s = seconds < 0 ? 0 : seconds;
  const int h = static_cast<int>(s / 3600);
  const int m = static_cast<int>((s / 60) % 60);
  const int sec = static_cast<int>(s % 60);
  if (h > 0) {
    std::snprintf(out, size, "%d:%02d:%02d", h, m, sec);
  } else {
    std::snprintf(out, size, "%d:%02d", m, sec);
  }
}

// "London / Dublin / Lisbon" -> "LONDON": the first city, shouted.
void cityOf(const char* zoneName, char* out, const size_t size) {
  size_t n = 0;
  for (const char* p = zoneName; *p && n + 1 < size; ++p) {
    if (p[0] == ' ' && p[1] == '/') break;
    out[n++] = static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
  }
  out[n] = '\0';
}

const char* posixTzOf(const char* zoneName) {
  const TimezoneInfo* table = timezones::table();
  for (size_t i = 0; i < timezones::count(); ++i) {
    if (std::strcmp(table[i].name, zoneName) == 0) return table[i].posixTz;
  }
  return nullptr;
}

}  // namespace

std::unique_ptr<Activity> ClockActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<ClockActivity>(renderer, mappedInput);
}

void ClockActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  section_ = clockui::Section::Clock;
  refreshClockModel();
  requestUpdate();
}

void ClockActivity::show(const clockui::Section section) {
  section_ = section;
  mode_ = Mode::Sections;
  refreshClockModel();
  interactionsReady_ = false;
  requestUpdate();
}

int ClockActivity::zonePageCount() const {
  const int n = static_cast<int>(timezones::count());
  return (n + clockui::kZoneRowsPerPage - 1) / clockui::kZoneRowsPerPage;
}

void ClockActivity::openZonePicker() {
  mode_ = Mode::ZonePicker;
  zonePage_ = 0;
  interactionsReady_ = false;
  requestUpdate();
}

void ClockActivity::stepZonePage(const int delta) {
  const int to = zonePage_ + delta;
  if (to < 0 || to >= zonePageCount()) return;
  zonePage_ = to;
  interactionsReady_ = false;
  requestUpdate();
}

// A chosen zone comes off the list; any other goes on, while there is room.
void ClockActivity::toggleZone(const int row) {
  const int index = zonePage_ * clockui::kZoneRowsPerPage + row;
  if (index < 0 || index >= static_cast<int>(timezones::count())) return;
  const char* name = timezones::table()[index].name;
  clockcore::State& s = clockring::edit();
  for (uint8_t i = 0; i < s.zoneCount; ++i) {
    if (std::strcmp(s.zones[i], name) != 0) continue;
    for (uint8_t j = i; j + 1 < s.zoneCount; ++j) std::memcpy(s.zones[j], s.zones[j + 1], sizeof(s.zones[j]));
    --s.zoneCount;
    s.zones[s.zoneCount][0] = '\0';
    clockring::commit();
    requestUpdate();
    return;
  }
  if (s.zoneCount >= clockcore::kMaxZones) return;
  std::snprintf(s.zones[s.zoneCount], sizeof(s.zones[s.zoneCount]), "%s", name);
  ++s.zoneCount;
  clockring::commit();
  requestUpdate();
}

void ClockActivity::toggleAlarm(const int row) {
  clockcore::State& s = clockring::edit();
  int seen = 0;
  for (auto& a : s.alarms) {
    if (!a.used) continue;
    if (seen++ != row) continue;
    a.enabled = !a.enabled;
    a.snoozeUntilUtc = 0;
    // Turned on now, it rings at its next time from now, not at one it passed.
    if (a.enabled) clockcore::markChecked(s, clockring::nowUtc(), clockring::clockTrusted());
    clockring::commit();
    requestUpdate();
    return;
  }
}

void ClockActivity::openSetTime() {
  setTime_ = clockcore::setTimeStart(clockring::nowUtc(), clockring::clockTrusted(), clockfloor::buildFloor() + 86400,
                                     clockring::deviceTz().c_str());
  mode_ = Mode::SetTime;
  interactionsReady_ = false;
  requestUpdate();
}

void ClockActivity::saveTime() {
  const int64_t utc = clockcore::civilToUtc(setTime_, clockring::deviceTz().c_str());
#if defined(SIMULATOR)
  // The simulator's clock is the host's, and its HalClock has no setter.
  LOG_INF("CLOCK", "Set time to %lld (not applied in the simulator)", static_cast<long long>(utc));
#else
  if (!halClock.setUtc(static_cast<time_t>(utc))) LOG_ERR("CLOCK", "Set time: the RTC refused %lld", (long long)utc);
#endif
  // Jumping the clock past an alarm must not ring it.
  clockcore::markChecked(clockring::edit(), utc, /*clockTrusted=*/true);
  clockring::commit();
  show(clockui::Section::Clock);
}

void ClockActivity::openAlarmEditor(const int row) {
  draftSlot_ = -1;
  draft_ = clockcore::Alarm{};
  draft_.used = true;
  draft_.enabled = true;
  draft_.hour = 7;
  const clockcore::State& s = clockring::state();
  int seen = 0;
  for (int i = 0; i < clockcore::kMaxAlarms && row >= 0; ++i) {
    if (!s.alarms[i].used) continue;
    if (seen++ == row) {
      draftSlot_ = i;
      draft_ = s.alarms[i];
      break;
    }
  }
  mode_ = Mode::AlarmEdit;
  interactionsReady_ = false;
  requestUpdate();
}

void ClockActivity::editAlarm(const fui::ActionId action) {
  const auto wrapped = [](const int v, const int n) { return static_cast<uint8_t>(((v % n) + n) % n); };
  switch (action) {
    case clockui::ActionHourDown:
      draft_.hour = wrapped(draft_.hour - 1, 24);
      break;
    case clockui::ActionHourUp:
      draft_.hour = wrapped(draft_.hour + 1, 24);
      break;
    case clockui::ActionMinuteDown:
      draft_.minute = wrapped(draft_.minute - 1, 60);
      break;
    case clockui::ActionMinuteUp:
      draft_.minute = wrapped(draft_.minute + 1, 60);
      break;
    case clockui::ActionMinuteDown5:
      draft_.minute = wrapped(draft_.minute - 5, 60);
      break;
    case clockui::ActionMinuteUp5:
      draft_.minute = wrapped(draft_.minute + 5, 60);
      break;
    default:
      if (action >= clockui::ActionDay0 && action < clockui::ActionDay0 + 7) {
        draft_.days = static_cast<uint8_t>(draft_.days ^ (1u << (action - clockui::ActionDay0)));
      }
      break;
  }
  requestUpdate();
}

// Labels are drawn in Jersey, which is capitals: what is typed is shouted, and
// anything outside printable ASCII is dropped rather than drawn as nothing.
void ClockActivity::askLabel() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "LABEL", std::string(draft_.label),
                                                           clockcore::kLabelMax - 1);
  if (!keyboard) {
    LOG_ERR("CLOCK", "OOM: keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    interactionsReady_ = false;
    if (result.isCancelled) return;
    const auto& entered = std::get<KeyboardResult>(result.data);
    size_t n = 0;
    for (const char c : entered.text) {
      if (n + 1 >= sizeof(draft_.label)) break;
      if (c >= 0x20 && c < 0x7F) draft_.label[n++] = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    draft_.label[n] = '\0';
  });
}

void ClockActivity::saveAlarm() {
  clockcore::State& s = clockring::edit();
  int slot = draftSlot_;
  for (int i = 0; slot < 0 && i < clockcore::kMaxAlarms; ++i) {
    if (!s.alarms[i].used) slot = i;
  }
  if (slot < 0) return;
  draft_.snoozeUntilUtc = 0;
  s.alarms[slot] = draft_;
  // From now on: an alarm saved for a minute already past rings tomorrow.
  clockcore::markChecked(s, clockring::nowUtc(), clockring::clockTrusted());
  clockring::commit();
  show(clockui::Section::Alarms);
}

void ClockActivity::deleteAlarm() {
  if (draftSlot_ >= 0) {
    clockring::edit().alarms[draftSlot_] = clockcore::Alarm{};
    clockring::commit();
  }
  show(clockui::Section::Alarms);
}

void ClockActivity::stopwatchAction(const fui::ActionId action) {
  clockcore::Stopwatch& w = clockring::edit().stopwatch;
  const int64_t now = clockring::nowMs();
  if (action == clockui::ActionStartStop) {
    if (w.running) {
      w.accumMs = clockcore::stopwatchElapsedMs(w, now);
      w.running = false;
    } else {
      w.startMs = now;
      w.running = true;
    }
  } else if (action == clockui::ActionLap) {
    if (!w.running || w.lapCount >= clockcore::kMaxLaps) return;
    w.laps[w.lapCount++] = clockcore::stopwatchElapsedMs(w, now);
  } else if (action == clockui::ActionWatchReset) {
    if (w.running) return;
    w = clockcore::Stopwatch{};
  }
  clockring::commit();
  requestUpdate();
}

bool ClockActivity::dueForRepaint() {
  const int64_t now = clockring::nowUtc();
  if (now == lastShownSecond_) return false;
  const clockcore::State& s = clockring::state();
  bool everySecond = false;
  if (section_ == clockui::Section::Timer) {
    for (const auto& t : s.timers) everySecond = everySecond || t.used;
  } else if (section_ == clockui::Section::Stopwatch) {
    everySecond = s.stopwatch.running;
  }
  if (mode_ != Mode::Sections) return false;
  if (everySecond) return true;
  return now / 60 != lastShownSecond_ / 60;
}

void ClockActivity::addToDuration(const uint32_t seconds) {
  clockcore::State& s = clockring::edit();
  const uint32_t next = s.lastDurationSec + seconds;
  s.lastDurationSec = next > kMaxDurationSec ? kMaxDurationSec : next;
  clockring::commit();
  requestUpdate();
}

void ClockActivity::startTimer() {
  clockcore::State& s = clockring::edit();
  if (s.lastDurationSec == 0) return;
  for (auto& t : s.timers) {
    if (t.used) continue;
    t = clockcore::Timer{};
    t.used = true;
    t.durationSec = s.lastDurationSec;
    t.endUtc = clockring::nowUtc() + s.lastDurationSec;
    clockring::commit();
    LOG_INF("CLOCK", "timer started: %u s", static_cast<unsigned>(t.durationSec));
    requestUpdate();
    return;
  }
}

void ClockActivity::cancelTimerRow(const int row) {
  clockcore::State& s = clockring::edit();
  int seen = 0;
  for (auto& t : s.timers) {
    if (!t.used) continue;
    if (seen++ == row) {
      t = clockcore::Timer{};
      clockring::commit();
      requestUpdate();
      return;
    }
  }
}

void ClockActivity::onAction(const fui::ActionId action) {
  if (action >= clockui::ActionSection0 && action < clockui::ActionSection0 + clockui::kSectionCount) {
    show(static_cast<clockui::Section>(action - clockui::ActionSection0));
    return;
  }
  if (action >= clockui::ActionCancelTimer0 && action < clockui::ActionCancelTimer0 + clockcore::kMaxTimers) {
    cancelTimerRow(action - clockui::ActionCancelTimer0);
    return;
  }
  if (action >= clockui::ActionAlarmToggle0 && action < clockui::ActionAlarmToggle0 + clockcore::kMaxAlarms) {
    toggleAlarm(action - clockui::ActionAlarmToggle0);
    return;
  }
  if (action >= clockui::ActionZoneRow0 && action < clockui::ActionZoneRow0 + clockui::kZoneRowsPerPage) {
    toggleZone(action - clockui::ActionZoneRow0);
    return;
  }
  if (action >= clockui::ActionAlarmEdit0 && action < clockui::ActionAlarmEdit0 + clockcore::kMaxAlarms) {
    openAlarmEditor(action - clockui::ActionAlarmEdit0);
    return;
  }
  if (action >= clockui::ActionStepDown0 && action < clockui::ActionStepUp0 + clockcore::kFieldCount) {
    const bool up = action >= clockui::ActionStepUp0;
    const int field = action - (up ? clockui::ActionStepUp0 : clockui::ActionStepDown0);
    clockcore::stepField(setTime_, static_cast<clockcore::Field>(field), up ? 1 : -1);
    requestUpdate();
    return;
  }
  if ((action >= clockui::ActionHourDown && action <= clockui::ActionMinuteUp5) ||
      (action >= clockui::ActionDay0 && action < clockui::ActionDay0 + 7)) {
    editAlarm(action);
    return;
  }
  switch (action) {
    case clockui::ActionPlus1:
      addToDuration(60);
      return;
    case clockui::ActionPlus5:
      addToDuration(5 * 60);
      return;
    case clockui::ActionPlus10:
      addToDuration(10 * 60);
      return;
    case clockui::ActionReset:
      clockring::edit().lastDurationSec = 0;
      clockring::commit();
      requestUpdate();
      return;
    case clockui::ActionStart:
      startTimer();
      return;
    case clockui::ActionStartStop:
    case clockui::ActionLap:
    case clockui::ActionWatchReset:
      stopwatchAction(action);
      return;
    case clockui::ActionAddZone:
      openZonePicker();
      return;
    case clockui::ActionZoneDone:
      show(clockui::Section::Clock);
      return;
    case clockui::ActionSetTime:
      openSetTime();
      return;
    case clockui::ActionSaveTime:
      saveTime();
      return;
    case clockui::ActionAddAlarm:
      openAlarmEditor(-1);
      return;
    case clockui::ActionLabel:
      askLabel();
      return;
    case clockui::ActionSaveAlarm:
      saveAlarm();
      return;
    case clockui::ActionDeleteAlarm:
      deleteAlarm();
      return;
    case clockui::ActionClearMissed:
      clockring::edit().missedCount = 0;
      clockring::commit();
      refreshClockModel();
      requestUpdate();
      return;
    default:
      return;
  }
}

void ClockActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (mode_ != Mode::Sections) {
      show(section_);
      return;
    }
    shelf::leave(renderer, mappedInput);
    return;
  }

  // The side keys step through the tabs, so the app works without touch; in
  // the zone picker they page, and so does a vertical swipe. Nothing wraps.
  const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down);
  const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up);
  if (mode_ == Mode::ZonePicker) {
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    if (next || swipe == MappedInputManager::SwipeDir::Up) {
      stepZonePage(1);
      return;
    }
    if (prev || swipe == MappedInputManager::SwipeDir::Down) {
      stepZonePage(-1);
      return;
    }
  } else if (mode_ == Mode::Sections && (next || prev)) {
    const int to = static_cast<int>(section_) + (next ? 1 : -1);
    if (to >= 0 && to < clockui::kSectionCount) show(static_cast<clockui::Section>(to));
    return;
  }

  if (dueForRepaint()) {
    if (mode_ == Mode::Sections && section_ == clockui::Section::Clock) refreshClockModel();
    requestUpdate();
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y) || !interactionsReady_) return;
  fui::InputSnapshot input{};
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(x);
  input.touchY = static_cast<int16_t>(y);
  onAction(interactions_.route(input).action);
}

void ClockActivity::refreshClockModel() {
  clockModelAt_ = clockring::nowUtc();
  clockModel_ = clockui::ClockModel{};
  clockui::ClockModel& m = clockModel_;
  m.clockSet = clockring::clockTrusted();
  const int64_t now = clockring::nowUtc();
  struct tm local{};
  if (!clockzone::toLocal(now, clockring::deviceTz().c_str(), local)) m.clockSet = false;
  if (!m.clockSet) return;

  formatTimeOfDay(local, time_, sizeof(time_));
  std::snprintf(date_, sizeof(date_), "%s %d %s", kWeekdays[local.tm_wday], local.tm_mday, kMonths[local.tm_mon]);
  m.time = time_;
  m.date = date_;

  const clockcore::State& s = clockring::state();
  for (uint8_t i = 0; i < s.zoneCount && i < clockcore::kMaxZones; ++i) {
    const char* tz = posixTzOf(s.zones[i]);
    struct tm there{};
    if (tz == nullptr || !clockzone::toLocal(now, tz, there)) continue;
    cityOf(s.zones[i], cities_[m.zoneCount], kTextMax);
    char clock[16];
    formatTimeOfDay(there, clock, sizeof(clock));
    // The other zone's day against ours: years only ever differ at New Year.
    const int dayDelta =
        there.tm_year != local.tm_year ? (there.tm_year > local.tm_year ? 1 : -1) : (there.tm_yday - local.tm_yday);
    if (dayDelta > 0) {
      std::snprintf(zoneTimes_[m.zoneCount], kTextMax, "%s +1", clock);
    } else if (dayDelta < 0) {
      std::snprintf(zoneTimes_[m.zoneCount], kTextMax, "%s -1", clock);
    } else {
      std::snprintf(zoneTimes_[m.zoneCount], kTextMax, "%s", clock);
    }
    m.zones[m.zoneCount].city = cities_[m.zoneCount];
    m.zones[m.zoneCount].time = zoneTimes_[m.zoneCount];
    ++m.zoneCount;
  }
  m.canAddZone = s.zoneCount < clockcore::kMaxZones;
  if (s.missedCount > 0) {
    const clockcore::Missed& latest = s.missed[s.missedCount - 1];
    struct tm when{};
    char at[16] = "";
    if (clockzone::toLocal(latest.atUtc, clockring::deviceTz().c_str(), when)) formatTimeOfDay(when, at, sizeof(at));
    const char* what = latest.label[0] ? latest.label : (latest.kind == clockcore::KindTimer ? "TIMER" : "ALARM");
    std::snprintf(missed_, sizeof(missed_), "%u MISSED: %s %s", static_cast<unsigned>(s.missedCount), what, at);
    m.missed = missed_;
  }
}

clockui::TimerModel ClockActivity::timerModel() {
  clockui::TimerModel m;
  const clockcore::State& s = clockring::state();
  formatDuration(s.lastDurationSec, setText_, sizeof(setText_));
  m.setText = setText_;
  const int64_t now = clockring::nowUtc();
  uint8_t used = 0;
  for (uint8_t i = 0; i < clockcore::kMaxTimers; ++i) {
    const clockcore::Timer& t = s.timers[i];
    if (!t.used) continue;
    formatDuration(t.endUtc - now, remaining_[used], sizeof(remaining_[used]));
    m.running[used].label = t.label[0] ? t.label : "TIMER";
    m.running[used].remaining = remaining_[used];
    ++used;
  }
  m.runningCount = used;
  m.canStart = used < clockcore::kMaxTimers && s.lastDurationSec > 0;
  return m;
}

// "07:30  WEEKDAYS": the row's time and which days it rings.
static void daysText(const uint8_t days, char* out, const size_t size) {
  constexpr uint8_t kWeekdayBits = 0x3E;
  constexpr uint8_t kWeekendBits = 0x41;
  if (days == 0) {
    std::snprintf(out, size, "ONCE");
  } else if (days == 0x7F) {
    std::snprintf(out, size, "DAILY");
  } else if (days == kWeekdayBits) {
    std::snprintf(out, size, "WEEKDAYS");
  } else if (days == kWeekendBits) {
    std::snprintf(out, size, "WEEKENDS");
  } else {
    static constexpr char kLetters[] = "SMTWTFS";
    size_t n = 0;
    for (int d = 0; d < 7 && n + 1 < size; ++d) {
      if (days & (1u << d)) out[n++] = kLetters[d];
    }
    out[n] = '\0';
  }
}

clockui::AlarmsModel ClockActivity::alarmsModel() {
  clockui::AlarmsModel m;
  const clockcore::State& s = clockring::state();
  for (const auto& a : s.alarms) {
    if (!a.used || m.count >= clockcore::kMaxAlarms) continue;
    struct tm at{};
    at.tm_hour = a.hour;
    at.tm_min = a.minute;
    char clock[16];
    formatTimeOfDay(at, clock, sizeof(clock));
    char days[12];
    daysText(a.days, days, sizeof(days));
    std::snprintf(alarmRows_[m.count], kTextMax, "%s  %s", clock, days);
    m.rows[m.count].text = alarmRows_[m.count];
    m.rows[m.count].enabled = a.enabled;
    ++m.count;
  }
  m.canAdd = m.count < clockcore::kMaxAlarms;
  return m;
}

// Whole seconds: e-ink cannot show tenths usefully.
clockui::StopwatchModel ClockActivity::stopwatchModel() {
  clockui::StopwatchModel m;
  const clockcore::Stopwatch& w = clockring::state().stopwatch;
  const int64_t elapsed = clockcore::stopwatchElapsedMs(w, clockring::nowMs());
  formatDuration(elapsed / 1000, elapsed_, sizeof(elapsed_));
  m.elapsed = elapsed_;
  m.running = w.running;
  for (int i = 0; i < clockui::kLapsShown && i < w.lapCount; ++i) {
    const int lap = w.lapCount - 1 - i;
    char at[16];
    formatDuration(w.laps[lap] / 1000, at, sizeof(at));
    std::snprintf(laps_[i], kTextMax, "LAP %d  %s", lap + 1, at);
    m.laps[i] = laps_[i];
    ++m.lapCount;
  }
  m.canLap = w.running && w.lapCount < clockcore::kMaxLaps;
  m.canReset = !w.running && (elapsed > 0 || w.lapCount > 0);
  return m;
}

clockui::ZonePickerModel ClockActivity::zonePickerModel() {
  clockui::ZonePickerModel m;
  const clockcore::State& s = clockring::state();
  const TimezoneInfo* table = timezones::table();
  const int first = zonePage_ * clockui::kZoneRowsPerPage;
  for (int i = 0; i < clockui::kZoneRowsPerPage && first + i < static_cast<int>(timezones::count()); ++i) {
    const char* name = table[first + i].name;
    m.names[i] = name;
    for (uint8_t z = 0; z < s.zoneCount; ++z) m.chosen[i] = m.chosen[i] || std::strcmp(s.zones[z], name) == 0;
    ++m.count;
  }
  std::snprintf(zonePageLabel_, sizeof(zonePageLabel_), "%d/%d", zonePage_ + 1, zonePageCount());
  m.pageLabel = zonePageLabel_;
  return m;
}

clockui::SetTimeModel ClockActivity::setTimeModel() {
  static constexpr const char* kMonthShort[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                                "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  clockui::SetTimeModel m;
  std::snprintf(setValues_[0], sizeof(setValues_[0]), "%d", setTime_.year);
  std::snprintf(setValues_[1], sizeof(setValues_[1]), "%s", kMonthShort[(setTime_.month + 11) % 12]);
  std::snprintf(setValues_[2], sizeof(setValues_[2]), "%d", setTime_.day);
  std::snprintf(setValues_[3], sizeof(setValues_[3]), "%02d", setTime_.hour);
  std::snprintf(setValues_[4], sizeof(setValues_[4]), "%02d", setTime_.minute);
  for (int i = 0; i < clockcore::kFieldCount; ++i) m.values[i] = setValues_[i];
  return m;
}

clockui::AlarmEditModel ClockActivity::alarmEditModel() {
  clockui::AlarmEditModel m;
  struct tm at{};
  at.tm_hour = draft_.hour;
  at.tm_min = draft_.minute;
  formatTimeOfDay(at, time_, sizeof(time_));
  m.time = time_;
  for (int d = 0; d < 7; ++d) m.days[d] = (draft_.days & (1u << d)) != 0;
  m.label = draft_.label[0] ? draft_.label : nullptr;
  m.canDelete = draftSlot_ >= 0;
  return m;
}

void ClockActivity::render(RenderLock&&) {
  lastShownSecond_ = clockring::nowUtc();
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, appFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  if (mode_ != Mode::Sections) {
    if (mode_ == Mode::ZonePicker) clockui::buildZonePicker(screen, zonePickerModel());
    if (mode_ == Mode::SetTime) clockui::buildSetTime(screen, setTimeModel());
    if (mode_ == Mode::AlarmEdit) clockui::buildAlarmEdit(screen, alarmEditModel());
    interactionsReady_ = true;
    toybox::reportOverflow(interactions_, "Clock");
    renderer.displayBuffer();
    return;
  }

  const fui::Rect body = clockui::buildChrome(screen, section_);
  switch (section_) {
    case clockui::Section::Clock:
      clockui::buildClock(screen, body, clockModel_);
      break;
    case clockui::Section::Timer:
      clockui::buildTimer(screen, body, timerModel());
      break;
    case clockui::Section::Alarms:
      clockui::buildAlarms(screen, body, alarmsModel());
      break;
    case clockui::Section::Stopwatch:
      clockui::buildStopwatch(screen, body, stopwatchModel());
      break;
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Clock");
  renderer.displayBuffer();
}
