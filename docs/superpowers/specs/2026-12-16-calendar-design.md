# Calendar: design

Status: built on `feature/calendar`, not yet on a device. Branch cut from
`feature/task-money` at 356e5c2b. That branch has CLOCK, CAMP TO EMPIRE and
NOTES paying into the wallet, and this app needs all three. This is the
second project the [Clock design](2026-12-06-clock-design.md) promised in its
last section.

## Intent

The owner's brief is the PDF "Calendar app for sticky": **a version of Google
Calendar for offline, e-paper use on the reTerminal Sticky**, to help one
person be productive, remember things, get things done on time, and be places
on time. In the brief's words, it should have at least:

- reminders
- events
- daily tasks, which give points for Camp to Empire
- a calendar viewer by month, week and day
- reminders with a sound (the buzzer)
- settings
- if possible, a widget for the home screen

The brief also says reminders should work "basically the same as on Google
Calendar", and that each reminder or event has an option to beep or not.

The calendar belongs to **one person, the owner**: one set of tasks, one
wallet, one city.

The brief includes **daily tasks** because the calendar is also a chore
chart that pays into CAMP TO EMPIRE.

## Goals

- **Events:** a title, a date, and a start and end time or all-day. An event
  can repeat. It has an alert some time before its start, and the alert can
  beep or stay silent.
- **Reminders:** a title, a date, and an optional time. A reminder can repeat
  and can beep or stay silent. Like Google Calendar, a reminder that is not
  marked done carries over to the next day, and the day after, until it is
  done.
- **Daily tasks** (owner's decision): a list that **refreshes every day**.
  Each task pays **$50** into the wallet when ticked. Ticking **every** daily
  task scheduled for the day pays a **$70** bonus.
- **One-off tasks** (owner's request, "random tasks"): a task added to one day
  only. It pays **$50** when ticked, on the honor system like NOTES (owner's
  decision). An unfinished one-off task carries over until it is done.
- **Views:** month, week and day. Tapping a day in month or week opens it.
- **Ringing** through CLOCK's ring system (owner's decision, approach A
  below). It wakes the Sticky, rings over any open app, and offers Snooze and
  Dismiss.
- **Settings.**
- **A home-screen widget**, delivered as an agenda on the sleep screen (see
  Decided).

## Non-goals

- Google Calendar sync, accounts, invitations, or anything over the network.
- More than one person: no "who" on an item, no per-person wallets.
- Colors or calendar categories. The panel is black and white.
- A time zone per event. Everything is in the device's own zone, like CLOCK's
  alarms.
- The X4 Pro. It has no buzzer, so CALENDAR is registered exactly where CLOCK
  is (`FREEINK_CAP_BUZZER || SIMULATOR`).
- Locations, attachments, notes on an event beyond its title.
- Paying for events or reminders. Only tasks pay.

## Anti-goals: it works and is still a failure if

- An event alert comes due while a book is open and does not ring until the
  device sleeps. CLOCK already solved this; going around its ring system
  would bring the bug back.
- Two parts of the firmware fight over the sleep timer, and one of them
  misses its wake.
- Yesterday's ticks still show on this morning's daily list, or the sleep
  screen on the fridge shows yesterday's agenda all morning.
- A daily task can be ticked, unticked and ticked again for more money, or
  the $70 bonus can be earned twice in a day.
- A calendar bug damages `wallet.json` and the city's money is lost.
- Adding "dentist Thursday 3pm" takes more than one form screen plus typing
  the title.

## Constraints

Everything in the Clock design's Constraints section applies unchanged:
- deep sleep is a chip reset
- new files, few seams
- the wake timer is shared with Live
- three screen variants before building
- touch first, with the keys as aliases
- no Sticky simulator env
- a fresh worktree needs `git submodule update --init`

On top of that:

- **The wallet is shared.** `src/apps_local/wallet/` is read fresh, changed
  and written back by each app, atomically, failing closed when Damaged
  (`WalletCore.h`). The calendar follows the same pattern as
  `NotesActivity.cpp:373`: save the calendar first, then pay.
- **CLOCK's scheduler is the only thing that rings.** `clockring::` is the one
  module `src/main.cpp` calls (eight lines marked `fork-local seam: Clock`).
  Calendar alerts reach `main.cpp` through it, never through new `main.cpp`
  lines of their own. The one exception is the agenda's midnight redraw (see
  Calls made after the builder check). `host-tests/clock` fails any unmarked Clock line in
  `main.cpp`, and `host-tests/live` holds the timer chain. Both must still
  pass.
