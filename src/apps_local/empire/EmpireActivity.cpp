#include "EmpireActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "../wallet/WalletStore.h"
#include "EmpireEvents.h"
#include "EmpireMap.h"
#include "EmpireSprites.h"
#include "EmpireStore.h"

namespace fui = freeink::ui;
using empire::Type;

namespace {

// Buttons and notes in the button cut, names in the UI cut (EmpireScreens.h).
toybox::Faces empireFaces() {
  return toybox::Faces{toybox::kButtonFontId, toybox::kUiFontId, toybox::kDisplayFontId};
}

constexpr const char* kSettlement = "BRODUUDSKI'S";

void upper(char* out, const size_t size, const char* in) {
  size_t i = 0;
  for (; in[i] != '\0' && i + 1 < size; ++i) out[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(in[i])));
  out[i] = '\0';
}

// "$12,345"
void money(char* out, const size_t size, int64_t amount) {
  char digits[24];
  const bool negative = amount < 0;
  if (negative) amount = -amount;
  std::snprintf(digits, sizeof(digits), "%lld", static_cast<long long>(amount));
  const size_t n = std::strlen(digits);
  char grouped[32];
  size_t g = 0;
  for (size_t i = 0; i < n && g + 2 < sizeof(grouped); ++i) {
    if (i > 0 && (n - i) % 3 == 0) grouped[g++] = ',';
    grouped[g++] = digits[i];
  }
  grouped[g] = '\0';
  std::snprintf(out, size, "%s$%s", negative ? "-" : "", grouped);
}

// What a building is shown as: a shop or restaurant by its kind.
void displayName(char* out, const size_t size, const empire::Building& b) {
  if (b.type == Type::Shop && b.kind < empire::kKinds) {
    upper(out, size, empire::kShopKinds[b.kind]);
  } else if (b.type == Type::Restaurant && b.kind < empire::kKinds) {
    upper(out, size, empire::kRestaurantKinds[b.kind]);
  } else {
    upper(out, size, empire::spec(b.type).name);
  }
}

// What a building does, for the Build list.
void gives(char* out, const size_t size, const Type t, const int houseCap) {
  const int pop = empire::spec(t).pop;
  switch (t) {
    case Type::House:
      std::snprintf(out, size, "1-%d PEOPLE", houseCap);
      return;
    case Type::Shop:
    case Type::Restaurant:
      std::snprintf(out, size, "+%d, A SURPRISE", pop);
      return;
    case Type::Barracks:
      std::snprintf(out, size, "+%d, NO RAIDERS", pop);
      return;
    case Type::Mine:
      std::snprintf(out, size, "+%d, CHEAP REPAIRS", pop);
      return;
    case Type::BusDepot:
      std::snprintf(out, size, "HOUSES HOLD 16");
      return;
    case Type::TrainStation:
      std::snprintf(out, size, "HOUSES HOLD 20");
      return;
    case Type::Track:
      std::snprintf(out, size, "LAY A LINE");
      return;
    case Type::Harbor:
      std::snprintf(out, size, "+%d, ON THE COAST", pop);
      return;
    case Type::ShippingBoat:
      std::snprintf(out, size, "+%d, ON THE WATER", pop);
      return;
    default:
      std::snprintf(out, size, "+%d PEOPLE", pop);
  }
}

void blocked(char* out, const size_t size, const empire::Verdict& v) {
  char name[24];
  switch (v.why) {
    case empire::Block::Locked: {
      char level[16];
      upper(level, sizeof(level), empire::levelName(v.at));
      std::snprintf(out, size, "AT %s", level);
      return;
    }
    case empire::Block::Needs:
      upper(name, sizeof(name), empire::spec(v.need).name);
      if (v.needCount == 1) {
        std::snprintf(out, size, "NEEDS A %s", name);
      } else {
        std::snprintf(out, size, "NEEDS %d %sS", v.needCount, name);
      }
      return;
    case empire::Block::Limit:
      std::snprintf(out, size, "BUILT");
      return;
    case empire::Block::Money: {
      char amount[24];
      money(amount, sizeof(amount), v.short_);
      std::snprintf(out, size, "%s MORE", amount);
      return;
    }
    default:
      out[0] = '\0';
  }
}

const char* causeHeadline(const empire::Cause cause) {
  switch (cause) {
    case empire::Cause::Raid:
      return "RAIDERS!";
    case empire::Cause::Storm:
      return "A STORM!";
    default:
      return "FIRE!";
  }
}

}  // namespace

