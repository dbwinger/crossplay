// The Clock app's screens, built against the real Jersey cuts: what each one
// draws, what it makes tappable, and that nothing it says is cut short.

#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/ui/fonts/toybox_10.h"
#include "../../src/apps_local/ui/fonts/toybox_20.h"
#include "../../src/apps_local/ui/fonts/toybox_30.h"
#include "../../src/apps_local/ui/fonts/toybox_44.h"
#include "../fittedtitle/real_target.h"
#include "ClockScreens.h"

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

// The faces each activity binds: the ring keeps Toybox's default, the app
// binds clockui::kFaces (UI cut small, large cut body, display cut title).
const fitted::Faces kRingFaces{&toybox_10, &toybox_20, &toybox_30};
const fitted::Faces kAppFaces{&toybox_20, &toybox_44, &toybox_30};

// One screen, drawn: the text it set and the table it registered.
struct Built {
  explicit Built(const fitted::Faces& faces = kRingFaces) : target(faces) {}
  fitted::RealTarget target;
  toybox::Interactions interactions;
  fui::InputSnapshot noInput{};

  const fui::Interaction* find(const fui::ActionId action) const {
    for (size_t i = 0; i < interactions.count(); ++i) {
      if (interactions.data()[i].action == action) return &interactions.data()[i];
    }
    return nullptr;
  }

  // A tap at the middle of the control carrying `action` routes to it.
  bool routes(const fui::ActionId action) {
    const fui::Interaction* hit = find(action);
    if (!hit) return false;
    fui::InputSnapshot input;
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(hit->rect.x + hit->rect.width / 2);
    input.touchY = static_cast<int16_t>(hit->rect.y + hit->rect.height / 2);
    return interactions.route(input).action == action;
  }

  bool drew(const char* text) const {
    for (const fitted::TextRun& run : target.texts) {
      if (run.drawn.find(text) != std::string::npos) return true;
    }
    return false;
  }

  void noneCut(const char* where) const {
    for (const fitted::TextRun& run : target.texts) {
      check(!run.cut(), std::string(where) + " cuts \"" + run.asked + "\"");
    }
  }
};

void testRingScreenRoutesSnoozeAndDismiss() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  clockui::RingModel model;
  model.lines[0] = "TEA  TIMER";
  model.lines[1] = "07:30  WAKE UP";
  model.count = 2;
  model.nowText = "07:30";
  clockui::buildRing(screen, model);
  check(b.routes(clockui::ActionSnooze), "ring: SNOOZE is tappable");
  check(b.routes(clockui::ActionDismiss), "ring: DISMISS is tappable");
  check(b.drew("TEA  TIMER"), "ring: the timer's line is drawn");
  check(b.drew("07:30  WAKE UP"), "ring: the alarm's line is drawn");
  b.noneCut("ring");
}

bool inside(const fui::Rect& r, const fui::Rect& box) {
  return r.x >= box.x && r.y >= box.y && r.right() <= box.right() && r.bottom() <= box.bottom();
}

clockui::ClockModel fourZones() {
  clockui::ClockModel m;
  m.clockSet = true;
  m.time = "12:59 PM";
  m.date = "WEDNESDAY 30 SEPTEMBER";
  const char* cities[] = {"BUENOS AIRES", "LOS ANGELES", "ST. JOHN'S", "TOKYO"};
  for (int i = 0; i < clockcore::kMaxZones; ++i) {
    m.zones[i].city = cities[i];
    m.zones[i].time = "11:59 PM -1";
  }
  m.zoneCount = clockcore::kMaxZones;
  m.canAddZone = false;
  return m;
}

void testClockSectionFitsFourZones() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Clock);
  clockui::buildClock(screen, body, fourZones());
  const fui::Rect panel = fui::makeRect(0, 0, 480, 800);
  for (const char* city : {"BUENOS AIRES", "LOS ANGELES", "ST. JOHN'S", "TOKYO"}) {
    check(b.drew(city), std::string("clock: ") + city + " is drawn");
  }
  for (const fitted::TextRun& run : b.target.texts) {
    check(inside(run.rect, panel), "clock: \"" + run.asked + "\" lands on the panel");
  }
  check(b.drew("12:59 PM"), "clock: the local time at its widest is drawn");
  check(b.routes(clockui::ActionSetTime), "clock: SET TIME is reachable with the clock set");
  check(b.find(clockui::ActionAddZone) == nullptr, "clock: ADD ZONE is gone at the cap");
  b.noneCut("clock");
}

void testUntrustedClockShowsSetTime() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Clock);
  clockui::ClockModel m = fourZones();
  m.clockSet = false;
  clockui::buildClock(screen, body, m);
  check(b.drew("TIME NOT SET"), "untrusted: says the time is not set");
  check(b.routes(clockui::ActionSetTime), "untrusted: SET TIME is tappable");
  check(!b.drew("12:59 PM"), "untrusted: no time is shown as if it were right");
  b.noneCut("untrusted clock");
}

