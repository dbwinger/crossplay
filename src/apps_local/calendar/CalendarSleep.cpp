#include "CalendarSleep.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>

#include "../../CrossPointSettings.h"
#include "../../components/themes/BaseTheme.h"  // Rect, which ToyboxTheme.h uses and does not include
#include "../clock/ClockRing.h"
#include "../live/LiveStore.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxScreen.h"
#include "../ui/ToyboxTheme.h"
#include "../wallet/WalletCore.h"
#include "CalendarModels.h"
#include "CalendarRing.h"
#include "CalendarScreens.h"

namespace fui = freeink::ui;

namespace calendar {
namespace {

constexpr const char* kWeekdayNames[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
constexpr const char* kMonthNames[] = {"JANUARY", "FEBRUARY", "MARCH",     "APRIL",   "MAY",      "JUNE",
                                       "JULY",    "AUGUST",   "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};

uint8_t modeToRestore(const int previousMode) {
  if (previousMode >= 0 && previousMode < CrossPointSettings::SLEEP_SCREEN_MODE_COUNT &&
      previousMode != CrossPointSettings::SLEEP_SCREEN_MODE::AGENDA) {
    return static_cast<uint8_t>(previousMode);
  }
  return static_cast<uint8_t>(CrossPointSettings::SLEEP_SCREEN_MODE::DARK);
}

}  // namespace

bool readAsleep(AsleepChoice& out) {
  HalFile file;
  if (!Storage.openFileForRead("CALENDAR", kAsleepFile, file)) return false;
  char buf[32];
  const int read = file.read(buf, sizeof(buf) - 1);
  if (read <= 0) return false;
  buf[read] = '\0';
  return std::sscanf(buf, "%d %d", &out.previousMode, &out.previousQuickResume) == 2;
}

bool writeAsleep(const AsleepChoice& choice) {
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile file;
  if (!Storage.openFileForWrite("CALENDAR", kAsleepFile, file)) {
    LOG_ERR("CALENDAR", "could not write %s", kAsleepFile);
    return false;
  }
  char text[32];
  const int n = std::snprintf(text, sizeof(text), "%d %d\n", choice.previousMode, choice.previousQuickResume);
  return file.write(reinterpret_cast<const uint8_t*>(text), static_cast<size_t>(n)) == static_cast<size_t>(n);
}

void clearAsleep() { Storage.remove(kAsleepFile); }

bool agendaOn() { return SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::AGENDA; }

bool setAgenda(const bool on) {
  if (on == agendaOn()) return true;
  if (!on) {
    AsleepChoice choice;
    readAsleep(choice);
    clearAsleep();
    SETTINGS.sleepScreen = modeToRestore(choice.previousMode);
    if (choice.previousQuickResume == 1) {
      SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT;
    } else if (choice.previousQuickResume == 0) {
      SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_NEVER;
    }
    SETTINGS.saveToFile();
    LOG_INF("CALENDAR", "Agenda off; sleep screen mode back to %d", SETTINGS.sleepScreen);
    return true;
  }
  AsleepChoice choice;
  choice.previousMode = SETTINGS.sleepScreen;
  choice.previousQuickResume = SETTINGS.quickResumeSleepScreen;
  if (!writeAsleep(choice)) return false;
  SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::AGENDA;
  // Quick resume on an idle sleep skips the sleep screen entirely, so the
  // agenda would never appear on the ordinary sleep; NOTES makes the same trade.
  SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_NEVER;
  SETTINGS.saveToFile();
  // Live and the Agenda both own the sleep screen; left on, Live would go on
  // waking the device for pictures the agenda hides. The pairing is kept.
  live::State liveState;
  if (live::load(liveState) && liveState.on) {
    liveState.on = false;
    live::save(liveState);
    LOG_INF("CALENDAR", "the Agenda is on the sleep screen, so Live is off; its pairing is kept");
  }
  LOG_INF("CALENDAR", "Agenda on (replaced sleep screen mode %d)", choice.previousMode);
  return true;
}

bool drawAsleep(GfxRenderer& renderer) {
  if (!calring::loaded() || !clockring::clockTrusted()) {
    LOG_INF("CALENDAR", "sleep screen: no calendar or no clock; the default screen instead");
    return false;
  }
  const int32_t today = calring::today();
  // ~5KB of rows and working space: heap for one draw, not the sleep task's
  // stack.
  auto rows = makeUniqueNoThrow<calui::DayRows>();
  auto model = makeUniqueNoThrow<calui::AgendaModel>();
  if (!rows || !model) {
    LOG_ERR("CALENDAR", "OOM: the agenda's rows");
    return false;
  }
  const calcore::State& s = calring::state();
  calui::fillDay(s, today, today, true, SETTINGS.clockFormat == 1, *rows);

  int year = 0;
  int month = 0;
  int dayOfMonth = 0;
  calcore::civilOf(today, year, month, dayOfMonth);
  char date[32];
  std::snprintf(date, sizeof(date), "%d %s %d", dayOfMonth, kMonthNames[month - 1], year);
  char earned[48] = "";
  if (rows->dailyDue > 0) {
    const int money = rows->dailyTicked * wallet::kDailyTaskPay + rows->oneOffsDone * wallet::kOneOffTaskPay +
                      (s.bonusDay == today ? wallet::kDailyBonus : 0);
    std::snprintf(earned, sizeof(earned), "%u/%u DONE  $%d TODAY", rows->dailyTicked, rows->dailyDue, money);
  }
  model->weekday = kWeekdayNames[calcore::weekday(today)];
  model->date = date;
  model->earned = earned[0] != '\0' ? earned : nullptr;
  for (uint8_t i = 0; i < rows->count; ++i) model->rows[i] = rows->rows[i];
  model->count = rows->count;

  toybox::ensureFonts(renderer);
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::proseMenuFaces());
  const fui::InputSnapshot noInput{};
  toybox::Interactions interactions;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen screen(frame);
  calui::buildAgenda(screen, *model);
  calring::agendaDrawn(today);
  LOG_INF("CALENDAR", "sleep screen: the agenda for day %ld, %u row(s)", static_cast<long>(today), rows->count);
  return true;
}

}  // namespace calendar
