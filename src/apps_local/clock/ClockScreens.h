#pragma once

// The Clock app's screens. Freestanding builders in the ReadingStatsScreens
// mould: a model in, a drawn frame out, no renderer and no Activity, so
// host-tests/clock can assert what they drew and what they made tappable.

#include <cstdint>

#include "../ui/ToyboxScreen.h"
#include "ClockCore.h"

namespace clockui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionSnooze = 600,
  ActionDismiss = 601,
  ActionSection0 = 610,  // ..613, one per Section
  ActionAddZone = 620,
  ActionSetTime = 621,
  ActionClearMissed = 622,
  ActionPlus1 = 630,
  ActionPlus5 = 631,
  ActionPlus10 = 632,
  ActionReset = 633,
  ActionStart = 634,
  ActionCancelTimer0 = 640,  // ..643, one per running timer row
  ActionAddAlarm = 650,
  ActionAlarmToggle0 = 651,  // ..658, one per alarm row
  ActionAlarmEdit0 = 660,    // ..667, one per alarm row
  ActionStartStop = 670,
  ActionLap = 671,
  ActionWatchReset = 672,
  ActionZoneDone = 679,
  ActionZoneRow0 = 680,   // ..688, one per picker row
  ActionStepDown0 = 690,  // ..694, one per clockcore::Field
  ActionStepUp0 = 695,    // ..699
  ActionSaveTime = 700,
  ActionHourDown = 710,
  ActionHourUp = 711,
  ActionMinuteDown = 712,
  ActionMinuteUp = 713,
  ActionMinuteDown5 = 714,
  ActionMinuteUp5 = 715,
  ActionDay0 = 720,  // ..726, Sunday first
  ActionLabel = 730,
  ActionSaveAlarm = 731,
  ActionDeleteAlarm = 732,
};

enum class Section : uint8_t { Clock, Alarms, Timer, Stopwatch };
constexpr int kSectionCount = 4;

// The app's chrome: the header band, and under it a strip of four tabs, the
// open section's filled. Returns the rect left for the section's content.
fui::Rect buildChrome(toybox::Screen& screen, Section section);

// --- Clock: the local time large, a few other zones under it ---------------
struct ZoneRow {
  const char* city = nullptr;
  const char* time = nullptr;  // "21:42 +1"
};
struct ClockModel {
  bool clockSet = true;
  const char* time = nullptr;
  const char* date = nullptr;
  ZoneRow zones[clockcore::kMaxZones];
  uint8_t zoneCount = 0;
  bool canAddZone = true;
  // "2 MISSED: TEA 07:12", over everything else until it is cleared.
  const char* missed = nullptr;
};
void buildClock(toybox::Screen& screen, const fui::Rect& body, const ClockModel& model);

// --- Timer: the duration to start, the steps, and what is running ----------
struct RunningTimer {
  const char* label = nullptr;
  const char* remaining = nullptr;
};
struct TimerModel {
  const char* setText = nullptr;
  RunningTimer running[clockcore::kMaxTimers];
  uint8_t runningCount = 0;
  bool canStart = true;
};
void buildTimer(toybox::Screen& screen, const fui::Rect& body, const TimerModel& model);

// --- Alarms: one row each, the row opens its editor, the chip turns it on --
struct AlarmRow {
  const char* text = nullptr;  // "07:30  WEEKDAYS"
  bool enabled = false;
};
struct AlarmsModel {
  AlarmRow rows[clockcore::kMaxAlarms];
  uint8_t count = 0;
  bool canAdd = true;
};
void buildAlarms(toybox::Screen& screen, const fui::Rect& body, const AlarmsModel& model);

// --- Stopwatch: the time large, the three controls, the latest laps --------
constexpr int kLapsShown = 5;
struct StopwatchModel {
  const char* elapsed = nullptr;
  bool running = false;
  const char* laps[kLapsShown] = {};  // newest first
  uint8_t lapCount = 0;
  bool canLap = false;
  bool canReset = false;
};
void buildStopwatch(toybox::Screen& screen, const fui::Rect& body, const StopwatchModel& model);

// --- The zone picker: a page of the timezone table, the chosen ones filled --
constexpr int kZoneRowsPerPage = 9;
struct ZonePickerModel {
  const char* names[kZoneRowsPerPage] = {};
  bool chosen[kZoneRowsPerPage] = {};
  uint8_t count = 0;
  const char* pageLabel = nullptr;  // "2/12"
};
void buildZonePicker(toybox::Screen& screen, const ZonePickerModel& model);

// --- Set time: five steppers in the device's zone, and SAVE ---------------
struct SetTimeModel {
  const char* values[clockcore::kFieldCount] = {};  // "2026" "SEP" "30" "23" "59"
};
void buildSetTime(toybox::Screen& screen, const SetTimeModel& model);

// --- The alarm editor -------------------------------------------------------
struct AlarmEditModel {
  const char* time = nullptr;   // "07:30" / "7:30 AM"
  bool days[7] = {};            // Sunday first
  const char* label = nullptr;  // nullptr: none yet
  bool canDelete = false;       // an existing alarm, not a new one
};
void buildAlarmEdit(toybox::Screen& screen, const AlarmEditModel& model);

// The ring: what is ringing, one line each, the time now, and the two answers.
constexpr int kMaxRingLines = 4;
struct RingModel {
  const char* lines[kMaxRingLines] = {};
  uint8_t count = 0;
  const char* nowText = nullptr;
};

void buildRing(toybox::Screen& screen, const RingModel& model);

}  // namespace clockui