- **An untrusted clock** (`clockfloor::trusted()` false) is a real state on
  this device.
- **The sleep-screen enum is persisted.** `SLEEP_SCREEN_MODE::NOTE` is pinned
  at 8 because devices have it saved, and `host-tests/notes` guards that. A
  new mode needs the same care and its own seams-table row.
- **All user-facing text goes through `tr()`**, in
  `lib/I18n/translations/english.yaml`.

## Approaches considered

- **A. A new CALENDAR app on the Apps shelf that rings through CLOCK's
  `clockring::`. Chosen by the owner.** It has its own file on the card.
  `clockring::` asks the calendar core for its next alert and for what is due,
  so a calendar alert wakes the Sticky and rings over any app with the same
  Snooze/Dismiss screen. That makes one ring path and one sleep timer, and
  changes only code inside `src/apps_local/clock/`.
- **B. More tabs inside CLOCK.** Least new plumbing, but CLOCK's band already
  holds four tabs. Month, week and day views plus task lists would make it one
  crowded app, and the calendar would hide behind "Clock".
- **C. A standalone CALENDAR with its own wake.** It would leave CLOCK alone
  but add a third client of the sleep timer, plus a second ring screen and
  buzzer driver. The Clock design said to revisit a shared wake registry if a
  third client appeared; A avoids needing one.

## Decided

The owner decided the goals, the payouts, single-person scope and approach A.
The rest of this section is the designer's calls, stated to the owner while
brainstorming and not objected to.

### Entry

- Everything is **typed on the Sticky**, with the on-screen keyboard or the
  Bluetooth keyboard module (`src/apps_local/learn/LearnKeyboard`, as LEARN
  uses it). No phone or web form.
- Adding an event or reminder is **one form screen**: title (keyboard), date,
  time or all-day, repeat, alert, beep. Date and time are stepped like CLOCK's
  Set time (`clockcore::stepField`), not typed. The date starts on the day the
  form was opened from.

### Events

- Fields: title; date; start and end time, or all-day; repeat (none, daily,
  weekly, monthly, yearly); alert (none, at start, 5, 10, 15 or 30 minutes
  before, 1 hour before, 1 day before); beep on or off.
- An all-day event's "1 day before" alert, and its "at start" alert, ring at
  09:00 local on the relevant day, as Google Calendar does by default.
- A monthly repeat on the 29th to 31st skips months that lack that day, and a
  yearly repeat on 29 February rings only in leap years, as Google Calendar
  does.
- Editing a repeating event changes the whole series. Deleting one offers
  **this one** or **all**. "This one" is stored as an exception date on the
  series.

### Reminders

- Fields: title; date; optional time; repeat (as events); beep on or off. A
  reminder with a time alerts at that time. One without a time alerts at
  09:00 if beep is on.
- **Done** is per occurrence. An occurrence not done stays on every later day
  under "overdue", above that day's own reminders, until it is marked done.
  For a repeating reminder each occurrence carries over on its own; marking
  the newest done does not clear older ones.

### Daily tasks

- A daily task has a title and the **weekdays it appears on** (default: every
  day), stored like an alarm's `days` bitmask.
- At local midnight the day's list is simply a new day. Ticks belong to a
  date, so nothing needs resetting. An unticked task from yesterday is not
  carried over and costs nothing; it just didn't earn.
