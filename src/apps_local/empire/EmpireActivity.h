#pragma once

// CAMP TO EMPIRE, in the Games folder: a city built with the Money LEARN pays
// for right answers. See docs/apps/empire.md and
// docs/superpowers/specs/2026-12-08-camp-to-empire-design.md.
//
// The rules, the map, the events and the save format are freestanding
// (EmpireRules, EmpireMap, EmpireEvents, EmpireStore); this activity loads and
// saves, reads the clock and the wallet, and turns input into those calls.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "../wallet/WalletCore.h"
#include "EmpireRules.h"
#include "EmpireScreens.h"
#include "EmpireStore.h"
#include "EmpireView.h"

class EmpireActivity final : public Activity {
 public:
  EmpireActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Empire", renderer, mappedInput) {}
  ~EmpireActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Mode : uint8_t { City, BuildList, Placing, Moving, Sheet, Stats, Collection, Notice };
  static constexpr int kMaxNotices = 2;
  static constexpr int kText = 48;

  bool loadCity();
  // False, with a notice queued saying why, when the city cannot take Money.
  bool mayChange();
  void saveCity();
  bool reloadWallet();
  void go(Mode mode);
  void onAction(freeink::ui::ActionId action);
  void activateTile(int x, int y);
  void place(int x, int y);
  void moveTo(int x, int y);
  void repair();
  void pan(int dx, int dy);
  void stepFocus(int delta);
  void centerOn(int tx, int ty);
  void queueNotice(const char* headline, const char* body);
  void refreshCity();
  void refreshBuildList();
  void refreshStats();
  void refreshSheet();
  void refreshCollection();
  empire::MapView mapView() const;
  int population() const;
  int32_t bestStreak() const;

  std::unique_ptr<empire::City> city_;
  wallet::Wallet wallet_;
  wallet::Wallet scratch_;  // a wallet being changed; members, too big for the stack
  empirestore::Load load_ = empirestore::Load::Fresh;  // what the card allows; see canChange()
  bool viewDirty_ = false;  // panned since the last save; saved on the way out
  int32_t today_ = -1;

  Mode mode_ = Mode::City;
  empire::Type placing_ = empire::Type::Count;
  int selected_ = -1;  // the building a sheet or a move is about
  int focusX_ = -1;
  int focusY_ = -1;
  empire::Type offered_[empireui::kMaxBuildRows] = {};
  int offeredCount_ = 0;
  int page_ = 0;  // of the Build list
  char pageLabel_[8] = {};

  char title_[kText] = {};
  char money_[24] = {};
  char population_[24] = {};
  char level_[16] = {};
  char next_[24] = {};
  char prompt_[kText] = {};
  char names_[empireui::kMaxBuildRows][24] = {};
  char prices_[empireui::kMaxBuildRows][16] = {};
  char notes_[empireui::kMaxBuildRows][24] = {};
  char statValues_[10][24] = {};
  char sheetName_[24] = {};
  char sheetStatus_[kText] = {};
  char repairLabel_[24] = {};
  char noticeHead_[kMaxNotices][kText] = {};
  char noticeBody_[kMaxNotices][kText] = {};
  int notices_ = 0;

  empireui::CityModel cityModel_;
  empireui::BuildRow rows_[empireui::kMaxBuildRows];
  empireui::StatsModel stats_;
  empireui::SheetModel sheet_;
  empireui::CollectionModel collection_;
  char kindNames_[2 * empire::kKinds][24] = {};

  freeink::ui::Rect mapRect_{};
  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
