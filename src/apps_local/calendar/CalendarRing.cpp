#include "CalendarRing.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstdlib>
#include <cstring>
#include <new>

#include "../../CrossPointSettings.h"
#include "../clock/ClockRing.h"
#include "../wallet/WalletStore.h"
#include "CalendarStore.h"

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_attr.h>
#include <esp_heap_caps.h>
#endif

namespace calring {
namespace {

// The day the agenda on the panel was drawn for, kept across deep sleep in
// RTC memory that boot does not clear, guarded by a magic.
constexpr uint32_t kAgendaMagic = 0xCA1E0DA7;
#if defined(SIMULATOR) || !defined(ARDUINO_ARCH_ESP32)
uint32_t gAgendaMagic = 0;
int32_t gAgendaDay = -1;
#else
RTC_NOINIT_ATTR uint32_t gAgendaMagic;
RTC_NOINIT_ATTR int32_t gAgendaDay;
#endif

// ~60KB: it lives in PSRAM for the whole boot and is never freed. malloc
// rather than makeUniqueNoThrow because the PSRAM capability is an allocator
// argument, not a type.
calcore::State* gState = nullptr;
bool gBegun = false;
bool gWritable = true;

void* allocate(const size_t size) {
#if defined(ARDUINO_ARCH_ESP32)
  void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p != nullptr) return p;
#endif
  return std::malloc(size);
}

bool readFile(calcore::State& out) {
  walletstore::recoverTmp("CALENDAR", kPath);
  HalFile file;
  if (!Storage.exists(kPath)) return false;
  // From here a failure is never an empty calendar: saving would overwrite the
  // owner's file with nothing.
  if (!Storage.openFileForRead("CALENDAR", kPath, file)) {
    LOG_ERR("CALENDAR", "calendar.cfg is there but would not open; not saving this boot");
    gWritable = false;
    return false;
  }
  const size_t size = file.size();
  if (size == 0 || size > calstore::kMaxFileBytes) {
    LOG_ERR("CALENDAR", "calendar.cfg is %u bytes; ignoring it", static_cast<unsigned>(size));
    gWritable = false;  // never overwrite what could not be read
    return false;
  }
  char* buf = static_cast<char*>(allocate(size));
  if (buf == nullptr) {
    LOG_ERR("CALENDAR", "OOM: %u bytes for calendar.cfg", static_cast<unsigned>(size));
    gWritable = false;
    return false;
  }
  const int got = file.read(buf, size);
  bool ok = false;
  if (got == static_cast<int>(size)) {
    ok = calstore::parse(buf, size, out);
    gWritable = calstore::writable(buf, size);
  } else {
    LOG_ERR("CALENDAR", "read %d of %u bytes of calendar.cfg; not saving this boot", got,
            static_cast<unsigned>(size));
    gWritable = false;
  }
  std::free(buf);
  return ok;
}

}  // namespace

void begin() {
  if (gBegun) return;
  gBegun = true;
  if (gAgendaMagic != kAgendaMagic) {
    gAgendaMagic = kAgendaMagic;
    gAgendaDay = -1;
  }
  gState = static_cast<calcore::State*>(allocate(sizeof(calcore::State)));
  if (gState == nullptr) {
    LOG_ERR("CALENDAR", "OOM: %u bytes for the calendar", static_cast<unsigned>(sizeof(calcore::State)));
    return;
  }
  new (gState) calcore::State();
  readFile(*gState);
  const uint8_t missedBefore = gState->missedCount;
  calcore::classifyAtBoot(*gState, clockring::nowUtc(), clockring::deviceTz().c_str(), clockring::clockTrusted());
  if (gState->missedCount != missedBefore) commit();
}

bool loaded() {
  begin();
  return gState != nullptr;
}

bool writable() {
  begin();
  return gWritable;
}