clockui::TimerModel timerModel(uint8_t running, bool canStart) {
  clockui::TimerModel m;
  m.setText = "10:00";
  static const char* labels[] = {"TEA", "TIMER", "EGGS", "LAUNDRY"};
  for (uint8_t i = 0; i < running; ++i) {
    m.running[i].label = labels[i];
    m.running[i].remaining = "1:42:07";
  }
  m.runningCount = running;
  m.canStart = canStart;
  return m;
}

void testTimerStartDisabledAtCap() {
  {
    Built b(kAppFaces);
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Timer);
    clockui::buildTimer(screen, body, timerModel(1, true));
    check(b.routes(clockui::ActionStart), "timer: START is tappable under the cap");
    for (fui::ActionId a : {clockui::ActionPlus1, clockui::ActionPlus5, clockui::ActionPlus10, clockui::ActionReset}) {
      check(b.routes(a), "timer: every step is tappable");
    }
    check(b.routes(clockui::ActionCancelTimer0), "timer: a running timer can be canceled");
    b.noneCut("timer");
  }
  {
    Built b(kAppFaces);
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Timer);
    clockui::buildTimer(screen, body, timerModel(clockcore::kMaxTimers, false));
    check(b.find(clockui::ActionStart) == nullptr, "timer: START cannot be tapped at the cap");
    check(b.drew("START"), "timer: but it is still drawn, dithered");
    check(b.routes(static_cast<fui::ActionId>(clockui::ActionCancelTimer0 + clockcore::kMaxTimers - 1)),
          "timer: the last running timer can be canceled");
    const fui::Rect panel = fui::makeRect(0, 0, 480, 800);
    for (const fitted::TextRun& run : b.target.texts) {
      check(inside(run.rect, panel), "timer at the cap: \"" + run.asked + "\" lands on the panel");
    }
    b.noneCut("timer at the cap");
  }
}

void testMissedNoticeShowsAndRoutes() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Clock);
  clockui::ClockModel m = fourZones();
  m.missed = "2 MISSED: TAKE THE BINS OUT 12:59 PM";
  clockui::buildClock(screen, body, m);
  check(b.drew("MISSED"), "missed: the notice is drawn");
  check(b.routes(clockui::ActionClearMissed), "missed: OK clears it");
  check(b.drew("TOKYO"), "missed: the zones still fit under it");
  check(b.routes(clockui::ActionSetTime), "missed: SET TIME still fits under it");
  b.noneCut("missed notice");
}

void testAlarmsListRoutesToggleAndEdit() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Alarms);
  clockui::AlarmsModel m;
  for (int i = 0; i < clockcore::kMaxAlarms; ++i) {
    m.rows[i].text = "12:59 PM  SMTWTF";
    m.rows[i].enabled = (i % 2) == 0;
  }
  m.count = clockcore::kMaxAlarms;
  m.canAdd = false;
  clockui::buildAlarms(screen, body, m);
  check(b.routes(clockui::ActionAlarmToggle0), "alarms: the first toggle routes");
  check(b.routes(static_cast<fui::ActionId>(clockui::ActionAlarmEdit0 + clockcore::kMaxAlarms - 1)),
        "alarms: the last row opens its editor");
  check(b.drew("ON") && b.drew("OFF"), "alarms: both toggle states are drawn");
  check(b.find(clockui::ActionAddAlarm) == nullptr, "alarms: ADD is gone at the cap");
  const fui::Rect panel = fui::makeRect(0, 0, 480, 800);
  for (const fitted::TextRun& run : b.target.texts) {
    check(inside(run.rect, panel), "alarms: \"" + run.asked + "\" lands on the panel");
  }
  check(b.interactions.count() <= toybox::kMaxInteractions, "alarms: within the interaction table");
  b.noneCut("alarms");
}

void testAlarmsEmptyOffersAdd() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Alarms);
  clockui::AlarmsModel m;
  clockui::buildAlarms(screen, body, m);
  check(b.routes(clockui::ActionAddAlarm), "no alarms: ADD ALARM is tappable");
  check(b.drew("NO ALARMS"), "no alarms: says so");
  b.noneCut("no alarms");
}

void testStopwatchLapDisabledAtCap() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect body = clockui::buildChrome(screen, clockui::Section::Stopwatch);
  clockui::StopwatchModel m;
  m.elapsed = "23:59:59";
  m.running = true;
  static const char* laps[] = {"LAP 10  23:59:59", "LAP 9  23:00:01", "LAP 8  1:00:00", "LAP 7  0:59", "LAP 6  0:30"};
  for (int i = 0; i < 5; ++i) m.laps[i] = laps[i];
  m.lapCount = 5;
  m.canLap = false;
  clockui::buildStopwatch(screen, body, m);
  check(b.find(clockui::ActionLap) == nullptr, "stopwatch: LAP cannot be tapped at the cap");
  check(b.drew("LAP"), "stopwatch: but it is drawn");
  check(b.routes(clockui::ActionStartStop) && b.drew("STOP"), "stopwatch: running, it offers STOP");
  check(b.drew("LAP 6  0:30"), "stopwatch: the fifth lap fits");
  b.noneCut("stopwatch");
}

