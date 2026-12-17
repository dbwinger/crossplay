#include "ClockRing.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <sys/time.h>

#include <cstdlib>
#include <cstring>
#include <ctime>

#include "../../activities/ActivityManager.h"
#include "../ClockFloor.h"
#include "../calendar/CalendarRing.h"
#include "ClockRingActivity.h"
#include "ClockStore.h"
#include "ClockZone.h"

#if !defined(SIMULATOR)
#include <esp_attr.h>
#endif

namespace clockring {
namespace {

constexpr char kPath[] = "/.crosspoint/clock.cfg";
constexpr unsigned long kTickMs = 1000;

// Which client armed the sleep timer, kept across deep sleep in RTC memory
// that boot does not clear, beside main.cpp's unattendedWakeMagic.
constexpr uint32_t kArmedForClock = 0xC10C4A11;
#if defined(SIMULATOR)
uint32_t gArmedFor = 0;
#else
RTC_NOINIT_ATTR uint32_t gArmedFor;
#endif
bool gWokeForClock = false;

clockcore::State gState;
bool gLoaded = false;
// The last tick's two clocks, to notice the wall clock jumping.
int64_t gLastUtc = 0;
int64_t gLastMs = 0;
bool gLastTrusted = false;
bool gWantsSleep = false;
unsigned long gLastTickMs = 0;

bool load(clockcore::State& out) {
  HalFile file;
  if (!Storage.exists(kPath) || !Storage.openFileForRead("CLOCK", kPath, file)) return false;
  const size_t size = file.size();
  if (size == 0 || size > clockstore::kMaxFileBytes) {
    LOG_ERR("CLOCK", "clock.cfg is %u bytes; ignoring it", static_cast<unsigned>(size));
    return false;
  }
  auto buf = makeUniqueNoThrow<char[]>(size);
  if (!buf) {
    LOG_ERR("CLOCK", "OOM: %u bytes for clock.cfg", static_cast<unsigned>(size));
    return false;
  }
  const int got = file.read(buf.get(), size);
  if (got <= 0) return false;
  return clockstore::parse(buf.get(), static_cast<size_t>(got), out);
}

bool save(const clockcore::State& s) {
  auto buf = makeUniqueNoThrow<char[]>(clockstore::kMaxFileBytes);
  if (!buf) {
    LOG_ERR("CLOCK", "OOM: %u bytes to save clock.cfg", static_cast<unsigned>(clockstore::kMaxFileBytes));
    return false;
  }
  const size_t n = clockstore::write(s, buf.get(), clockstore::kMaxFileBytes);
  if (n == 0) {
    LOG_ERR("CLOCK", "clock.cfg does not fit its budget");
    return false;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile file;
  if (!Storage.openFileForWrite("CLOCK", kPath, file)) return false;
  return file.write(buf.get(), n) == n;
}

}  // namespace

Zone deviceTz() {
  Zone zone;
  clockzone::currentZone(zone.rule, sizeof(zone.rule));
  return zone;
}

int64_t nowUtc() { return static_cast<int64_t>(time(nullptr)); }

int64_t nowMs() {
  struct timeval tv{};
  gettimeofday(&tv, nullptr);
  return static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}

bool clockTrusted() { return clockfloor::trusted(nowUtc()); }

void begin() {
  if (gLoaded) return;
  gLoaded = true;
  gWokeForClock = gArmedFor == kArmedForClock;
  gArmedFor = 0;
  gLastUtc = nowUtc();
  gLastMs = millis();
  gLastTrusted = clockTrusted();
  // Straight into gState: a State is ~1.2KB, too big for a stack copy.
  if (!load(gState)) {
    gState = clockcore::State{};
    return;
  }
  const uint8_t missedBefore = gState.missedCount;
  const int64_t newestBefore = missedBefore > 0 ? gState.missed[missedBefore - 1].atUtc : 0;
  clockcore::classifyAtBoot(gState, nowUtc(), deviceTz().c_str(), clockTrusted());
  // Only a newly missed ring is worth an SD write: the window start this also
  // moves is recomputed to the same answer on the next boot.
  const int64_t newestAfter = gState.missedCount > 0 ? gState.missed[gState.missedCount - 1].atUtc : 0;
  if (gState.missedCount != missedBefore || newestAfter != newestBefore) save(gState);
}

uint32_t secondsToNextRing() {
  begin();
  const int64_t now = nowUtc();
  // CALENDAR's alerts, and its agenda's midnight, ring and wake through here.
  const int64_t next =
      calcore::earliest(clockcore::nextRingUtc(gState, now, deviceTz().c_str(), clockTrusted()), calring::nextWakeUtc());
  if (next == 0) return 0;
  const int64_t wait = next - now;
  if (wait < 1) return 1;
  return clockcore::armSeconds(wait > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(wait));
}

uint32_t armWake(const uint32_t liveSeconds) {
  const uint32_t clock = secondsToNextRing();
  const uint32_t armed = clockcore::earliestSeconds(liveSeconds, clock);
  // A tie is Live's: its fetch is due either way.
  gArmedFor = (clock != 0 && (liveSeconds == 0 || clock < liveSeconds)) ? kArmedForClock : 0;
  return armed;
}

bool wokeForClock() {
  begin();
  return gWokeForClock;
}

bool dueNow() {
  begin();
  clockcore::DueItem items[1];
  if (clockcore::collectDue(gState, nowUtc(), deviceTz().c_str(), clockTrusted(), items, 1) > 0) return true;
  calcore::DueRef calendar[1];
  return calring::collectDue(calendar, 1) > 0;
}

bool tick(ActivityManager& am, GfxRenderer& renderer, MappedInputManager& input) {
  if (gWantsSleep) {
    gWantsSleep = false;
    return true;
  }
  const unsigned long ms = millis();
  if (ms - gLastTickMs < kTickMs) return false;
  gLastTickMs = ms;

  begin();
  const int64_t now = nowUtc();
  const bool trusted = clockTrusted();
  if (clockcore::clockJumped(gLastUtc, gLastMs, now, ms) || trusted != gLastTrusted) {
    LOG_INF("CLOCK", "the clock moved by %lld s", static_cast<long long>((now - gLastUtc) - (ms - gLastMs) / 1000));
    clockcore::onClockJump(gState, now, deviceTz().c_str(), gLastTrusted, trusted);
    save(gState);
    calring::onClockJump(gLastTrusted, trusted);
  }
  gLastUtc = now;
  gLastMs = ms;
  gLastTrusted = trusted;

  if (!dueNow()) return false;

  const char* current = am.currentActivityName();
  if (std::strcmp(current, ClockRingActivity::kName) == 0 || std::strcmp(current, "OtaUpdate") == 0 ||
      std::strcmp(current, "SdFirmwareUpdate") == 0) {
    return false;
  }
  auto ring = ClockRingActivity::create(renderer, input, /*fromTimerWake=*/false);
  if (!ring) {
    LOG_ERR("CLOCK", "OOM: ring screen");
    return false;
  }
  LOG_INF("CLOCK", "ringing over %s", current);
  am.pushActivity(std::move(ring));
  return false;
}

const clockcore::State& state() {
  begin();
  return gState;
}

clockcore::State& edit() {
  begin();
  return gState;
}

void commit() { save(gState); }

void requestSleep() { gWantsSleep = true; }

}  // namespace clockring