std::unique_ptr<Activity> EmpireActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<EmpireActivity>(renderer, mappedInput);
}

void EmpireActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
  city_ = makeUniqueNoThrow<empire::City>();
  if (!city_) {
    LOG_ERR("EMPIRE", "OOM: City (%u bytes)", static_cast<unsigned>(sizeof(empire::City)));
    shelf::leave(renderer, mappedInput);
    return;
  }
  const bool resumed = loadCity();
  reloadWallet();
  today_ = walletstore::today();
  if (!resumed) centerOn(empire::kCampfireX, empire::kCampfireY);

  bool changed = !resumed;
  const empire::Event e = empirestore::canChange(load_) ? empire::rollEvent(*city_, today_) : empire::Event{};
  if (today_ >= 0) changed = true;  // the day was stamped, hit or miss
  if (e.happened) {
    char name[24];
    char body[kText];
    displayName(name, sizeof(name), city_->b[e.index]);
    std::snprintf(body, sizeof(body), "THE %s WAS DAMAGED.", name);
    queueNotice(causeHeadline(e.cause), body);
  }
  const uint8_t before = city_->achievements;
  const empire::Level highest = city_->highest;
  empire::unlocked(*city_, population());
  empire::achievements(*city_, wallet_.flip, bestStreak(), wallet_.earned);
  changed = changed || before != city_->achievements || highest != city_->highest;
  if (changed) saveCity();
  if (load_ == empirestore::Load::Unreadable) {
    mayChange();
    return;
  }
  go(notices_ > 0 ? Mode::Notice : Mode::City);
}

void EmpireActivity::prepareForSleep() {
  if (city_ && viewDirty_) saveCity();
}

void EmpireActivity::onExit() {
  if (city_ && viewDirty_) saveCity();
  // The orientation is global. Leaving it turned would rotate the shelf.
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  Activity::onExit();
}

// --- The card ------------------------------------------------------------------------

// Reads the city and decides what the card allows (empirestore::classify).
// True when a saved city was read, so the view resumes where it was left.
bool EmpireActivity::loadCity() {
  empire::startCamp(*city_);
  walletstore::recoverTmp("EMPIRE", empirestore::kPath);
  const bool exists = Storage.exists(empirestore::kPath);
  size_t n = 0;
  bool parsed = false;
  int version = 0;
  if (exists) {
    auto buf = makeUniqueNoThrow<char[]>(empirestore::kMaxFileBytes + 1);
    if (!buf) {
      LOG_ERR("EMPIRE", "OOM: %u bytes", static_cast<unsigned>(empirestore::kMaxFileBytes + 1));
    } else {
      // Once more on nothing: a passing SD error must not look like an empty card.
      for (int attempt = 0; attempt < 2 && n == 0; ++attempt) {
        n = Storage.readFileToBuffer(empirestore::kPath, buf.get(), empirestore::kMaxFileBytes + 1);
      }
      if (n > 0) parsed = empirestore::parse(buf.get(), n, *city_, version);
    }
  }
  load_ = empirestore::classify(exists, n, parsed, version);
  switch (load_) {
    case empirestore::Load::NotASave: {
      const std::string bad = std::string(empirestore::kPath) + ".bad";
      if (Storage.exists(bad.c_str())) Storage.remove(bad.c_str());
      Storage.rename(empirestore::kPath, bad.c_str());
      LOG_ERR("EMPIRE", "%s is not a save; kept as %s, a new camp starts", empirestore::kPath, bad.c_str());
      empire::startCamp(*city_);
      queueNotice("A NEW CAMP", "THE OLD SAVE COULD NOT BE READ.");
      return false;
    }
    case empirestore::Load::Unreadable:
      LOG_ERR("EMPIRE", "%s would not read; nothing will be changed", empirestore::kPath);
      empire::startCamp(*city_);
      return false;
    case empirestore::Load::Newer:
      LOG_ERR("EMPIRE", "Save version %d is newer than %d; played, not changed", version, empirestore::kVersion);
      return true;
    case empirestore::Load::Loaded:
      return true;
    default:
      return false;
  }
}