- **Pays $50 once per task per day.** Each task records the last day it paid.
  Unticking and re-ticking on the same day pays nothing more; unticking takes
  nothing back.
- **The $70 bonus** is paid once per day, when the last unticked daily task
  scheduled for that day is ticked, and only on a day with at least one daily
  task. It is recorded by day; unticking afterwards takes nothing back.
  One-off tasks never count toward it.
- Ticking is allowed only for **today**. Past and future days show their
  daily tasks read-only, past days with the ticks they got.
- A completed daily task is **not a study day**. Houses in CAMP TO EMPIRE
  still fill only from LEARN.

### One-off tasks

- A one-off task has a title and the day it was added to. It sits in that
  day's task list under the daily tasks, and carries over day to day until
  ticked, like a reminder.
- **Pays $50 once**, the first time it is ticked. Unticking and re-ticking
  pays nothing more (stricter than NOTES, which pays on every empty-to-ticked).
  Honor system: anyone can add one and tick it.

### Wallet

- New in `WalletCore`: `kDailyTaskPay = 50`, `kOneOffTaskPay = 50`,
  `kDailyBonus = 70`, and `recordCalendarTask(Wallet&, int32_t today,
  int32_t amount)` (or one call per kind). New counted fields: daily tasks
  done, one-off tasks done, bonuses earned. An older app keeps unknown lines
  verbatim, so older firmware does not lose them. `host-tests/wallet` covers
  them.
