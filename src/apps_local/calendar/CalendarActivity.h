#pragma once
// CALENDAR, in the Apps folder beside CLOCK: events, reminders, daily tasks
// that pay into CAMP TO EMPIRE, one-off tasks, and an agenda for the sleep
// screen. See docs/apps/calendar.md.
//
// The calendar itself lives in calring::, which outlives this activity: it is
// what CLOCK's ring asks for alerts while a book is open or the device is
// asleep. This activity only shows it and edits it.
#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "CalendarCore.h"
#include "CalendarModels.h"
#include "CalendarScreens.h"

class CalendarActivity final : public Activity {
 public:
  CalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Calendar", renderer, mappedInput) {}
  ~CalendarActivity() override = default;
  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Mode : uint8_t { View, Form, Settings, DailyList, DailyEdit };

  // Models are built here, on the main task, and only drawn in render().
  void refresh();
  void fillView();
  void fillWeek();
  void fillMonth();
  void fillForm();
  void show(Mode mode);
  void onAction(const freeink::ui::ActionEvent& event, int x, int y);
  void step(int delta);

  void tick(uint8_t row);
  void pay(calui::RowKind kind, const calcore::TickResult& result);
  void openRow(uint8_t row);
  void openNewItem();
  void formAction(const freeink::ui::ActionEvent& event);
  void saveForm();
  void deleteFromForm(int16_t which);
  void askTitle(char* into);
  void dailyAction(const freeink::ui::ActionEvent& event);
  void settingsAction(freeink::ui::ActionId action);
  bool commit();

  int32_t today() const;

  Mode mode_ = Mode::View;
  calui::View view_ = calui::View::Day;
  int32_t shownDay_ = 0;
  uint8_t firstRow_ = 0;
  uint8_t shownRows_ = 0;
  const char* notice_ = nullptr;

  // The day's rows and fillDay's working space: ~5KB, allocated once in
  // onEnter rather than on any stack.
  std::unique_ptr<calui::DayRows> rows_;
  calui::DayModel day_;
  calui::WeekModel week_;
  calui::MonthModel month_;
  calui::FormModel form_;
  calui::DailyListModel dailyList_;
  calui::DailyEditModel dailyEdit_;
  calui::SettingsModel settings_;
  char title_[40] = {};
  char weekLabels_[7][12] = {};
  int32_t firstShownDay_ = 0;  // the week's or the grid's first day
  freeink::ui::Rect monthGrid_{};
  freeink::ui::Rect dayBody_{};

  // The item being edited: the kind, its id (0 for a new one) and a draft of
  // each kind, so switching kind on a new item keeps the title and date.
  calui::Kind formKind_ = calui::Kind::Event;
  uint32_t formId_ = 0;
  int32_t formOccurrence_ = 0;  // the day it was opened from, for THIS ONE
  bool askingThisOrAll_ = false;
  calcore::Event event_;
  calcore::Reminder reminder_;
  calcore::OneOff oneOff_;
  calcore::DailyTask daily_;
  uint32_t dailyId_ = 0;
  uint8_t dailyFirst_ = 0;
  uint8_t dailyShown_ = 0;
  char date_[24] = {};
  char time_[12] = {};
  char length_[12] = {};
  char lead_[24] = {};
  char draftTitle_[calcore::kTitleMax] = {};
  char missed_[64] = {};

  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
