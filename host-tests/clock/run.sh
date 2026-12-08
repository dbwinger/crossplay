#!/bin/sh
# Builds and runs the Clock app's tests. ClockCore, ClockZone and ClockStore
# are freestanding C++17.
#
#   host-tests/clock/run.sh
set -e
cd "$(dirname "$0")"
ROOT=$(cd ../.. && pwd)
# Keyed to this checkout: two worktrees sharing one build dir means one tree
# can run -- and pass -- a binary the other built.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-clock-tests-$(echo "$ROOT" | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/clock

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I$SRC \
  $SRC/ClockCore.cpp $SRC/ClockZone.cpp test_clockcore.cpp \
  -o "$BUILD_DIR/test_clockcore"
"$BUILD_DIR/test_clockcore"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I$SRC \
  $SRC/ClockCore.cpp $SRC/ClockZone.cpp $SRC/ClockStore.cpp test_clockstore.cpp \
  -o "$BUILD_DIR/test_clockstore"
"$BUILD_DIR/test_clockstore"

# The screens, in the real Jersey cuts. -Wno-missing-field-initializers for
# the generated font headers and -Wno-comment for the SDK's icon header, as in
# host-tests/readingstats.
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-comment \
  -I$SRC -I../../lib/Utf8 -I../../lib/EpdFont -I"$SDK/include" -I"$ICONS/include" \
  test_clockscreens.cpp $SRC/ClockScreens.cpp \
  "$SDK/src/FreeInkUI.cpp" ../../lib/Utf8/Utf8.cpp ../../lib/EpdFont/EpdFont.cpp \
  -o "$BUILD_DIR/test_clockscreens"
"$BUILD_DIR/test_clockscreens"

# ---- The seams: main.cpp knows the Clock only where it says so -------------
# main.cpp is upstream's and cannot link on a laptop, so it is read. Every line
# that names the Clock is marked (on that line or just above it), the hooks are
# all there, and the once-a-second tick sits AFTER the USB drive's early
# return: that return is what holds a ring while the card belongs to a host.
cd "$ROOT"
python3 - src/main.cpp <<'PY'
import re
import sys

lines = open(sys.argv[1]).read().split("\n")
MARK = "fork-local seam: Clock"
checks = 0
failed = 0


def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print("FAIL clock-seam  " + what)


named = [i for i, l in enumerate(lines) if "clockring::" in l or "ClockRing" in l or "clock/ClockRing" in l]
# On the line, or on one of the two above it: clang-format wraps a long
# statement, which leaves its mark two lines up.
for i in named:
    marked = any(MARK in lines[j] for j in range(max(0, i - 2), i + 1))
    check(marked, "main.cpp:%d names the Clock without a '%s' mark" % (i + 1, MARK))

text = "\n".join(lines)
check(len(re.findall(r"clockring::armWake\(", text)) >= 3,
      "the next ring must reach all three timer-arming places (enterDeepSleep, resleepTimerMicros, the timer wake)")
check("clockring::wokeForClock()" in text, "a Clock-armed wake must not be passed to Live as its own timer")
check(re.search(r"enterDeepSleep\(/\*fromTimeout=\*/false, /\*unattended=\*/true\);\s*// fork-local seam: Clock", text),
      "an answered timer-wake ring must sleep unattended, leaving the user's resume state alone")
check(len(re.findall(r"clockring::dueNow\(\)", text)) >= 2,
      "dueNow() must decide the timer wake's boot kind and its routing")
check("ringOnWake" in text and "if (ringOnWake)" in text, "the timer wake must skip Live's check when a ring is due")
check(text.count("ClockRingActivity::create(") == 1, "the timer wake must route to the ring screen exactly once")
check(text.count("clockring::begin()") >= 1, "clockring::begin() is never called")

ticks = [i for i, l in enumerate(lines) if "clockring::tick(" in l]
check(len(ticks) == 1, "clockring::tick() is called %d times, not once" % len(ticks))
exclusive = [i for i, l in enumerate(lines) if "if (activityManager.requiresExclusiveStorageLoop()) {" in l]
if ticks and exclusive:
    check(ticks[0] > exclusive[-1], "clockring::tick() runs before the USB drive's early return")

print("%s  clock-seam: %d checks, %d failed" % ("FAIL" if failed else "ok  ", checks, failed))
sys.exit(1 if failed else 0)
PY
