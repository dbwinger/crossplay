# Clock: design

Status: built on `feature/clock`; see [`docs/apps/clock.md`](../../apps/clock.md) for the app as it is. Branch `feature/clock`, cut from `xteink` at
c3ea2419. The first of two projects: **Clock** (this document), then
**Calendar** (events and reminders, brainstormed separately; see the last
section).

## Intent

A Clock app on the Apps shelf, for the **Seeed reTerminal Sticky**. In the
owner's words, it is mostly for **random alarms and timers**: set on impulse,
for this afternoon or for twenty minutes from now. A clock face is a nice
extra, and it should show **several time zones**. The owner also asked to
**set the time by hand**, because otherwise the clock is right only after a
Wi-Fi sync.

The Sticky is the device because it can make a sound. It has a passive buzzer
on GPIO48 (`FREEINK_CAP_BUZZER`, `freeink-sdk/libs/hardware/Buzzer`), and
nothing in the fork drives it yet. The X4 Pro has neither a buzzer nor a
vibration motor (`FREEINK_CAP_HAPTIC` is Metalio-only), so an alarm there would
be silent.

## Goals

- **Timer:** set a duration in a few taps and start it. Several timers can run
  at once. A timer keeps running while the Sticky sleeps, and the end of a
  timer wakes it.
- **Alarms:** a time of day, optionally repeating on chosen weekdays, with an
  optional label. An alarm rings whether the Sticky is asleep, in the Clock
  app, or in any other app, including the reader.
- **Ringing:** the buzzer beeps and a full-screen ring screen shows what is
  ringing, with **Snooze** and **Dismiss**. It gives up after about a minute if
  nobody answers.
- **Stopwatch:** start, stop, lap, reset. It keeps counting through sleep.
- **World clock:** one large clock for the device's own zone, and a few
  smaller ones for zones the owner adds, each labeled with its city.
- **Set time by hand:** step the date, hour and minute in the device's own
  zone, and write the result to the RTC.

## Non-goals

- Reminders and calendar events. They are the second project. Its one
  dependency on this project is the scheduler (below), which is why Clock is
  built first.
- The X4 Pro and the other boards. The app is registered only where
  `FREEINK_CAP_BUZZER` is set, and among the fork's shipped devices that is
  only the Sticky.
- Changing upstream's Settings › Clock screen. Manual time-setting lives in
  this app. A manual-set row in Settings would be a good separate upstream
  contribution.
- Network time beyond what already exists ("Sync now" in Settings, and the
  Wi-Fi join resync below the build-date floor).

## Anti-goals: it works and is still a failure if

- An alarm comes due while the owner is reading and does not ring until the
  device happens to sleep.
- A running timer or stopwatch is wrong, or reset, after the device sleeps and
  wakes (deep sleep is a chip reset).
- Ringing replaces the book or game that was open, so dismissing it lands on
  Home or the shelf instead of back where the owner was.
- Setting a timer takes a form: several screens, or a keyboard, for "ten
  minutes".
- The app quietly trusts a clock that `clockfloor::trusted()` says cannot be
  today. It has to say the time is unset, and point at Set time.

## Constraints

- **Deep sleep is a chip reset.** Every running thing is stored on the SD
  card as an absolute UTC epoch: a timer's end, a stopwatch's start and its
  accumulated pauses, an alarm's next ring. Nothing lives only in RAM.
  `halClock` is the time source, and it keeps UTC on the RTC
  (`lib/hal/HalClock.h`).
- **Fork rule: new files, few seams** (`LOCAL_SCOPE.md`). The app lives in
  `src/apps_local/clock/`, and its logic is freestanding and host-tested in
  `host-tests/clock/`. Every edit to an upstream file is added to the seams
  table in `LOCAL_SCOPE.md`.
