#pragma once

// Today's agenda on the sleep screen (Settings > Sleep screen > Agenda): the
// calendar's widget, since the Sticky shows its sleep screen most of the time
// and the home screen has no place for one. Drawn LIVE from the calendar when
// the device goes to sleep, and again at local midnight (calring::nextWakeUtc
// arms the wake; src/main.cpp's one Calendar seam repaints).
//
// CALENDAR's Settings switches it on in one tap, like NOTES' "show on sleep
// screen": /.crosspoint/calendar-asleep.txt keeps the sleep mode and Quick
// Resume setting it replaced, so switching it off puts back what was there.

class GfxRenderer;

namespace calendar {

constexpr const char* kAsleepFile = "/.crosspoint/calendar-asleep.txt";

// What the Agenda replaced; -1 for not recorded.
struct AsleepChoice {
  int previousMode = -1;
  int previousQuickResume = -1;
};
bool readAsleep(AsleepChoice& out);
bool writeAsleep(const AsleepChoice& choice);
void clearAsleep();

// Is the Agenda the sleep screen?
bool agendaOn();
// Switches the Agenda on (remembering what it replaced, turning Quick Resume
// and Live off as NOTES does) or off (putting back what it replaced). False,
// having changed nothing, when the card will not take the change.
bool setAgenda(bool on);

// Draws today's agenda into the renderer's buffer and returns true; the
// caller puts it on the panel. False, having drawn nothing worth keeping, when
// the calendar did not load or the clock is unset, so the caller falls back to
// the default sleep screen.
bool drawAsleep(GfxRenderer& renderer);

}  // namespace calendar
