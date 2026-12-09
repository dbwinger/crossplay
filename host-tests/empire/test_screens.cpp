// CAMP TO EMPIRE's screens, built against the real Jersey cuts: what each one
// draws, what it makes tappable, and that nothing it says is cut short.

#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/ui/fonts/toybox_14.h"
#include "../../src/apps_local/ui/fonts/toybox_20.h"
#include "../../src/apps_local/ui/fonts/toybox_30.h"
#include "../fittedtitle/real_target.h"
#include "EmpireScreens.h"

static int checks = 0;
static int failures = 0;

static void check(const bool ok, const std::string& what) {
  ++checks;
  if (ok) return;
  ++failures;
  std::printf("  FAIL: %s\n", what.c_str());
}

namespace {

fui::DeviceContext landscape() {
  fui::DeviceContext ctx;
  ctx.width = 800;
  ctx.height = 480;
  ctx.hasTouch = true;
  return ctx;
}

// What EmpireActivity binds: buttons and notes in the button cut, names in the UI cut.
const fitted::Faces kFaces{&toybox_14, &toybox_20, &toybox_30};

// The real target, counting the pictures it is asked to draw.
struct CountingTarget : fitted::RealTarget {
  explicit CountingTarget(const fitted::Faces& faces) : fitted::RealTarget(faces) {}
  int bitmaps = 0;
  void bitmap(fui::Rect, fui::BitmapRef, fui::BitmapMode, fui::Paint = {},
              fui::Rotation = fui::Rotation::None) override {
    ++bitmaps;
  }
};

struct Built {
  Built() : target(kFaces) {}
  CountingTarget target;
  toybox::Interactions interactions;
  fui::InputSnapshot noInput{};

  const fui::Interaction* find(const fui::ActionId action) const {
    for (size_t i = 0; i < interactions.count(); ++i) {
      if (interactions.data()[i].action == action) return &interactions.data()[i];
    }
    return nullptr;
  }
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

const uint8_t kPictureBits[32 * 4] = {};
const freeink::Icon kPicture{32, 32, 16, kPictureBits};

empireui::CityModel village() {
  empireui::CityModel m;
  m.title = "BRODUUDSKI'S VILLAGE";
  m.money = "$2,450";
  m.population = "42 PEOPLE";
  m.level = "VILLAGE";
  m.next = "TOWN AT 50";
  return m;
}

void testCityHasThreeActions() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  const fui::Rect map = empireui::buildCity(screen, village());
  empireui::buildPanArrows(screen, map);
  check(b.routes(empireui::kBuild) && b.routes(empireui::kStats) && b.routes(empireui::kStudy),
        "city: BUILD, STATS and STUDY are tappable");
  check(!b.interactions.overflowed(), "city: nothing dropped");
  check(b.drew("$2,450") && b.drew("42 PEOPLE"), "city: money and population are shown");
  check(map.width >= 400 && map.height >= 240, "city: the map gets most of the screen");
  for (size_t i = 0; i < b.interactions.count(); ++i) {
    const fui::Interaction& it = b.interactions.data()[i];
    const bool pan = it.action >= empireui::kPanLeft && it.action <= empireui::kPanDown;
    if (pan) continue;
    const bool overlaps = it.rect.x < map.right() && it.rect.right() > map.x && it.rect.y < map.bottom() &&
                          it.rect.bottom() > map.y;
    check(!overlaps, "city: only the pan arrows sit on the map");
  }
  b.noneCut("city");
}

void testCityPlacingOffersCancel() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::CityModel m = village();
  m.placing = "SHIPPING BOAT";
  empireui::buildCity(screen, m);
  check(b.routes(empireui::kCancel), "placing: CANCEL is tappable");
  check(!b.find(empireui::kBuild), "placing: BUILD is gone");
  check(b.drew("TAP A PLOT") && b.drew("SHIPPING BOAT"), "placing: says what to do, and for what");
  b.noneCut("placing");
}

void testCityPansFourWays() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::buildPanArrows(screen, empireui::buildCity(screen, village()));
  check(b.routes(empireui::kPanLeft) && b.routes(empireui::kPanRight) && b.routes(empireui::kPanUp) &&
            b.routes(empireui::kPanDown),
        "city: four pan arrows");
}

void testBuildListDisabledRowsNotTappable() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::BuildRow rows[3] = {
      {"HUT", "$100", "+2 PEOPLE", nullptr, true},
      {"HOUSE", "$600", "NEEDS 2 HUTS", nullptr, false},
      {"BARRACKS", "$1,200", "AT VILLAGE", nullptr, false},
  };
  empireui::BuildListModel m{rows, 3, "$450"};
  empireui::buildBuildList(screen, m);
  check(b.routes(empireui::kRowBase + 0), "build: an affordable row is tappable");
  check(!b.find(empireui::kRowBase + 1) && !b.find(empireui::kRowBase + 2), "build: blocked rows are not");
  check(b.drew("NEEDS 2 HUTS") && b.drew("AT VILLAGE"), "build: a blocked row says why");
  check(b.routes(empireui::kCancel), "build: CANCEL goes back");
  b.noneCut("build");
}

