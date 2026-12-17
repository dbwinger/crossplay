#pragma once
// /.crosspoint/calendar.cfg, as text: one record a line after a `CALENDAR 1`
// header, fields space-separated, a list as comma-separated numbers or `-`
// when empty, and a title (when the record has one) last, running to the end
// of the line.
//
//   E <id> <day> <startMin> <endMin> <repeat> <lead> <beep> <snoozeUntilUtc> <exceptions> <title>
//   R <id> <day> <timeMin> <repeat> <beep> <doneBefore> <doneAhead> <snoozeUntilUtc> <title>
//   D <id> <days> <title>                          a daily task
//   O <id> <day> <doneDay> <paid> <title>          a one-off task
//   H <day> <ids>                                  the daily tasks ticked that day
//   P <paidDay> <id:titleHash,...>                 the ledger
//   B <bonusDay>
//   M <kind> <id> <atUtc> <title>                  a missed alert
//   C <lastCheckUtc>
//   N <nextId>
//   S <weekStartsMonday> <defaultLead> <defaultBeep>
//
// Minutes of -1 are an all-day event or an untimed reminder.
//
// It fails open. A wrong header loads nothing. A line that is malformed, out
// of range, past its record's cap, or not ended by a newline (a torn write)
// is dropped, and every other line still loads.
//
// Freestanding: host-tests/calendar drives it.
#include <cstddef>

#include "CalendarCore.h"

namespace calstore {

// A calendar at every cap writes ~80KB.
constexpr size_t kMaxFileBytes = 96 * 1024;

// Fills `out` from `text`. False, with `out` left empty, on a bad header.
bool parse(const char* text, size_t len, calcore::State& out);
// Bytes written to `buf`, or 0 when `cap` cannot hold all of it.
size_t write(const calcore::State& s, char* buf, size_t cap);
// False for a file from a newer version: read it, never write over it.
bool writable(const char* text, size_t len);

}  // namespace calstore