- **The wake timer is shared with Live.** `src/main.cpp` arms the ESP timer
  wake through `startDeepSleepArmed()` with Live's next check
  (`main.cpp:~690`, `~1040`, `resleepTimerMicros()` at `~488`), and
  `host-tests/live` reads that chain. The simulator cannot arm a timer
  (`CROSSPLAY_CAN_ARM_TIMER` is 0 there), so the sleep-wake ring can only be
  verified on hardware.
- **The screen-design rule** (`AGENTS.md`, `docs/building-apps.md`). Each new
  screen is drawn in three variants behind a `-DCLOCK_VARIANT` macro and
  rendered with `sim-shot.sh` against a seeded SD card. The variants are shown
  side by side, and the macro is deleted when one is chosen.
- **The Sticky's input.** Touch is primary, and the three keys are aliases
  (`docs/buttons.md`). Back is the left-edge swipe. Leave through
  `shelf::leave()`.
- **The Sticky keeps time through sleep.** It is in `FREEINK_CAP_RTC`
  (`freeink-sdk/libs/hardware/BoardConfig/include/BoardConfig.h`), and the
  ESP timer wake is armed in microseconds. A ring from sleep is late only by
  the boot-to-first-paint time, a few seconds, which is acceptable.
- **No Sticky simulator env exists.** `platformio.sim.ini` has `simulator`,
  `simulator_x3`, `simulator_picco` and `simulator_x4_pro`, and none of them
  sets a `FREEINK_DEVICE_*` flag. All of them draw the same 800x480 panel.
- **A fresh worktree needs the SDK submodule.** `freeink-sdk` is a git
  submodule that `git worktree add` leaves empty. Run
  `git submodule update --init` before the first build.

## Approaches considered

How an alarm gets to ring was the one real decision. An alarm has to ring in
three situations: the Sticky asleep, the Clock app open, and any other app
open.

- **A. Ring everywhere through one small scheduler. Chosen.** A freestanding
  module knows the next ring instant across all timers and alarms. Three hooks
  in `src/main.cpp`: arming sleep with the earlier of Live's wake and the next
  ring; on a timer wake, checking for a due ring before Live and booting far
  enough to show it; and a once-a-second poll in `loop()` that pushes the ring
  screen over whatever is open (`ActivityManager::pushActivity`), so dismissing
  it pops back to the same screen. Calendar reminders reuse it.
- **B. Ring only while asleep or inside the Clock app.** Needs no loop hook,
  but an alarm due while reading waits for the idle sleep, which can be many
  minutes late. Rejected: it fails the first anti-goal.
- **C. Generalize Live's wake into a shared wake registry.** Tidier long-term,
  but it rewrites Live's tested wake chain to gain one client. Rejected for
  now. If Calendar makes a third client, revisit it then.

## Decided

- **One app, "CLOCK", on the Apps shelf**, Sticky-only, with four sections:
  Clock (world clock), Alarms, Timer, Stopwatch. Set time is reached from the
  Clock section. How the sections are switched between (tabs, a menu, swipes)
  is a screen-design question, settled by the three-variant render.
- **The scheduler** (`src/apps_local/clock/`, freestanding) owns the saved
  list of timers and alarms and answers two questions: what rings next, and
  when. Alarms repeat on chosen weekdays, or ring once. The next ring is
  computed in the alarm's local time through the device's zone rule, so
  daylight saving is handled.
- **Ringing:** the buzzer through the SDK's `Buzzer` (via a HAL wrapper if the
  builder finds the HAL rule requires one), a repeating beep pattern for about
  a minute, and a ring screen with Snooze (a fixed interval, default 9
  minutes) and Dismiss. Several things due at once ring together on one
  screen.
- **World clock:** zones are chosen from upstream's curated table
  (`src/util/Timezones.h`, which carries POSIX rules with DST). Extra zones are
  stored by table **name**, not index: the table is append-only, but names are
  what the shelf and wake logic learned to store. While the app is open, the
  clocks refresh once a minute.
