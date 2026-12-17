#include "ClockRingActivity.h"

#include <Arduino.h>
#include <HalBuzzer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "../../CrossPointSettings.h"
#include "../../components/themes/BaseTheme.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "../calendar/CalendarRing.h"
#include "ClockRing.h"
#include "ClockZone.h"

namespace fui = freeink::ui;

namespace {

constexpr uint32_t kBeepHz = 2000;
// Four 100 ms beeps 100 ms apart, then 600 ms of quiet: a 1400 ms cycle.
constexpr unsigned long kCycleMs = 1400;
constexpr unsigned long kBurstMs = 800;
constexpr unsigned long kBeepMs = 100;
constexpr unsigned long kRefreshMs = 1000;

bool beepPhase(const unsigned long sinceStartMs) {
  const unsigned long inCycle = sinceStartMs % kCycleMs;
  return inCycle < kBurstMs && (inCycle % (kBeepMs * 2)) < kBeepMs;
}

void formatClock(const int64_t utc, char* out, const size_t size) {
  struct tm local{};
  if (!clockzone::toLocal(utc, clockring::deviceTz().c_str(), local)) {
    std::snprintf(out, size, "--:--");
    return;
  }
  if (SETTINGS.clockFormat == 1) {
    const int h12 = local.tm_hour % 12 == 0 ? 12 : local.tm_hour % 12;
    std::snprintf(out, size, "%d:%02d %s", h12, local.tm_min, local.tm_hour < 12 ? "AM" : "PM");
  } else {
    std::snprintf(out, size, "%02d:%02d", local.tm_hour, local.tm_min);
  }
}

}  // namespace

std::unique_ptr<Activity> ClockRingActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                    const bool fromTimerWake) {
  return makeUniqueNoThrow<ClockRingActivity>(renderer, mappedInput, fromTimerWake);
}

void ClockRingActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  if (!HalBuzzer::begin()) LOG_INF("CLOCK", "no buzzer on this board: ringing silently");
  ringStartUtc_ = clockring::nowUtc();
  ringStartMs_ = millis();
  lastRefreshMs_ = ringStartMs_;
  refreshDue();
  requestUpdate();
}

void ClockRingActivity::onExit() {
  HalBuzzer::off();
  toneOn_ = false;
  Activity::onExit();
}

// What is ringing, re-asked every second, so a snooze that runs out while this
// screen is up joins it rather than waiting for the next one.
void ClockRingActivity::refreshDue() {
  const int64_t now = clockring::nowUtc();
  const uint8_t before = itemCount_ + calCount_;
  itemCount_ = clockcore::collectDue(clockring::state(), now, clockring::deviceTz().c_str(), clockring::clockTrusted(),
                                     items_, kMaxItems);
  calCount_ = calring::collectDue(calItems_, static_cast<uint8_t>(kMaxItems - itemCount_));
  if (itemCount_ + calCount_ == before && now_[0] != '\0') return;

  formatClock(now, now_, sizeof(now_));
  const clockcore::State& s = clockring::state();
  for (uint8_t i = 0; i < clockui::kMaxRingLines; ++i) lines_[i][0] = '\0';
  for (uint8_t i = 0; i < itemCount_ && i < clockui::kMaxRingLines; ++i) {
    const clockcore::DueItem& item = items_[i];
    if (item.kind == clockcore::KindTimer) {
      const clockcore::Timer& t = s.timers[item.index];
      const uint32_t minutes = t.durationSec / 60;
      if (t.label[0] != '\0') {
        std::snprintf(lines_[i], kLineMax, "%s", t.label);
      } else if (minutes > 0) {
        std::snprintf(lines_[i], kLineMax, "%u MIN TIMER", static_cast<unsigned>(minutes));
      } else {
        std::snprintf(lines_[i], kLineMax, "TIMER");
      }
    } else {
      const clockcore::Alarm& a = s.alarms[item.index];
      std::snprintf(lines_[i], kLineMax, "%02u:%02u  %s", a.hour, a.minute, a.label[0] ? a.label : "ALARM");
    }
  }
  const calcore::State& cal = calring::state();
  for (uint8_t i = 0; i < calCount_ && itemCount_ + i < clockui::kMaxRingLines; ++i) {
    char* line = lines_[itemCount_ + i];
    const calcore::DueRef& ref = calItems_[i];
    const char* title = "";
    int minute = calcore::kNoTime;
    for (const calcore::Event& e : cal.events) {
      if (ref.kind == calcore::KindEvent && e.used && e.id == ref.id) {
        title = e.title;
        minute = e.startMin;
      }
    }
    for (const calcore::Reminder& r : cal.reminders) {
      if (ref.kind == calcore::KindReminder && r.used && r.id == ref.id) title = r.title;
    }
    if (minute == calcore::kNoTime) {
      std::snprintf(line, kLineMax, "%s", title);
    } else {
      std::snprintf(line, kLineMax, "%02d:%02d  %s", minute / 60, minute % 60, title);
    }
  }
  interactionsReady_ = false;
  requestUpdate();
}