bool EmpireActivity::mayChange() {
  if (empirestore::canChange(load_)) return true;
  if (load_ == empirestore::Load::Newer) {
    queueNotice("A NEWER SAVE", "UPDATE THIS DEVICE TO BUILD HERE.");
  } else {
    queueNotice("CITY NOT READ", "TRY AGAIN. NOTHING WAS CHANGED.");
  }
  go(Mode::Notice);
  return false;
}

void EmpireActivity::saveCity() {
  if (!empirestore::canChange(load_)) return;
  viewDirty_ = false;
  auto buf = makeUniqueNoThrow<char[]>(empirestore::kMaxFileBytes);
  if (!buf) {
    LOG_ERR("EMPIRE", "OOM: %u bytes", static_cast<unsigned>(empirestore::kMaxFileBytes));
    return;
  }
  const size_t n = empirestore::write(*city_, buf.get(), empirestore::kMaxFileBytes);
  if (n == 0) {
    LOG_ERR("EMPIRE", "City does not fit %u bytes", static_cast<unsigned>(empirestore::kMaxFileBytes));
    return;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  walletstore::writeAtomic("EMPIRE", empirestore::kPath, buf.get(), n);
}

// Fresh from the card before every spend: LEARN may have paid since the game opened.
bool EmpireActivity::reloadWallet() {
  if (!walletstore::load(scratch_)) return false;
  wallet_ = scratch_;
  return true;
}

// The longest run of study days ever, so the 7-day badge latches even if a
// day was missed before the game was next opened.
int32_t EmpireActivity::bestStreak() const {
  return wallet_.bestStreakDays > wallet_.streakDays ? wallet_.bestStreakDays : wallet_.streakDays;
}

int EmpireActivity::population() const { return empire::population(*city_, wallet_.studyDays); }

// --- Modes ---------------------------------------------------------------------------

void EmpireActivity::go(const Mode mode) {
  mode_ = mode;
  interactionsReady_ = false;
  switch (mode_) {
    case Mode::BuildList:
      refreshBuildList();
      break;
    case Mode::Stats:
      refreshStats();
      break;
    case Mode::Sheet:
      refreshSheet();
      break;
    case Mode::Collection:
      refreshCollection();
      break;
    default:
      break;
  }
  refreshCity();
  requestUpdate();
}

void EmpireActivity::queueNotice(const char* headline, const char* body) {
  if (notices_ >= kMaxNotices) return;
  std::snprintf(noticeHead_[notices_], kText, "%s", headline);
  std::snprintf(noticeBody_[notices_], kText, "%s", body);
  ++notices_;
}

void EmpireActivity::refreshCity() {
  const empire::Level level = empire::unlocked(*city_, population());
  upper(level_, sizeof(level_), empire::levelName(level));
  std::snprintf(title_, sizeof(title_), "%s %s", kSettlement, level_);
  money(money_, sizeof(money_), wallet_.balance);
  std::snprintf(population_, sizeof(population_), "%d PEOPLE", population());
  cityModel_ = empireui::CityModel{};
  cityModel_.title = title_;
  cityModel_.money = money_;
  cityModel_.population = population_;
  cityModel_.level = level_;
  if (level != empire::Level::Empire) {
    const auto next = static_cast<empire::Level>(static_cast<int>(level) + 1);
    char name[16];
    upper(name, sizeof(name), empire::levelName(next));
    std::snprintf(next_, sizeof(next_), "%s AT %d", name, empire::threshold(next));
    cityModel_.next = next_;
  }
  if (mode_ == Mode::Placing || mode_ == Mode::Moving) {
    upper(prompt_, sizeof(prompt_), empire::spec(placing_).name);
    cityModel_.placing = prompt_;
  }
}

void EmpireActivity::refreshBuildList() {
  offeredCount_ = 0;
  const int pages = (empireui::kMaxBuildRows + empireui::kRowsPerPage - 1) / empireui::kRowsPerPage;
  std::snprintf(pageLabel_, sizeof(pageLabel_), "%d/%d", page_ + 1, pages);
  const empire::Level level = empire::unlocked(*city_, population());
  const int cap = empire::houseCapacity(*city_);
  for (int t = 0; t < empire::kTypes && offeredCount_ < empireui::kMaxBuildRows; ++t) {
    const auto type = static_cast<Type>(t);
    if (type == Type::Campfire || !empire::offered(type)) continue;
    const int i = offeredCount_++;
    offered_[i] = type;
    const empire::Verdict v = empire::canBuild(*city_, type, wallet_.balance, level);
    upper(names_[i], sizeof(names_[i]), empire::spec(type).name);
    money(prices_[i], sizeof(prices_[i]), empire::spec(type).cost);
    if (v.why == empire::Block::Ok) {
      gives(notes_[i], sizeof(notes_[i]), type, cap);
    } else {
      blocked(notes_[i], sizeof(notes_[i]), v);
    }
    rows_[i] = empireui::BuildRow{names_[i], prices_[i], notes_[i], empire::spriteFor(type, 0).art,
                                  v.why == empire::Block::Ok};
  }
}

void EmpireActivity::refreshStats() {
  stats_ = empireui::StatsModel{};
  const auto row = [this](const int i, const char* label) {
    stats_.rows[i].label = label;
    stats_.rows[i].value = statValues_[i];
  };
  money(statValues_[0], sizeof(statValues_[0]), wallet_.earned);
  row(0, "EARNED");
  money(statValues_[1], sizeof(statValues_[1]), wallet::earnedOn(wallet_, today_));
  row(1, "TODAY");
  std::snprintf(statValues_[2], sizeof(statValues_[2]), "%d", population());
  row(2, "PEOPLE");
  std::snprintf(statValues_[3], sizeof(statValues_[3]), "%d", city_->count - 1);
  row(3, "BUILDINGS");
  std::snprintf(statValues_[4], sizeof(statValues_[4]), "%d DAYS", static_cast<int>(wallet::streakAsOf(wallet_, today_)));
  row(4, "STREAK");
  std::snprintf(statValues_[5], sizeof(statValues_[5]), "%d", static_cast<int>(wallet_.answered));
  row(5, "ANSWERED");
  const auto found = [](const uint8_t mask) {
    int n = 0;
    for (int k = 0; k < empire::kKinds; ++k) n += (mask >> k) & 1;
    return n;
  };
  std::snprintf(statValues_[6], sizeof(statValues_[6]), "%d/%d", found(city_->shopsFound), empire::kKinds);
  row(6, "SHOPS");
  std::snprintf(statValues_[7], sizeof(statValues_[7]), "%d/%d", found(city_->restaurantsFound), empire::kKinds);
  row(7, "RESTAURANTS");
  stats_.rowCount = 8;
  const uint8_t a = city_->achievements;
  stats_.badges[0] = {"100 FLASHCARDS", (a & empire::kFlashcards100) != 0};
  stats_.badges[1] = {"7-DAY STREAK", (a & empire::kStreak7) != 0};
  stats_.badges[2] = {"$10,000 EARNED", (a & empire::kEarned10k) != 0};
  stats_.badges[3] = {"FIRST UNIVERSITY", (a & empire::kFirstUniversity) != 0};
  stats_.badgeCount = 4;
}

void EmpireActivity::refreshCollection() {
  for (int k = 0; k < empire::kKinds; ++k) {
    upper(kindNames_[k], sizeof(kindNames_[k]), empire::kShopKinds[k]);
    upper(kindNames_[empire::kKinds + k], sizeof(kindNames_[0]), empire::kRestaurantKinds[k]);
    collection_.shops[k] = {kindNames_[k], ((city_->shopsFound >> k) & 1) != 0};
    collection_.restaurants[k] = {kindNames_[empire::kKinds + k], ((city_->restaurantsFound >> k) & 1) != 0};
  }
}

void EmpireActivity::refreshSheet() {
  const empire::Building& b = city_->b[selected_];
  displayName(sheetName_, sizeof(sheetName_), b);
  sheet_ = empireui::SheetModel{};
  sheet_.name = sheetName_;
  sheet_.status = sheetStatus_;
  sheet_.canMove = b.type != Type::Campfire;
  sheet_.picture = empire::spriteFor(b.type, b.kind).art;
  if (b.damaged) {
    std::snprintf(sheetStatus_, sizeof(sheetStatus_), "DAMAGED: NOBODY CAN LIVE HERE");
    const int64_t cost = empire::repairCost(*city_, b.type);
    char amount[16];
    money(amount, sizeof(amount), cost);
    std::snprintf(repairLabel_, sizeof(repairLabel_), "REPAIR %s", amount);
    sheet_.canRepair = true;
    sheet_.repairLabel = repairLabel_;
  } else if (b.type == Type::House) {
    const int cap = empire::houseCapacity(*city_);
    const int32_t grown = wallet_.studyDays > b.studyDaysAtBuild ? wallet_.studyDays - b.studyDaysAtBuild : 0;
    const int residents = 1 + grown < cap ? static_cast<int>(1 + grown) : cap;
    std::snprintf(sheetStatus_, sizeof(sheetStatus_), "%d OF %d PEOPLE", residents, cap);
  } else {
    gives(sheetStatus_, sizeof(sheetStatus_), b.type, empire::houseCapacity(*city_));
  }
}

// --- Input ---------------------------------------------------------------------------

void EmpireActivity::loop() {
  using Button = MappedInputManager::Button;
  if (!city_) return;
  if (mappedInput.wasReleased(Button::Back)) {
    if (mode_ == Mode::City) {
      shelf::leave(renderer, mappedInput);
    } else if (mode_ == Mode::Notice) {
      onAction(empireui::kOk);
    } else {
      go(Mode::City);
    }
    return;
  }

  const bool onMap = mode_ == Mode::City || mode_ == Mode::Placing || mode_ == Mode::Moving;
  if (onMap) {
    const int stepX = mapRect_.width * 3 / 5;
    const int stepY = mapRect_.height * 3 / 5;
    switch (mappedInput.wasSwipe()) {
      case MappedInputManager::SwipeDir::Left:
        pan(stepX, 0);
        return;
      case MappedInputManager::SwipeDir::Right:
        pan(-stepX, 0);
        return;
      case MappedInputManager::SwipeDir::Up:
        pan(0, stepY);
        return;
      case MappedInputManager::SwipeDir::Down:
        pan(0, -stepY);
        return;
      default:
        break;
    }
    const bool placing = mode_ != Mode::City;
    if (mappedInput.wasReleased(Button::Down)) {
      placing ? stepFocus(1) : pan(0, stepY);
      return;
    }
    if (mappedInput.wasReleased(Button::Up)) {
      placing ? stepFocus(-1) : pan(0, -stepY);
      return;
    }
    if (mappedInput.wasReleased(Button::Left)) {
      pan(-stepX, 0);
      return;
    }
    if (mappedInput.wasReleased(Button::Right)) {
      pan(stepX, 0);
      return;
    }
    if (mappedInput.wasReleased(Button::Confirm)) {
      if (placing && focusX_ >= 0) {
        activateTile(focusX_, focusY_);
      } else if (!placing) {
        onAction(empireui::kBuild);
      }
      return;
    }
  } else if (mappedInput.wasReleased(Button::Confirm) && mode_ == Mode::Notice) {
    onAction(empireui::kOk);
    return;
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y) || !interactionsReady_) return;
  fui::InputSnapshot input{};
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(x);
  input.touchY = static_cast<int16_t>(y);
  const fui::ActionId action = interactions_.route(input).action;
  if (action != fui::NO_ACTION) {
    onAction(action);
    return;
  }
  int tx = 0;
  int ty = 0;
  if (onMap && empire::tileAt(mapView(), x, y, tx, ty)) activateTile(tx, ty);
}