- The calendar file records what was paid (each daily task's last-paid day,
  each one-off task's paid flag, the last bonus day), so the "once" rules are
  enforced by the calendar, and a reinstall or a damaged wallet cannot double
  pay.
- A **Damaged** wallet pays nothing. The tick is still saved, and the task
  list says the money could not be paid, the same rule NOTES follows.
- `docs/apps/empire.md`'s Money table gets the three new rows.

### Ringing

- `clockring::` gains the calendar as a second source. For the next ring it
  takes the earlier of its own and the calendar core's next alert. For "what
  is due" it collects both, and the ring screen lists both. `DueItem` gains
  calendar kinds. Snooze and Dismiss behave as for alarms. A snoozed calendar
  alert stores its own absolute snooze time, like `Alarm::snoozeUntilUtc`.
- **Beep off** means the alert never rings: the item just shows in the views
  and on the agenda. **Beep on** rings with CLOCK's pattern.
- Missed alerts follow CLOCK's rule: more than 60 s late at boot is recorded
  as missed, not rung late. Missed calendar alerts show in CALENDAR's day view
  with an OK that clears them; CLOCK's missed list stays CLOCK's.
- With an **untrusted clock**, nothing rings, the app's band says TIME NOT
  SET with a way into CLOCK's Set time, and ticking tasks is disabled, since
  there is no "today" to pay for.

### Views

- **Month:** a grid of the month, with a mark on days that have events or
  reminders, and today highlighted. Arrows or side keys page months.
- **Week:** seven columns with each day's timed items in order and all-day
  items on top.
- **Day:** overdue reminders, then the day's tasks (daily, then one-off), then
  a timeline of events and reminders. ADD offers event, reminder or task.
- CALENDAR opens on **Day, today**. Tapping a day in Month or Week opens Day.
- Daily tasks are managed (add, rename, weekdays, delete) from a **Daily
  tasks** screen reached from Settings or the task section.

### The widget: an agenda on the sleep screen

- The home screen is upstream's menu and has no place for a widget. The
  Sticky shows its sleep screen most of the time, so the widget is a new
  sleep-screen choice, **Agenda**. It shows the date, today's events and
  reminders, overdue reminders, and today's tasks with their ticks.
  CALENDAR's Settings switches it on in one tap, like NOTES' "show on sleep
  screen", remembering the mode it replaced.
- **It must not go stale.** While Agenda is the sleep screen, the sleep timer
  is also armed for the next **local midnight** (and the screen is redrawn
  after any ring from sleep). The wake redraws the agenda and goes straight
  back to sleep. That is one extra wake a day, through the same
  earliest-of-the-sources choice `clockring::` already makes.

### Settings

Week starts Sunday or Monday; default alert for new events; default beep on
or off; Agenda on the sleep screen on or off; Daily tasks.

### The file

`/.crosspoint/calendar.cfg`, text, a `CALENDAR 1` header then one record a
line, written atomically, failing open like `clock.cfg`: a malformed line is
dropped, the rest load. A file from a newer version is read but never
written.

### Calls made after the builder check (the owner can overturn them)

- **Every item has a stable id.** Payment and tick records key on the id, not
  the title, so renaming a task changes nothing about what it has been paid.
- **What was paid today outlives the task.** The file keeps a per-day ledger
  of daily-task ids paid. Deleting a task and adding it back, with the same
  title or a new one, does not pay twice on the same day. The bonus is still
  judged against the daily tasks scheduled for today at the moment of the
  last tick. Deleting today's hard ones to reach it is possible, and it falls
  under the same honor system the owner chose for one-off tasks.
- **Past days show their ticks.** The file keeps a tick history for daily
  tasks for the last **35 days**, so Month, Week and Day show what got done
  on any day still on screen. Older history is dropped on save.
- **A reminder rings once, on its own date and time.** Carrying over is only
  visual (the "overdue" section and the agenda). It does not ring again on
  later days. That matches Google Calendar.
- **One copy of the calendar in RAM.** A `calring`-style module owns it,
  loaded once per boot like `clockring::`, with `edit()` and `commit()`.
  CALENDAR edits it through that module, and `clockring::` asks it for the
  next alert and what is due. Nothing re-reads the card per ring check. The
  arrays go in PSRAM (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)` through the
  nothrow pattern), since they are far beyond the 1.2KB clockring keeps in
  internal RAM.
- **The midnight agenda redraw is one new marked seam in `main.cpp`**, not a
  silent mode of the ring screen. Today a Timer wake with nothing due goes
  back to sleep without booting the UI (`main.cpp` ~1030-1060), and the only
  path that draws is the ring's. Teaching `ClockRingActivity` to repaint the
  sleep screen would change what "due" means for CLOCK and its tests. So the
  Timer-wake case gains one `fork-local seam: Calendar` branch. When
  `clockring::` reports an agenda redraw is due, the branch boots as far as
  the sleep screen needs, draws it and sleeps again. The midnight instant
  joins the earliest-wake choice inside `clockring::`, so the arming lines do
  not change. The branch gets its own `LOCAL_SCOPE.md` row, and
  `host-tests/clock`'s marker check learns the new marker. This replaces the
  earlier "no new lines in `main.cpp`" constraint for this one case.

## Left to the builder

- The record format, field encoding (titles may contain any UTF-8 the
  keyboard can type), and caps on how many events, reminders, daily tasks and
  one-off tasks exist. Pick caps generous for one person (hundreds of events,
  a few dozen daily tasks), and justify where the arrays live (PSRAM is
  available on the S3; the per-boot `clockring::` state is ~1.2KB).
- How the calendar core answers "next alert after T" and "due in (T1, T2]"
  efficiently across repeats and exceptions, freestanding and host-tested in
  `host-tests/calendar/`, including DST days, month-end and leap-year
  repeats, all-day alerts, carry-over and the pay-once rules.
- The exact split between `clockring::` and the calendar core, as long as
  `main.cpp` gains only the one marked agenda seam and the Clock and Live host
  tests pass.
- The sleep-screen enum value for Agenda and the seams it needs, following the
  NOTE precedent and adding its row to `LOCAL_SCOPE.md`.
- Screen layouts. Each new screen gets the three-variant render against a
  seeded card, per `AGENTS.md`.
- Title length cap, the 09:00 default if it fits the screens better as a
  setting, and how overdue reminders are capped on the agenda when there are
  many.
- `docs/apps/calendar.md`, the apps README row, and the hardware checklist for
  what the simulator cannot show (a ring from sleep, the midnight redraw).
