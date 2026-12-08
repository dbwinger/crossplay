#pragma once

// CLOCK, in the Apps folder, on boards with a buzzer: a clock with other
// zones, alarms, timers and a stopwatch. See docs/apps/clock.md.
//
// The schedule itself lives in clockring::, which outlives this activity: it
// is what rings while a book is open or the device is asleep. This activity
// only shows it and edits it.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "ClockCore.h"
#include "ClockScreens.h"

class ClockActivity final : public Activity {
 public:
  ClockActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Clock", renderer, mappedInput) {}
  ~ClockActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int kTextMax = 32;
  static constexpr uint32_t kMaxDurationSec = 24 * 3600 - 1;

  enum class Mode : uint8_t { Sections, ZonePicker, SetTime, AlarmEdit };

  void show(clockui::Section section);
  void openZonePicker();
  void stepZonePage(int delta);
  void toggleZone(int row);
  void toggleAlarm(int row);
  void stopwatchAction(freeink::ui::ActionId action);
  void openSetTime();
  void saveTime();
  void openAlarmEditor(int row);  // -1: a new alarm
  void editAlarm(freeink::ui::ActionId action);
  void askLabel();
  void saveAlarm();
  void deleteAlarm();
  void onAction(freeink::ui::ActionId action);
  void addToDuration(uint32_t seconds);
  void startTimer();
  void cancelTimerRow(int row);
  // Repaints on the second or the minute that the open section shows.
  bool dueForRepaint();

  // Built on the main task, never in render(): it swaps TZ for each other
  // zone, and render() runs on another core while clockring reads TZ here.
  void refreshClockModel();
  clockui::TimerModel timerModel();
  clockui::AlarmsModel alarmsModel();
  clockui::StopwatchModel stopwatchModel();
  clockui::ZonePickerModel zonePickerModel();
  clockui::SetTimeModel setTimeModel();
  clockui::AlarmEditModel alarmEditModel();
  int zonePageCount() const;

  clockui::Section section_ = clockui::Section::Clock;
  Mode mode_ = Mode::Sections;
  int zonePage_ = 0;
  clockcore::Civil setTime_;
  clockcore::Alarm draft_;
  int draftSlot_ = -1;  // the alarm slot being edited; -1 for a new one
  int64_t lastShownSecond_ = 0;
  int64_t clockModelAt_ = 0;
  clockui::ClockModel clockModel_;

  char time_[kTextMax] = {};
  char date_[kTextMax] = {};
  char cities_[clockcore::kMaxZones][kTextMax] = {};
  char zoneTimes_[clockcore::kMaxZones][kTextMax] = {};
  char setText_[16] = {};
  char remaining_[clockcore::kMaxTimers][16] = {};
  char missed_[64] = {};
  char alarmRows_[clockcore::kMaxAlarms][kTextMax] = {};
  char elapsed_[16] = {};
  char laps_[clockui::kLapsShown][kTextMax] = {};
  char zonePageLabel_[8] = {};
  char setValues_[clockcore::kFieldCount][8] = {};

  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