void EmpireActivity::onAction(const fui::ActionId action) {
  switch (action) {
    case empireui::kBuild:
      if (!mayChange()) return;
      reloadWallet();
      page_ = 0;
      go(Mode::BuildList);
      return;
    case empireui::kMore: {
      const int pages = (offeredCount_ + empireui::kRowsPerPage - 1) / empireui::kRowsPerPage;
      page_ = pages > 0 ? (page_ + 1) % pages : 0;
      go(Mode::BuildList);
      return;
    }
    case empireui::kStats:
      reloadWallet();
      go(Mode::Stats);
      return;
    case empireui::kCollection:
      go(Mode::Collection);
      return;
    case empireui::kStudy:
      if (viewDirty_) saveCity();
      shelf::openByTitle("LEARN", renderer, mappedInput);
      return;
    case empireui::kCancel:
      go(Mode::City);
      return;
    case empireui::kOk:
      if (notices_ > 0) {
        --notices_;
        for (int i = 0; i < notices_; ++i) {
          std::memcpy(noticeHead_[i], noticeHead_[i + 1], kText);
          std::memcpy(noticeBody_[i], noticeBody_[i + 1], kText);
        }
      }
      go(notices_ > 0 ? Mode::Notice : Mode::City);
      return;
    case empireui::kRepair:
      if (mayChange()) repair();
      return;
    case empireui::kMove:
      if (!mayChange()) return;
      placing_ = city_->b[selected_].type;
      focusX_ = focusY_ = -1;
      go(Mode::Moving);
      return;
    case empireui::kPanLeft:
      pan(-mapRect_.width * 3 / 5, 0);
      return;
    case empireui::kPanRight:
      pan(mapRect_.width * 3 / 5, 0);
      return;
    case empireui::kPanUp:
      pan(0, -mapRect_.height * 3 / 5);
      return;
    case empireui::kPanDown:
      pan(0, mapRect_.height * 3 / 5);
      return;
    default:
      break;
  }
  const int row = page_ * empireui::kRowsPerPage + static_cast<int>(action - empireui::kRowBase);
  if (action >= empireui::kRowBase && action < empireui::kRowBase + empireui::kRowsPerPage && row < offeredCount_) {
    placing_ = offered_[row];
    focusX_ = focusY_ = -1;
    go(Mode::Placing);
  }
}

