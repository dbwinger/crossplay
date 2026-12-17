# Calendar

Events, reminders and tasks for one person, offline, with alerts that beep
and an agenda on the sleep screen. Daily tasks pay into
[CAMP TO EMPIRE](empire.md). On the Apps shelf beside CLOCK, on boards with a
buzzer: of the fork's devices that is the **reTerminal Sticky**. Its alerts
ring through CLOCK's ring, so a board without a buzzer has neither app. The
simulator has it too, so the screens can be drawn; its rings log instead of
beeping.

Design: [`docs/superpowers/specs/2026-12-16-calendar-design.md`](../superpowers/specs/2026-12-16-calendar-design.md).

## What it does

It opens on **Day**, today. DAY, WEEK and MONTH are the tabs under the band;
the side keys and the arrows step a day, a week or a month. Tapping a day in
Week or Month opens it.

- **Day** lists, in order: overdue reminders (on today), the day's tasks
  (daily, then one-off), then its schedule (all-day events first, then events
  and reminders by time). A task's box ticks it on today; a reminder's box
  marks that occurrence done on any day. Tapping an item opens it. A missed
  alert shows at the top with an OK that clears it. More rows than fit go
  behind MORE.
- **Week** shows each day's events and reminders and how many of its daily
  tasks were done.
- **Month** marks the days with items, today, and the days every daily task
  was done.
- **ADD** makes an event (a time and length, or all day; a repeat; an alert
  before it; a beep or not), a reminder (a time or none, which alerts at
  09:00; a repeat; a beep or not) or a one-off task. Titles are typed on the
  keyboard. Deleting a repeating event asks THIS ONE or ALL.
- **MENU** holds the daily tasks (a title and the weekdays each is due), the
  week's first day, the alert and beep a new event starts with, and
  **Agenda asleep**.

## Money

A daily task pays **$50** the first time it is ticked each day, a one-off
task **$50** once ever (the honor system), and ticking every daily task due
today pays a **$70** bonus once. Unticking does not take money back, and
ticking again pays nothing: the calendar keeps a ledger per day that survives
deleting and re-adding a task (`calcore::tickDaily`). The calendar is saved
before the wallet; if the wallet will not load, the tick stays and the day
says MONEY NOT PAID. See [`empire.md`](empire.md#money) for the wallet.

## How it alerts

CALENDAR rings through CLOCK's ring system (`clockring::`), which is the only
thing `src/main.cpp` knows how to wake for. `calring::` holds one copy of the
calendar in PSRAM, loaded once per boot, and answers CLOCK's questions:

- `clockring::secondsToNextRing` takes the earlier of the next CLOCK ring and
  `calring::nextWakeUtc` (the next alert or snooze, and the next local
  midnight while the Agenda is the sleep screen), so the sleep timer is armed
  for whichever comes first.
- `clockring::dueNow` is true when either has something due, and the ring
  screen lists both: SNOOZE and DISMISS answer every line on it.
- A clock that jumps (set by hand, or by NTP) refiles both.

An alert rings once per occurrence. One that came due while the device was
off, or that nobody answered within a minute, becomes **missed** and shows on
Day. An event alerts its lead before it starts (an all-day one at 09:00, or
09:00 the day before for 1 DAY BEFORE); a reminder at its time, or 09:00.

## The Agenda

Settings › Sleep screen › **Agenda** (value 10, pinned by `host-tests/notes`
beside NOTE's 8), or MENU › AGENDA ASLEEP in the app, which remembers the mode
it replaced and puts it back when switched off. It is drawn live from the
calendar each time the device sleeps: the date, the overdue reminders, the
day's tasks with their ticks, its schedule, and what was earned today. At
local midnight the sleep timer wakes the device, which redraws it and sleeps
again without lighting anything (`src/main.cpp`'s one Calendar seam). Turning
it on turns Quick Resume on Timeout and Live off, as NOTES does.

## The file

`/.crosspoint/calendar.cfg`, text, one record a line after `CALENDAR 1`. See
`CalendarStore.h` for the records. It fails open: a wrong header loads
nothing, a malformed or torn line is dropped and the rest still load. A file
written by a newer version is shown and never overwritten.
`/.crosspoint/calendar-asleep.txt` holds what the Agenda replaced.

## The code

| File | What it is |
| ---- | ---------- |
| `CalendarCore.{h,cpp}` | The calendar: items, repeats, alerts, ticks and the payout ledger. Freestanding, host-tested |
| `CalendarStore.{h,cpp}` | `calendar.cfg`'s text format. Freestanding, host-tested |
| `CalendarModels.{h,cpp}` | What Day and the Agenda list for a day, in the spec's order. Freestanding, host-tested |
| `CalendarScreens.{h,cpp}` | Every screen, as builders from a model. Freestanding, host-tested |
| `CalendarRing.{h,cpp}` | The one copy of the calendar at run time, and CLOCK's questions about it |
| `CalendarSleep.{h,cpp}` | The Agenda on the sleep screen, and switching it on and off |
| `CalendarActivity.{h,cpp}` | The app |

## What the simulator cannot show

It cannot arm a timer wake or beep, so these are checked on a Sticky:

1. An event with a 5-minute alert, and the Sticky asleep. It wakes and rings;
   DISMISS: it goes back to sleep.
2. The same alert while a book is open. It rings over the book; DISMISS: back
   on the same page.
3. A CLOCK alarm and an event in the same minute. One ring screen shows both,
   and SNOOZE snoozes both.
4. Agenda on, asleep across midnight. The agenda shows the new day by 00:01.
5. Five daily tasks ticked. The wallet rose by $320 (5 × $50, and $70).
6. `MEM` in the serial log stays level across five rings.