void testBuildListPagesOfTen() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::BuildRow rows[empireui::kRowsPerPage];
  for (auto& r : rows) r = {"SHIPPING BOAT", "$25,000", "+300 PEOPLE", nullptr, true};
  empireui::BuildListModel m{rows, empireui::kRowsPerPage, "$99,999", "1/2"};
  empireui::buildBuildList(screen, m);
  bool all = true;
  for (int i = 0; i < empireui::kRowsPerPage; ++i) all = all && b.routes(empireui::kRowBase + i);
  check(all, "build: a page of ten fits and routes");
  check(b.routes(empireui::kMore) && b.drew("1/2"), "build: MORE turns the page and says which");
  check(!b.interactions.overflowed(), "build: nothing dropped");
  b.noneCut("build, a full page");

  Built one;
  toybox::Frame frame2(one.target, landscape(), one.noInput, one.interactions);
  toybox::Screen screen2(frame2);
  empireui::buildBuildList(screen2, empireui::BuildListModel{rows, 3, "$10", nullptr});
  check(!one.find(empireui::kMore), "build: one page has no MORE");
}

void testStatsShowsCollection() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::StatsModel m;
  m.rows[0] = {"EARNED", "$12,340"};
  m.rows[1] = {"TODAY", "$180"};
  m.rows[2] = {"SHOPS", "5/8"};
  m.rows[3] = {"RESTAURANTS", "3/8"};
  m.rowCount = 4;
  m.badges[0] = {"100 FLASHCARDS", true};
  m.badges[1] = {"7-DAY STREAK", false};
  m.badgeCount = 2;
  empireui::buildStats(screen, m);
  check(b.drew("5/8") && b.drew("3/8") && b.drew("RESTAURANTS"), "stats: the collection is shown");
  check(b.drew("100 FLASHCARDS") && b.drew("7-DAY STREAK"), "stats: badges are named");
  check(b.routes(empireui::kCancel), "stats: DONE goes back");
  b.noneCut("stats");
}

void testStatsOpensCollection() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::buildStats(screen, empireui::StatsModel{});
  check(b.routes(empireui::kCollection), "stats: COLLECTION opens the kinds found");
}

void testCollectionNamesWhatWasFound() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::CollectionModel m;
  const char* shops[8] = {"BAKERY", "CHEESE SHOP", "TAILOR", "BLACKSMITH", "BOOKSHOP", "TOY SHOP", "FLOWER SHOP", "BUTCHER"};
  const char* food[8] = {"CAFE", "PANCAKE HOUSE", "CREPERIE", "PIZZERIA", "FISH & CHIPS", "NOODLE BAR", "ICE CREAM PARLOR", "BISTRO"};
  for (int i = 0; i < 8; ++i) {
    m.shops[i] = {shops[i], i == 1};
    m.restaurants[i] = {food[i], i == 6};
  }
  empireui::buildCollection(screen, m);
  check(b.drew("CHEESE SHOP") && b.drew("ICE CREAM PARLOR"), "collection: the kinds found are named");
  check(!b.drew("BAKERY") && !b.drew("BISTRO"), "collection: the rest stay a surprise");
  check(b.drew("SHOPS 1/8") && b.drew("RESTAURANTS 1/8"), "collection: counts head each column");
  check(b.routes(empireui::kStats), "collection: DONE goes back to Stats");
  b.noneCut("collection");
}

void testSheetRepairOnlyWhenDamaged() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::SheetModel m{"BAKERY", "SELLS BREAD", false, nullptr, true};
  empireui::buildSheet(screen, m);
  check(!b.find(empireui::kRepair) && b.routes(empireui::kMove), "sheet: no repair when whole, MOVE offered");

  Built d;
  toybox::Frame frame2(d.target, landscape(), d.noInput, d.interactions);
  toybox::Screen screen2(frame2);
  empireui::SheetModel hurt{"HOUSE", "DAMAGED BY FIRE", true, "REPAIR $300", true, &kPicture};
  empireui::buildSheet(screen2, hurt);
  check(d.routes(empireui::kRepair) && d.drew("REPAIR $300"), "sheet: repair offered with its price");
  check(d.target.bitmaps > 0, "sheet: the building is drawn");
  d.noneCut("sheet");
}

void testNoticeHasOk() {
  Built b;
  toybox::Frame frame(b.target, landscape(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  empireui::buildNotice(screen, empireui::NoticeModel{"RAIDERS!", "THEY DAMAGED A HOUSE."});
  check(b.routes(empireui::kOk) && b.drew("RAIDERS!"), "notice: says what happened, OK closes");
  b.noneCut("notice");
}

}  // namespace

int main() {
  testCityHasThreeActions();
  testCityPlacingOffersCancel();
  testCityPansFourWays();
  testBuildListDisabledRowsNotTappable();
  testBuildListPagesOfTen();
  testStatsShowsCollection();
  testStatsOpensCollection();
  testCollectionNamesWhatWasFound();
  testSheetRepairOnlyWhenDamaged();
  testNoticeHasOk();
  std::printf("%s  empire screens: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures ? 1 : 0;
}
