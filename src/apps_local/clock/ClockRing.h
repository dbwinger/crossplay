#pragma once

// The Clock app's schedule at run time: the one module src/main.cpp calls.
//
// It holds the saved timers and alarms in RAM, loaded once per boot, and
// answers three questions for main.cpp: how long the device may sleep before
// something rings, whether something is ringing right now (a timer wake that
// should boot to the ring screen), and, once a second while awake, whether to
// put the ring screen over whatever is open. See docs/apps/clock.md.

#include <cstdint>

#include "ClockCore.h"

class ActivityManager;
class GfxRenderer;
class MappedInputManager;

namespace clockring {

// Loads /.crosspoint/clock.cfg and classifies what came due while the device
// was off. Idempotent; every other call here makes it on first use.
void begin();

// Seconds to arm the sleep timer for the next ring, or 0 when nothing is
// scheduled: early by clockcore::armSeconds' margin, at least 1.
uint32_t secondsToNextRing();

// The sleep timer for a sleep that Live also wants woken: the earlier of the
// two, remembering across the sleep whether it was the Clock's.
uint32_t armWake(uint32_t liveSeconds);

// This boot is a timer wake the Clock armed, not Live's: Live's check must not
// be told its own timer fired.
bool wokeForClock();

// Something is ringing now.
bool dueNow();

// Once a second at most: when something is due, pushes the ring screen over
// the open activity (never a second one, and not over a firmware update).
// Returns true once the ring screen asks for sleep: a ring that began on a
// timer wake has been answered.
bool tick(ActivityManager& am, GfxRenderer& renderer, MappedInputManager& input);

// The schedule as it is now. To change it, edit() it in place and commit(),
// which writes the file. In place because the whole schedule is ~1.2KB, too
// big for a stack copy.
const clockcore::State& state();
clockcore::State& edit();
void commit();

// Asked by the ring screen when it was opened by a timer wake and is done.
void requestSleep();

// The device's own zone rule, as HalClock applies it, copied: a world clock
// swapping TZ on another task is never seen.
struct Zone {
  char rule[64];
  const char* c_str() const { return rule; }
};
Zone deviceTz();
int64_t nowUtc();
// Wall-clock milliseconds, for the stopwatch: it survives a sleep on the RTC.
int64_t nowMs();
bool clockTrusted();

}  // namespace clockring
