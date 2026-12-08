#pragma once

// /.crosspoint/clock.cfg, as text: one record a line after a `CLOCK 1`
// header, fields space-separated, a label (if the record has one) last and
// running to the end of the line.
//
//   T <endUtc> <durationSec> <label>                         a running timer
//   L <lastDurationSec>                                      the timer screen's start
//   A <hour> <minute> <days> <enabled> <snoozeUntilUtc> <label>
//   W <startMs> <accumMs> <running> <lap ms>...              the stopwatch
//   Z <zone name>                                            an extra world-clock zone
//   M <kind> <atUtc> <label>                                 something missed
//   C <lastCheckUtc>                                         where the alarm window opens
//
// It fails open. A wrong header loads nothing. A line that is malformed, out
// of range, past its record's cap, or not ended by a newline (a torn write)
// is dropped, and every other line still loads.
//
// Freestanding: host-tests/clock drives it.

#include <cstddef>

#include "ClockCore.h"

namespace clockstore {

constexpr size_t kMaxFileBytes = 2048;

// Fills `out` from `text`. False, with `out` left empty, on a bad header.
bool parse(const char* text, size_t len, clockcore::State& out);

// Bytes written to `buf`, or 0 when `cap` cannot hold all of it.
size_t write(const clockcore::State& s, char* buf, size_t cap);

}  // namespace clockstore
