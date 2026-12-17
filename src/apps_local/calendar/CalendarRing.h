#pragma once
// CALENDAR at run time: the one copy of the calendar, loaded once per boot,
// that the app edits and CLOCK's ring asks for alerts (clockring:: calls
// nextWakeUtc, collectDue, settle and giveUp; src/main.cpp calls only
// agendaRefreshDue). See docs/apps/calendar.md.
#include <cstdint>

#include "CalendarCore.h"

namespace calring {

constexpr const char* kPath = "/.crosspoint/calendar.cfg";

// Loads the file into PSRAM and files what came due while the device was off.
// Idempotent; every other call here makes it on first use.
void begin();
// False when the calendar could not be allocated: nothing rings, and the app
// says it could not load.
bool loaded();
// False when the file came from a newer firmware: it is shown, never saved.
bool writable();

const calcore::State& state();
calcore::State& edit();
// Writes the file atomically. False, logged, when it cannot.
bool commit();

// The next alert or snooze (possibly already past, when one is due now), or
// 0.
int64_t nextAlertUtc();
// The earlier of nextAlertUtc and, while the Agenda is the sleep screen, the
// next local midnight, when the agenda has to be redrawn.
int64_t nextWakeUtc();
uint8_t collectDue(calcore::DueRef* out, uint8_t cap);
void settle(const calcore::DueRef* items, uint8_t n, bool snooze);
void giveUp(const calcore::DueRef* items, uint8_t n, int64_t ringStartUtc);
void onClockJump(bool trustedBefore, bool trustedNow);

// The local day now, or -1 while the clock is untrusted.
int32_t today();

// The Agenda is the sleep screen, the clock is trusted, and the agenda on
// the panel was drawn for another day.
bool agendaRefreshDue();
// The Agenda draw says which day it drew; kept in RTC memory across sleep.
void agendaDrawn(int32_t day);

}  // namespace calring
