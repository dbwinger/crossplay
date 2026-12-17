#pragma once

// The ring: pushed over whatever is open when a timer or alarm comes due, or
// booted straight into by a timer wake. Beeps until it is answered, or gives
// up after a minute and records the ring as missed.
//
// Answering pops back to the screen underneath, so a book or a game is where
// it was. A ring that started on a timer wake has nothing underneath: it asks
// for sleep instead, through clockring::requestSleep().

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "../calendar/CalendarCore.h"
#include "ClockCore.h"
#include "ClockScreens.h"

class ClockRingActivity final : public Activity {
 public:
  static constexpr const char* kName = "ClockRing";

  ClockRingActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromTimerWake)
      : Activity(kName, renderer, mappedInput), fromTimerWake_(fromTimerWake) {}
  ~ClockRingActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromTimerWake);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return !answered_; }

 private:
  static constexpr int kMaxItems = 8;
  static constexpr int kLineMax = 40;

  void refreshDue();
  void answer(bool snooze);
  void finishRing();
  void driveBuzzer();

  const bool fromTimerWake_;
  bool answered_ = false;
  int64_t ringStartUtc_ = 0;
  unsigned long ringStartMs_ = 0;
  unsigned long lastRefreshMs_ = 0;
  bool toneOn_ = false;

  clockcore::DueItem items_[kMaxItems];
  uint8_t itemCount_ = 0;
  // CALENDAR's alerts ringing on the same screen.
  calcore::DueRef calItems_[kMaxItems];
  uint8_t calCount_ = 0;
  char lines_[clockui::kMaxRingLines][kLineMax] = {};
  char now_[12] = {};

  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