void ClockRingActivity::driveBuzzer() {
  const bool want = !answered_ && beepPhase(millis() - ringStartMs_);
  if (want == toneOn_) return;
  toneOn_ = want;
  if (want) {
    HalBuzzer::toneOn(kBeepHz);
  } else {
    HalBuzzer::off();
  }
}

void ClockRingActivity::answer(const bool snooze) {
  if (answered_) return;
  clockcore::settle(clockring::edit(), items_, itemCount_, clockring::nowUtc(), snooze, clockring::clockTrusted());
  clockring::commit();
  calring::settle(calItems_, calCount_, snooze);
  LOG_INF("CLOCK", "%s %u ring item(s)", snooze ? "snoozed" : "dismissed",
          static_cast<unsigned>(itemCount_ + calCount_));
  finishRing();
}

void ClockRingActivity::finishRing() {
  answered_ = true;
  HalBuzzer::off();
  toneOn_ = false;
  if (fromTimerWake_) {
    clockring::requestSleep();
  } else {
    finish();
  }
}

void ClockRingActivity::loop() {
  if (answered_) return;
  driveBuzzer();

  const unsigned long ms = millis();
  if (ms - ringStartMs_ >= static_cast<unsigned long>(clockcore::kRingGiveUpSec) * 1000UL) {
    clockcore::giveUp(clockring::edit(), items_, itemCount_, ringStartUtc_, clockring::nowUtc(),
                      clockring::deviceTz().c_str(), clockring::clockTrusted());
    clockring::commit();
    calring::giveUp(calItems_, calCount_, ringStartUtc_);
    LOG_INF("CLOCK", "nobody answered: %u ring item(s) missed", static_cast<unsigned>(itemCount_ + calCount_));
    finishRing();
    return;
  }
  if (ms - lastRefreshMs_ >= kRefreshMs) {
    lastRefreshMs_ = ms;
    refreshDue();
    if (itemCount_ + calCount_ == 0) {
      // Answered elsewhere, or the clock moved: nothing left to ring for.
      finishRing();
      return;
    }
  }

  // Any key answers: the side keys snooze, Confirm and Back dismiss. A ring is
  // answered half awake, and a key that did nothing would read as broken.
  if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
      mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    answer(/*snooze=*/true);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    answer(/*snooze=*/false);
    return;
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y) || !interactionsReady_) return;
  fui::InputSnapshot input{};
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(x);
  input.touchY = static_cast<int16_t>(y);
  const fui::ActionEvent action = interactions_.route(input);
  if (action.action == clockui::ActionSnooze) {
    answer(/*snooze=*/true);
  } else if (action.action == clockui::ActionDismiss) {
    answer(/*snooze=*/false);
  }
}

void ClockRingActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  clockui::RingModel model;
  model.nowText = now_;
  for (uint8_t i = 0; i < itemCount_ + calCount_ && i < clockui::kMaxRingLines; ++i) {
    model.lines[model.count++] = lines_[i];
  }
  clockui::buildRing(screen, model);

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Clock ring");
  renderer.displayBuffer();
}