void EmpireActivity::activateTile(const int x, const int y) {
  if (mode_ == Mode::Placing) {
    place(x, y);
  } else if (mode_ == Mode::Moving) {
    moveTo(x, y);
  } else if (mode_ == Mode::City) {
    const int i = empire::occupantAt(*city_, x, y);
    if (i < 0) return;
    selected_ = i;
    go(Mode::Sheet);
  }
}

void EmpireActivity::place(const int x, const int y) {
  if (!empirestore::canChange(load_) || !empire::fits(*city_, placing_, x, y)) return;
  if (city_->count >= empire::kMaxBuildings) return;
  if (!reloadWallet()) return;
  const empire::Verdict v =
      empire::canBuild(*city_, placing_, wallet_.balance, empire::unlocked(*city_, population()));
  if (v.why != empire::Block::Ok) {
    go(Mode::BuildList);
    return;
  }
  // The wallet is written first: a building is only added once it is paid for.
  scratch_ = wallet_;
  if (!wallet::spend(scratch_, empire::spec(placing_).cost) || !walletstore::save(scratch_)) {
    LOG_ERR("EMPIRE", "Could not pay for a %s", empire::spec(placing_).name);
    go(Mode::City);
    return;
  }
  wallet_ = scratch_;
  empire::Building& b = city_->b[city_->count++];
  b = empire::Building{placing_, 0, static_cast<int16_t>(x), static_cast<int16_t>(y), wallet_.studyDays, false};
  if (placing_ == Type::Shop || placing_ == Type::Restaurant) {
    const bool shop = placing_ == Type::Shop;
    uint8_t& found = shop ? city_->shopsFound : city_->restaurantsFound;
    uint16_t& draws = shop ? city_->shopDraws : city_->restaurantDraws;
    b.kind = empire::drawKind(found, draws);
    found = static_cast<uint8_t>(found | (1u << b.kind));
    ++draws;
    char name[24];
    char body[kText];
    displayName(name, sizeof(name), b);
    std::snprintf(body, sizeof(body), "A %s OPENED!", name);
    queueNotice(shop ? "NEW SHOP" : "NEW RESTAURANT", body);
  }
  if (placing_ == Type::ShippingBoat) {
    b.kind = static_cast<uint8_t>(empire::drawKind(0xFF, city_->boatDraws) % 2);
    ++city_->boatDraws;
  }
  empire::achievements(*city_, wallet_.flip, bestStreak(), wallet_.earned);
  empire::unlocked(*city_, population());
  saveCity();
  if (placing_ == Type::Track) {
    // Track mode stays open, so a line is laid in a row of taps; Back or CANCEL ends it.
    focusX_ = x;
    focusY_ = y;
    refreshCity();
    requestUpdate();
    return;
  }
  go(notices_ > 0 ? Mode::Notice : Mode::City);
}