void testZonePickerFitsLongestNames() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  clockui::ZonePickerModel m;
  const char* names[] = {"Singapore / Manila / Kuala Lumpur", "Berlin / Paris / Madrid / Rome",
                         "China / Hong Kong / Taipei", "UTC", "St. John's"};
  for (int i = 0; i < 5; ++i) {
    m.names[i] = names[i];
    m.chosen[i] = i == 1;
  }
  m.count = 5;
  m.pageLabel = "11/11";
  clockui::buildZonePicker(screen, m);
  check(b.drew("Singapore"), "zones: the longest name keeps its first city");
  check(b.drew("UTC"), "zones: a short name is drawn whole");
  check(b.routes(clockui::ActionZoneRow0), "zones: a row routes");
  check(b.routes(static_cast<fui::ActionId>(clockui::ActionZoneRow0 + 4)), "zones: the last row routes");
  check(b.routes(clockui::ActionZoneDone), "zones: DONE routes");
  b.noneCut("zone picker");
}

void testSetTimeRoutesEveryStepper() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  clockui::SetTimeModel m;
  const char* values[] = {"2026", "SEP", "30", "23", "59"};
  for (int i = 0; i < clockcore::kFieldCount; ++i) m.values[i] = values[i];
  clockui::buildSetTime(screen, m);
  for (int i = 0; i < clockcore::kFieldCount; ++i) {
    check(b.routes(static_cast<fui::ActionId>(clockui::ActionStepDown0 + i)), "set time: every - routes");
    check(b.routes(static_cast<fui::ActionId>(clockui::ActionStepUp0 + i)), "set time: every + routes");
  }
  check(b.routes(clockui::ActionSaveTime), "set time: SAVE routes");
  check(b.drew("SEP") && b.drew("2026"), "set time: the values are drawn");
  b.noneCut("set time");
}

void testAlarmEditRoutesLabelSaveDelete() {
  Built b(kAppFaces);
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  clockui::AlarmEditModel m;
  m.time = "12:55 PM";
  for (int d = 0; d < 7; ++d) m.days[d] = d % 2 == 0;
  m.label = "TAKE THE BINS OUT NOW";
  m.canDelete = true;
  clockui::buildAlarmEdit(screen, m);
  check(b.routes(clockui::ActionHourDown) && b.routes(clockui::ActionHourUp), "alarm edit: the hour steps");
  check(b.routes(clockui::ActionMinuteDown) && b.routes(clockui::ActionMinuteUp), "alarm edit: the minute steps");
  check(b.routes(clockui::ActionMinuteDown5) && b.routes(clockui::ActionMinuteUp5), "alarm edit: and steps by five");
  for (int d = 0; d < 7; ++d) {
    check(b.routes(static_cast<fui::ActionId>(clockui::ActionDay0 + d)), "alarm edit: every day toggles");
  }
  check(b.routes(clockui::ActionLabel), "alarm edit: LABEL opens the keyboard");
  check(b.routes(clockui::ActionSaveAlarm), "alarm edit: SAVE routes");
  check(b.routes(clockui::ActionDeleteAlarm), "alarm edit: DELETE routes on an existing alarm");
  check(b.interactions.count() <= toybox::kMaxInteractions, "alarm edit: within the interaction table");
  b.noneCut("alarm edit");

  Built fresh(kAppFaces);
  toybox::Frame frame2(fresh.target, device(), fresh.noInput, fresh.interactions);
  toybox::Screen screen2(frame2);
  m.canDelete = false;
  m.label = nullptr;
  for (int d = 0; d < 7; ++d) m.days[d] = false;
  clockui::buildAlarmEdit(screen2, m);
  check(fresh.find(clockui::ActionDeleteAlarm) == nullptr, "alarm edit: a new alarm has no DELETE");
  check(fresh.drew("ONCE"), "alarm edit: no days set reads as ringing once");
}

}  // namespace

int main() {
  testSetTimeRoutesEveryStepper();
  testAlarmEditRoutesLabelSaveDelete();
  testMissedNoticeShowsAndRoutes();
  testAlarmsListRoutesToggleAndEdit();
  testAlarmsEmptyOffersAdd();
  testStopwatchLapDisabledAtCap();
  testZonePickerFitsLongestNames();
  testClockSectionFitsFourZones();
  testUntrustedClockShowsSetTime();
  testTimerStartDisabledAtCap();
  testRingScreenRoutesSnoozeAndDismiss();
  std::printf("%s  clockscreens: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
