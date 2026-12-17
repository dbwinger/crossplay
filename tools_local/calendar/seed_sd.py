#!/usr/bin/env python3
"""Seed a simulator SD card with a CALENDAR that has been used.

A layout judged against an empty calendar.cfg is a layout nobody will see
(AGENTS.md, "Three variants"). This writes, relative to today: a week of
events (one all-day, one weekly), two overdue reminders and one for later
today, five daily tasks with three ticked today, two open one-offs, and
twenty days of tick history.

    tools_local/calendar/seed_sd.py [sd-root]     # default: ./fs_agent
"""

import datetime
import os
import sys
import time

NONE, DAILY, WEEKLY, MONTHLY, YEARLY = range(5)
LEAD_MIN10 = 4
NO_TIME = -1


def main() -> int:
    root = sys.argv[1] if len(sys.argv) > 1 else "fs_agent"
    today = (datetime.date.today() - datetime.date(1970, 1, 1)).days
    now = int(time.time())
    lines = ["CALENDAR 1", "S 0 4 1", "C %d" % now]
    next_id = 1

    def take() -> int:
        nonlocal next_id
        next_id += 1
        return next_id - 1

    events = [
        (today, 9 * 60, 9 * 60 + 30, WEEKLY, "Team standup"),
        (today, 12 * 60 + 30, 13 * 60 + 30, NONE, "Lunch with Sam"),
        (today, 16 * 60, 17 * 60, NONE, "Dentist"),
        (today, NO_TIME, NO_TIME, NONE, "Mom's birthday"),
        (today + 1, 10 * 60, 11 * 60, NONE, "Car service"),
        (today + 2, 18 * 60 + 30, 20 * 60, NONE, "Book club"),
        (today + 4, NO_TIME, NO_TIME, NONE, "Trip to the lake"),
        (today + 5, 8 * 60, 9 * 60, NONE, "Farmers market"),
    ]
    for day, start, end, repeat, title in events:
        lines.append("E %d %d %d %d %d %d 1 0 - %s" % (take(), day, start, end, repeat, LEAD_MIN10, title.upper()))

    reminders = [
        (today - 2, 9 * 60, "Renew library books"),
        (today - 1, NO_TIME, "Call the plumber"),
        (today, 19 * 60, "Take out the recycling"),
    ]
    for day, minute, title in reminders:
        lines.append("R %d %d %d %d 1 %d - 0 %s" % (take(), day, minute, NONE, day, title.upper()))

    daily = ["Make the bed", "Read 20 minutes", "Walk 30 minutes", "Practice piano", "Inbox to zero"]
    daily_ids = [take() for _ in daily]
    for task_id, title in zip(daily_ids, daily):
        lines.append("D %d 127 %s" % (task_id, title.upper()))

    for title in ["Return the parcel", "Fix the bike light"]:
        lines.append("O %d %d -1 0 %s" % (take(), today - 1, title.upper()))

    for back in range(20, 0, -1):
        ticked = daily_ids[: (back * 7) % 6]
        lines.append("H %d %s" % (today - back, ",".join(map(str, ticked)) or "-"))
    lines.append("H %d %s" % (today, ",".join(map(str, daily_ids[:3]))))
    lines.append("P %d %s" % (today, ",".join("%d:0" % i for i in daily_ids[:3])))
    lines.append("B -1")
    lines.insert(2, "N %d" % next_id)

    path = os.path.join(root, ".crosspoint")
    os.makedirs(path, exist_ok=True)
    with open(os.path.join(path, "calendar.cfg"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("seeded %s/.crosspoint/calendar.cfg: %d lines" % (root, len(lines)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
