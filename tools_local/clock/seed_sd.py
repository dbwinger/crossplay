#!/usr/bin/env python3
"""Seed a simulator SD card with a Clock app that has been used.

A layout judged against an empty clock.cfg is a layout nobody will see
(AGENTS.md, "Three variants"). This writes three extra zones, three alarms
(one repeating on weekdays, one once, one off), two running timers and a
running stopwatch with three laps, all relative to now, so a render shows
timers with time left on them.

    tools_local/clock/seed_sd.py [sd-root]     # default: ./fs_agent
"""

import os
import sys
import time


def main() -> int:
    root = sys.argv[1] if len(sys.argv) > 1 else "fs_agent"
    now = int(time.time())
    now_ms = int(time.time() * 1000)
    weekdays = 0b0111110
    lines = [
        "CLOCK 1",
        f"T {now + 7 * 60 + 12} 600 TEA",
        f"T {now + 42 * 60} 2700 ",
        "L 600",
        f"A 7 30 {weekdays} 1 0 WAKE UP",
        "A 18 0 0 1 0 CALL MOM",
        "A 6 15 127 0 0 ",
        f"W {now_ms - 83_000} 0 1 21000 47500 69250",
        "Z Tokyo / Seoul",
        "Z London / Dublin / Lisbon",
        "Z Los Angeles / Vancouver",
        f"C {now}",
    ]
    path = os.path.join(root, ".crosspoint")
    os.makedirs(path, exist_ok=True)
    with open(os.path.join(path, "clock.cfg"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"seeded {os.path.join(path, 'clock.cfg')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