namespace {

// What state() and edit() answer when the calendar never loaded. Callers
// check loaded() first; this keeps the reference valid if one does not, from
// the same allocator rather than as a 58KB static in internal RAM.
calcore::State& spare() {
  static calcore::State* s = nullptr;
  if (s == nullptr) {
    s = static_cast<calcore::State*>(allocate(sizeof(calcore::State)));
    if (s != nullptr) new (s) calcore::State();
  }
  return *s;
}

}  // namespace

const calcore::State& state() {
  begin();
  return gState != nullptr ? *gState : spare();
}

calcore::State& edit() {
  begin();
  return gState != nullptr ? *gState : spare();
}

bool commit() {
  begin();
  if (gState == nullptr) return false;
  if (!gWritable) {
    LOG_ERR("CALENDAR", "calendar.cfg is from a newer version or unreadable; not saving");
    return false;
  }
  calcore::pruneHistory(*gState, today());
  char* buf = static_cast<char*>(allocate(calstore::kMaxFileBytes));
  if (buf == nullptr) {
    LOG_ERR("CALENDAR", "OOM: %u bytes to save calendar.cfg", static_cast<unsigned>(calstore::kMaxFileBytes));
    return false;
  }
  const size_t n = calstore::write(*gState, buf, calstore::kMaxFileBytes);
  bool ok = false;
  if (n == 0) {
    LOG_ERR("CALENDAR", "calendar.cfg does not fit its budget");
  } else {
    Storage.ensureDirectoryExists("/.crosspoint");
    ok = walletstore::writeAtomic("CALENDAR", kPath, buf, n);
  }
  std::free(buf);
  return ok;
}

int64_t nextAlertUtc() {
  begin();
  if (gState == nullptr) return 0;
  const int64_t now = clockring::nowUtc();
  return calcore::nextAlertUtc(*gState, calcore::windowStartUtc(*gState, now), clockring::deviceTz().c_str(),
                               clockring::clockTrusted());
}

int64_t nextWakeUtc() {
  int64_t next = nextAlertUtc();
  if (SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::AGENDA && clockring::clockTrusted()) {
    const clockring::Zone zone = clockring::deviceTz();
    const int32_t day = calcore::dayOf(clockring::nowUtc(), zone.c_str());
    next = calcore::earliest(next, calcore::localUtc(day + 1, 0, zone.c_str()));
  }
  return next;
}

uint8_t collectDue(calcore::DueRef* out, const uint8_t cap) {
  begin();
  if (gState == nullptr) return 0;
  return calcore::collectDue(*gState, clockring::nowUtc(), clockring::deviceTz().c_str(), clockring::clockTrusted(),
                             out, cap);
}

void settle(const calcore::DueRef* items, const uint8_t n, const bool snooze) {
  if (n == 0 || !loaded()) return;
  calcore::settle(*gState, items, n, clockring::nowUtc(), snooze, clockring::clockTrusted());
  commit();
}

void giveUp(const calcore::DueRef* items, const uint8_t n, const int64_t ringStartUtc) {
  if (n == 0 || !loaded()) return;
  calcore::giveUp(*gState, items, n, ringStartUtc, clockring::nowUtc(), clockring::deviceTz().c_str(),
                  clockring::clockTrusted());
  commit();
}

void onClockJump(const bool trustedBefore, const bool trustedNow) {
  if (!loaded()) return;
  calcore::onClockJump(*gState, clockring::nowUtc(), clockring::deviceTz().c_str(), trustedBefore, trustedNow);
  commit();
}

int32_t today() {
  if (!clockring::clockTrusted()) return -1;
  return calcore::dayOf(clockring::nowUtc(), clockring::deviceTz().c_str());
}

bool agendaRefreshDue() {
  begin();
  if (SETTINGS.sleepScreen != CrossPointSettings::SLEEP_SCREEN_MODE::AGENDA) return false;
  const int32_t day = today();
  return day >= 0 && day != gAgendaDay;
}

void agendaDrawn(const int32_t day) {
  gAgendaMagic = kAgendaMagic;
  gAgendaDay = day;
}

}  // namespace calring