void EmpireActivity::moveTo(const int x, const int y) {
  if (selected_ < 0 || !empire::fits(*city_, placing_, x, y, selected_)) return;
  city_->b[selected_].x = static_cast<int16_t>(x);
  city_->b[selected_].y = static_cast<int16_t>(y);
  saveCity();
  go(Mode::City);
}

void EmpireActivity::repair() {
  if (!empirestore::canChange(load_) || selected_ < 0 || !city_->b[selected_].damaged || !reloadWallet()) return;
  scratch_ = wallet_;
  if (!wallet::spend(scratch_, empire::repairCost(*city_, city_->b[selected_].type)) || !walletstore::save(scratch_)) {
    refreshSheet();
    requestUpdate();
    return;
  }
  wallet_ = scratch_;
  city_->b[selected_].damaged = false;
  saveCity();
  go(Mode::City);
}

// --- The view ------------------------------------------------------------------------

empire::MapView EmpireActivity::mapView() const {
  empire::MapView v;
  v.city = city_.get();
  v.panX = city_->panX;
  v.panY = city_->panY;
  v.rect = mapRect_;
  if (mode_ == Mode::Placing || mode_ == Mode::Moving) {
    v.placing = placing_;
    v.moving = mode_ == Mode::Moving ? selected_ : -1;
    v.focusX = focusX_;
    v.focusY = focusY_;
  }
  return v;
}

