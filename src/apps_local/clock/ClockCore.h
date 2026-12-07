#pragma once

// The Clock app's model, and the arithmetic of when things ring.
//
// Everything is an absolute UTC instant, because deep sleep is a chip reset:
// a timer is its end, a stopwatch its start, an alarm its local hour and
// minute turned into the next instant on demand. Alarms are matched against a
// window, (lastCheckUtc, now], so an alarm due at the very second the device
// woke is in it, and an alarm the device already handled is not.
//
// Freestanding C++17: host-tests/clock drives all of it.

#include <cstdint>

namespace clockcore {

constexpr int kMaxTimers = 4;
constexpr int kMaxAlarms = 8;
constexpr int kMaxZones = 4;  // extra zones, besides the device's own
constexpr int kMaxLaps = 10;
constexpr int kMaxMissed = 8;
constexpr int kLabelMax = 24;  // bytes, including the NUL
constexpr int kZoneNameMax = 32;

constexpr int64_t kSnoozeSec = 540;
constexpr int64_t kRingGiveUpSec = 60;
// At boot, an instant further past than this is missed rather than rung.
constexpr int64_t kLateRingSec = 60;

enum : uint8_t { KindTimer = 0, KindAlarm = 1 };

struct Timer {
  int64_t endUtc = 0;
  uint32_t durationSec = 0;
  char label[kLabelMax] = {};
  bool used = false;
};

struct Alarm {
  uint8_t hour = 0;
  uint8_t minute = 0;
  uint8_t days = 0;  // bit 0 Sunday .. bit 6 Saturday; 0 rings once
  bool enabled = false;
  int64_t snoozeUntilUtc = 0;  // 0: no snooze pending
  char label[kLabelMax] = {};
  bool used = false;
};

struct Stopwatch {
  int64_t startMs = 0;  // when the current run began; meaningful while running
  int64_t accumMs = 0;  // every finished run, added up
  bool running = false;
  int64_t laps[kMaxLaps] = {};  // elapsed ms at each lap
  uint8_t lapCount = 0;
};

struct Missed {
  uint8_t kind = KindTimer;
  int64_t atUtc = 0;
  char label[kLabelMax] = {};
};

struct State {
  Timer timers[kMaxTimers];
  Alarm alarms[kMaxAlarms];
  Stopwatch stopwatch;
  char zones[kMaxZones][kZoneNameMax] = {};
  uint8_t zoneCount = 0;
  uint32_t lastDurationSec = 0;
  Missed missed[kMaxMissed];
  uint8_t missedCount = 0;
  int64_t lastCheckUtc = 0;  // alarms up to here are handled; 0 means never
};

struct DueItem {
  uint8_t kind = KindTimer;
  uint8_t index = 0;
};

// The alarm's next ring strictly after `fromUtc`: a pending snooze first,
// otherwise the next local hour:minute on an allowed weekday. In a DST gap,
// the first instant after the gap; in a DST overlap, the first of the two.
// 0 when unused or disabled.
int64_t nextAlarmUtc(const Alarm& a, int64_t fromUtc, const char* posixTz);

// The earliest timer end or alarm ring (possibly already past), or 0.
// Alarms count only when the clock is trusted.
int64_t nextRingUtc(const State& s, int64_t nowUtc, const char* posixTz, bool clockTrusted);

// Everything ringing at `nowUtc`, up to `cap` items. Returns the count.
uint8_t collectDue(const State& s, int64_t nowUtc, const char* posixTz, bool clockTrusted, DueItem* out, uint8_t cap);

// Answers a ring. Snooze moves each item kSnoozeSec on; dismiss frees timers,
// clears snoozes and spends once-alarms. Either way the window closes at now,
// unless the clock is untrusted: a window stamped in 2000 would make every
// alarm due the day the clock is set.
void settle(State& s, const DueItem* items, uint8_t n, int64_t nowUtc, bool snooze, bool clockTrusted);

// A ring nobody answered: each item moves to `missed` at the instant it rang
// (as seen from `ringStartUtc`, when the ring screen came up), then is
// settled as a dismiss at `nowUtc`.
void giveUp(State& s, const DueItem* items, uint8_t n, int64_t ringStartUtc, int64_t nowUtc, const char* posixTz,
            bool clockTrusted);

// Closes the alarm window at `nowUtc` without ringing anything: what setting
// the clock does, so jumping past an alarm does not ring it.
void markChecked(State& s, int64_t nowUtc, bool clockTrusted);

// On boot: whatever is more than kLateRingSec late moves to `missed` (the
// oldest dropped past kMaxMissed) and is settled as a dismiss.
void classifyAtBoot(State& s, int64_t nowUtc, const char* posixTz, bool clockTrusted);

// The wall clock moved by other than the time that passed (Set time, a Wi-Fi
// sync, an NTP correction): more than a few seconds between the two clocks.
bool clockJumped(int64_t lastUtc, int64_t lastMs, int64_t nowUtc, int64_t nowMs);

// After a jump: what the clock jumped over is missed, not rung late, as at
// boot. A clock that has only now become trusted misses nothing, because
// nothing was knowable before it: the window just opens at now.
void onClockJump(State& s, int64_t nowUtc, const char* posixTz, bool trustedBefore, bool trustedNow);

// Two "seconds until", where 0 means none: the sooner one that exists.
uint32_t earliestSeconds(uint32_t a, uint32_t b);

// The sleep timer for a ring `waitSec` away. The timer runs on the RC
// oscillator, about 1% off, so it is armed 2% (at least 5 s) early and the
// wake that finds nothing due re-sleeps the rest. 0 stays 0.
uint32_t armSeconds(uint32_t waitSec);

int64_t stopwatchElapsedMs(const Stopwatch& w, int64_t nowMs);

// --- Set time: a civil date and time, stepped a field at a time ------------

constexpr int kMinYear = 2025;
constexpr int kMaxYear = 2099;

struct Civil {
  int year = kMinYear;
  int month = 1;  // 1..12
  int day = 1;
  int hour = 0;
  int minute = 0;
};

enum Field : uint8_t { FieldYear, FieldMonth, FieldDay, FieldHour, FieldMinute };
constexpr int kFieldCount = 5;

int daysInMonth(int year, int month);

// One step of one field. Month, day, hour and minute wrap within their own
// range and leave the others alone; the year stops at kMinYear..kMaxYear.
// The day is clamped to the month afterwards, so 31 Jan + 1 month is 28 Feb.
void stepField(Civil& c, Field field, int delta);

// Where Set time opens: now in `posixTz` when the clock is trusted, otherwise
// midnight of `floorUtc`'s day (the build day), the earliest it can be.
Civil setTimeStart(int64_t nowUtc, bool trusted, int64_t floorUtc, const char* posixTz);

int64_t civilToUtc(const Civil& c, const char* posixTz);

}  // namespace clockcore