- **Set time:** a stepper screen for date, hour and minute in the device's
  zone. It writes the RTC through a new `HalClock` setter (one upstream seam
  in `lib/hal/HalClock.{h,cpp}`, `Rtc::set()` already exists) and drops
  HalClock's read cache. Setting a time at or after the build-date floor makes
  `clockfloor::trusted()` true, so Wi-Fi joins stop resyncing it, which is the
  existing rule.
- **The timer's start screen** opens on the last duration used, with quick-add
  steps (+1, +5, +10 minutes) and Start. No keyboard.
- **Text entry for an alarm's label** uses the existing on-screen keyboard
  (`KeyboardEntryActivity`). The label is optional, and the default is the
  time.

### Calls made after the builder check (the owner can overturn them)

- **Registered where `FREEINK_CAP_BUZZER || SIMULATOR`.** On the device that
  means the Sticky only. In the simulator it means the app can be rendered
  for the three-variant rule and driven by `sim-shot.sh`. The simulator's ring
  logs instead of beeping.
- **The wake decision stays in `main.cpp`.** At the two places that arm the
  timer, `main.cpp` takes the earlier of Live's seconds and the scheduler's.
  Neither module knows about the other, `resleepTimerMicros()` keeps its
  shape, and `host-tests/live` should keep passing unchanged. The scheduler
  answers "seconds until the next ring, or 0 for none".
- **A ring from sleep, then back to sleep.** On a timer wake that finds a due
  ring, boot as far as Live's new-message path does, push the ring screen,
  and when it is dismissed, snoozed or given up, go back to sleep the way
  `enterDeepSleep` always does. Nobody was using the device, so there is
  nothing to return to. A press of the power button wakes it as usual,
  through `shelf::resumeFromWake()`.
- **A ring while awake, over whatever is open.** The poll in `loop()` pushes
  the ring screen and pops back on Dismiss. It holds off, and the buzzer stays
  quiet, while a firmware update or SD update is writing flash, or while the
  device is a USB drive. It rings as soon as that screen ends. Everything
  else, the reader and games included, gets interrupted. That is the point.
- **Missed rings do not beep late.** A timer or alarm whose instant passed
  while the device was off, flat or below the clock floor shows as *Missed*
  in its list the next time the app opens, and the app shows a one-line
  notice. A timer that rang out with no answer is shown the same way. A
  repeating alarm simply moves on to its next day.
- **Snooze is stored as its own absolute ring time**, separate from the
  alarm's schedule, so it survives sleep and does not move a repeating
  alarm's next day.
- **No mute and no quiet hours.** An alarm you set on impulse is one you mean
  to hear, and a passive buzzer has no real volume control to offer, only
  pitch and duty. Add one later if the owner wants it.

## Left to the builder

- The file format and name under `/.crosspoint/` for the saved timers, alarms,
  stopwatch and zones, versioned and failing open, like `shelf-hidden.cfg`.
- Caps on how many timers, alarms and extra zones there can be (fixed arrays,
  no per-ring heap). Pick numbers that fit one screen.
- The beep pattern and pitch, and the exact give-up time.
- What the sleep screen shows while a timer is running (nothing new is fine).
- Whether the once-a-second poll in `loop()` reads the scheduler from RAM, or
  re-reads the file only when the Clock app has written it.
- How the timer-wake path in `setup()` boots into the ring screen: as far as
  Live's "a new message arrived" path goes, then push the ring.
- Host tests: next-ring computation across DST changes, weekday repeats,
  snooze, several things due at once, a stopwatch across a simulated sleep,
  and a clock below the floor.

## Calendar, the second project

Recorded so it is not lost. It is not designed here. Events and reminders are
**typed on the Sticky**, with the on-screen keyboard or the Bluetooth keyboard
module built for LEARN, with no account and no network sync. A reminder is a
note with a date and time that rings; an event can carry a reminder. Both ring
through this project's scheduler.