void EmpireActivity::pan(const int dx, const int dy) {
  int16_t px = static_cast<int16_t>(city_->panX + dx);
  int16_t py = static_cast<int16_t>(city_->panY + dy);
  const empire::MapView v = mapView();
  empire::clampPan(v.iso, mapRect_.width, mapRect_.height, px, py);
  if (px == city_->panX && py == city_->panY) return;
  city_->panX = px;
  city_->panY = py;
  viewDirty_ = true;
  requestUpdate();
}

void EmpireActivity::centerOn(const int tx, const int ty) {
  const empire::MapView v = mapView();
  // Before the first paint there is no map rect yet: assume most of the panel.
  const int w = mapRect_.width > 0 ? mapRect_.width : renderer.getScreenWidth();
  const int h = mapRect_.height > 0 ? mapRect_.height : renderer.getScreenHeight() - 150;
  int sx = 0;
  int sy = 0;
  empire::toScreen(v.iso, 0, 0, tx, ty, sx, sy);
  int16_t px = static_cast<int16_t>(sx - w / 2);
  int16_t py = static_cast<int16_t>(sy + v.iso.halfH - h / 2);
  empire::clampPan(v.iso, w, h, px, py);
  city_->panX = px;
  city_->panY = py;
}

// The buttons' way to place: Up and Down walk the plots that fit, row by row.
void EmpireActivity::stepFocus(const int delta) {
  const int total = empire::kMapW * empire::kMapH;
  int at = focusX_ >= 0 ? focusY_ * empire::kMapW + focusX_ : (delta > 0 ? -1 : total);
  for (int n = 0; n < total; ++n) {
    at += delta;
    if (at < 0 || at >= total) return;
    const int x = at % empire::kMapW;
    const int y = at / empire::kMapW;
    if (!empire::fits(*city_, placing_, x, y, mode_ == Mode::Moving ? selected_ : -1)) continue;
    focusX_ = x;
    focusY_ = y;
    int sx = 0;
    int sy = 0;
    empire::tileCenter(mapView(), x, y, sx, sy);
    if (sx < mapRect_.x || sx >= mapRect_.right() || sy < mapRect_.y || sy >= mapRect_.bottom()) centerOn(x, y);
    requestUpdate();
    return;
  }
}

void EmpireActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, empireFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  switch (mode_) {
    case Mode::City:
    case Mode::Placing:
    case Mode::Moving:
      mapRect_ = empireui::buildCity(screen, cityModel_);
      empire::drawMap(target, mapView());
      empireui::buildPanArrows(screen, mapRect_);
      break;
    case Mode::BuildList: {
      const int first = page_ * empireui::kRowsPerPage;
      const int left = offeredCount_ - first;
      const bool paged = offeredCount_ > empireui::kRowsPerPage;
      empireui::buildBuildList(screen,
                               empireui::BuildListModel{rows_ + first,
                                                        left < empireui::kRowsPerPage ? left : empireui::kRowsPerPage,
                                                        money_, paged ? pageLabel_ : nullptr});
      break;
    }
    case Mode::Stats:
      empireui::buildStats(screen, stats_);
      break;
    case Mode::Collection:
      empireui::buildCollection(screen, collection_);
      break;
    case Mode::Sheet:
      empireui::buildSheet(screen, sheet_);
      break;
    case Mode::Notice:
      empireui::buildNotice(screen, empireui::NoticeModel{noticeHead_[0], noticeBody_[0]});
      break;
  }
  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Empire");
  renderer.displayBuffer();
}
