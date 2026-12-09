#pragma once

// CAMP TO EMPIRE's screens other than the map itself: the city's chrome, the
// Build list, Stats, the sheet a tapped building opens, and notices. Free
// functions over plain models, as docs/building-apps.md asks; the activity
// fills the models and draws the map into the rect buildCity() returns.
//
// Bind empireui::kFaces (EmpireActivity.cpp): buttons and notes in the
// button cut, names in the UI cut.

#include <cstdint>

#include "../ui/ToyboxScreen.h"

namespace freeink {
struct Icon;
}

namespace empireui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  kBuild = 900,
  kStats = 901,
  kStudy = 902,
  kCancel = 903,
  kOk = 904,
  kRepair = 905,
  kMove = 906,
  kPanLeft = 910,
  kPanRight = 911,
  kPanUp = 912,
  kPanDown = 913,
  kMore = 907,
  kCollection = 908,
  kRowBase = 950,  // ..959, one per Build row on the page
};

struct CityModel {
  const char* title = nullptr;  // "BRODUUDSKI'S VILLAGE"
  const char* money = nullptr;  // "$2,450"
  const char* population = nullptr;
  const char* level = nullptr;
  const char* next = nullptr;  // "TOWN AT 50", or nullptr at Empire
  // Placing or moving: the building's name. Replaces BUILD/STATS/STUDY with
  // CANCEL and asks for a plot.
  const char* placing = nullptr;
};
// The chrome around the map; returns the map's rect.
fui::Rect buildCity(toybox::Screen& screen, const CityModel& model);
// The four pan arrows on the map's edges. Called after the map is drawn, so
// they sit on top of it.
void buildPanArrows(toybox::Screen& screen, const fui::Rect& map);

constexpr int kMaxBuildRows = 16;
// Two columns of five: a row holds a name, a price and a note on two lines.
constexpr int kRowsPerPage = 10;
struct BuildRow {
  const char* name = nullptr;
  const char* price = nullptr;
  const char* note = nullptr;  // what it gives, or why it cannot be built
  const freeink::Icon* picture = nullptr;
  bool enabled = false;
};
struct BuildListModel {
  const BuildRow* rows = nullptr;  // this page's
  int count = 0;
  const char* money = nullptr;
  const char* page = nullptr;  // "1/2", or nullptr when there is one page
};
void buildBuildList(toybox::Screen& screen, const BuildListModel& model);

struct StatsModel {
  struct Row {
    const char* label = nullptr;
    const char* value = nullptr;
  };
  struct Badge {
    const char* name = nullptr;
    bool lit = false;
  };
  Row rows[10];
  int rowCount = 0;
  Badge badges[4];
  int badgeCount = 0;
};
void buildStats(toybox::Screen& screen, const StatsModel& model);

// The sixteen kinds of shop and restaurant: named once found, blank till then.
struct CollectionModel {
  struct Kind {
    const char* name = nullptr;
    bool found = false;
  };
  Kind shops[8];
  Kind restaurants[8];
};
void buildCollection(toybox::Screen& screen, const CollectionModel& model);

struct SheetModel {
  const char* name = nullptr;
  const char* status = nullptr;  // "DAMAGED BY FIRE", "7 OF 12 PEOPLE"
  bool canRepair = false;
  const char* repairLabel = nullptr;  // "REPAIR $300"
  bool canMove = false;
  const freeink::Icon* picture = nullptr;  // the building, drawn large
};
void buildSheet(toybox::Screen& screen, const SheetModel& model);

struct NoticeModel {
  const char* headline = nullptr;
  const char* body = nullptr;
};
void buildNotice(toybox::Screen& screen, const NoticeModel& model);

}  // namespace empireui
