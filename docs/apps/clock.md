# Clock

Alarms and timers set on impulse, a clock with other time zones, a stopwatch,
and a way to set the time by hand. On the Apps shelf, on boards with a buzzer:
of the fork's devices that is the **reTerminal Sticky** (GPIO48). The X4 Pro
has neither a buzzer nor a vibration motor, so an alarm there would be a
screen nobody is looking at, and CLOCK is not on its shelf. The simulator has
it too, so the screens can be drawn; its rings log instead of beeping.

Design: [`docs/superpowers/specs/2026-12-06-clock-design.md`](../superpowers/specs/2026-12-06-clock-design.md).

## What it does

Four tabs under the band, the open one filled; the side keys step through
them.

- **CLOCK**: the device's own zone large, with the date, and up to four other
  zones by city with `+1` / `-1` when their day differs. ADD ZONE opens a
  picker over the firmware's timezone table (`src/util/Timezones.h`, the one
  Settings › Clock uses, with daylight saving); tapping a zone puts it on the
  list or takes it off. SET TIME steps the date and time in the device's zone
  and writes the RTC. A missed ring shows here, with an OK that clears it.
- **ALARM**: up to eight alarms, a time and the weekdays it rings on (none:
  once). The row opens the editor, the chip turns it on or off. A label is
  optional, typed on the keyboard, and shows on the ring.
- **TIMER**: opens on the last duration used, +1 / +5 / +10 minutes, RESET,
  START. Up to four run at once, each with CANCEL.
- **WATCH**: a stopwatch with up to ten laps, whole seconds.

## How it rings

The schedule lives in `clockring::` (`ClockRing.{h,cpp}`), not in the app: it
is what rings while a book is open or the device is asleep. It is loaded once
per boot from `/.crosspoint/clock.cfg` and is the only Clock code
`src/main.cpp` calls, at eight lines marked `fork-local seam: Clock`:

| Where | What |
| --- | --- |
| `setup()`, above the boot-kind line | `clockring::begin()`: load the file, file anything that came due while the device was off |
| the boot-kind line | a timer wake that finds a ring due (`ringOnWake`) is attended, not Live's unattended wake |
| the `Timer` wake case | `ringOnWake` breaks out before Live's check; otherwise the next wake is the earlier of Live's and the next ring |
| the routing chain | `ringOnWake` routes straight to `ClockRingActivity` |
| `enterDeepSleep()`, `resleepTimerMicros()` | the timer is armed for the earlier of Live's check and the next ring (`clockcore::earliestSeconds`) |
| `loop()`, after the USB drive's early return | `clockring::tick()` once a second pushes the ring screen over whatever is open |

So a ring arrives three ways. Asleep, the timer wakes the Sticky, it boots
straight to the ring, and after an answer it goes back to sleep. Awake in
another app, the ring screen is pushed over it and popped on an answer, so a
book is on the page it was. Awake as a USB drive, nothing runs, and the ring
comes the moment the card is handed back; it also holds off over a firmware
update.

The ring beeps 2000 Hz, four short beeps and a pause, until SNOOZE (nine
minutes) or DISMISS; any side key snoozes, Confirm and Back dismiss. After a
minute with no answer it gives up and records the ring as missed.

`host-tests/clock` reads `main.cpp` and fails any Clock line that is not
marked, and `host-tests/live` still holds the timer chain it always did. The
seams are in `LOCAL_SCOPE.md`; check them by name after every upstream sync.

## When things ring

Everything is an absolute UTC instant, because deep sleep is a chip reset. A
timer is its end; an alarm is its local hour and minute, turned into the next
instant through the device's zone rule on demand (`clockcore::nextAlarmUtc`):

- **Daylight saving.** On the spring-forward day an alarm in the gap rings at
  the first minute after it (02:30 rings at 03:00); on the fall-back day it
  rings at the first of the two 01:30s, once.
- **The window.** An alarm is due when its next instant after the last check
  (`lastCheckUtc`) is at or before now. Answering a ring, saving or switching
  on an alarm, and setting the time all close the window at now, so setting
  the clock past an alarm does not ring it.
- **Missed.** At boot, anything more than 60 s late was missed while the
  device was off or flat: it is recorded, not rung late. A repeating alarm
  simply moves on to its next day.
- **An untrusted clock** (`clockfloor::trusted`, below the build day) rings no
  alarms and the CLOCK tab says TIME NOT SET. Timers and the stopwatch are
  relative, so they still work.

## The file

`/.crosspoint/clock.cfg`, text, one record a line after `CLOCK 1`. See
`ClockStore.h` for the records. It fails open: a wrong header loads nothing,
a malformed or torn line is dropped and the rest still load.

## What the simulator cannot show

It cannot arm a timer wake, so a ring from sleep, and Set time (the
simulator's clock is the host's), are checked on a Sticky:

1. Set a 2-minute timer and put the Sticky to sleep. It wakes, beeps and shows
   the ring. DISMISS: it goes back to sleep.
2. Set an alarm 3 minutes out and open a book. It rings over the book.
   DISMISS: back on the same page.
3. SNOOZE a ring from sleep. It rings again nine minutes later.
4. Set the time by hand with Wi-Fi off. Alarms ring at the new time.
5. Heap in the serial log (`MEM`) stays level across five rings.
