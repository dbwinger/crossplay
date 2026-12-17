#!/bin/sh
# Builds and runs CALENDAR's tests. CalendarCore and CalendarStore are
# freestanding C++17, built against the Clock's zone code and the wallet.
#
#   host-tests/calendar/run.sh
set -e
cd "$(dirname "$0")"
ROOT=$(cd ../.. && pwd)
# Keyed to this checkout: two worktrees sharing one build dir means one tree
# can run -- and pass -- a binary the other built.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-calendar-tests-$(echo "$ROOT" | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
CAL=../../src/apps_local/calendar
CLOCK=../../src/apps_local/clock
WALLET=../../src/apps_local/wallet

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I$CAL -I$CLOCK -I$WALLET \
  $CAL/CalendarCore.cpp $CLOCK/ClockCore.cpp $CLOCK/ClockZone.cpp $WALLET/WalletCore.cpp test_calcore.cpp \
  -o "$BUILD_DIR/test_calcore"
"$BUILD_DIR/test_calcore"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I$CAL -I$CLOCK -I$WALLET \
  $CAL/CalendarCore.cpp $CAL/CalendarStore.cpp $CLOCK/ClockCore.cpp $CLOCK/ClockZone.cpp $WALLET/WalletCore.cpp \
  test_calstore.cpp -o "$BUILD_DIR/test_calstore"
"$BUILD_DIR/test_calstore"

# The screens, in the cuts the app binds. -Wno-missing-field-initializers for
# the generated font headers and -Wno-comment for the SDK's icon header, as in
# host-tests/clock.
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-comment \
  -I$CAL -I$CLOCK -I$WALLET -I../../lib/Utf8 -I../../lib/EpdFont -I"$SDK/include" \
  -I"$ICONS/include" test_calscreens.cpp $CAL/CalendarScreens.cpp $CAL/CalendarModels.cpp $CAL/CalendarCore.cpp \
  $CLOCK/ClockCore.cpp $CLOCK/ClockZone.cpp $WALLET/WalletCore.cpp \
  "$SDK/src/FreeInkUI.cpp" ../../lib/Utf8/Utf8.cpp ../../lib/EpdFont/EpdFont.cpp \
  -o "$BUILD_DIR/test_calscreens"
"$BUILD_DIR/test_calscreens"

# ---- Stack on the device ------------------------------------------------------
# x86 runs these with an 8MB stack and hides what the ESP32-S3 loop task (24KB)
# cannot afford: assigning `State{}` once built a 58KB temporary in parse. The
# device compiler's own frame sizes, held to a budget per function, for the
# calendar's logic; the screens' frames are the shared UI toolkit's.
XTENSA="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-g++"
if [ -x "$XTENSA" ]; then
  STACK_BUDGET=512
  over=""
  for src in CalendarCore CalendarStore CalendarModels; do
    "$XTENSA" -std=gnu++2a -Os -fno-exceptions -fno-rtti -fstack-usage -Wno-comment \
      -I$CAL -I$CLOCK -I$WALLET -I../../lib/Utf8 -I../../lib/EpdFont -I"$SDK/include" -I"$ICONS/include" \
      -c "$CAL/$src.cpp" -o "$BUILD_DIR/$src.xt.o"
    over="$over$(awk -F'\t' -v b=$STACK_BUDGET '$2 + 0 > b {printf "\n    %s: %s bytes", $1, $2}' "$BUILD_DIR/$src.xt.su")"
  done
  if [ -n "$over" ]; then
    echo "FAIL  calendar stack: functions over $STACK_BUDGET bytes on the device:$over"
    exit 1
  fi
  echo "ok    calendar stack: every function within $STACK_BUDGET bytes on the device"
elif [ -n "${CI:-}" ]; then
  echo "FAIL  calendar stack: no xtensa toolchain at $XTENSA (a skip is a failure in CI: the toolchain should be present here)"
  exit 1
else
  echo "SKIP  calendar stack: no xtensa toolchain at $XTENSA"
fi

# ---- The seam: main.cpp knows the calendar in one marked place ---------------
# Read, not linked: main.cpp cannot link on a laptop. The agenda's midnight
# redraw rides the timer wake's "brought something" path, which is what boots
# far enough to repaint the sleep screen and sleep again unattended.
cd "$ROOT"
python3 - src/main.cpp <<'PY'
import re
import sys

lines = open(sys.argv[1]).read().split("\n")
MARK = "fork-local seam: Calendar"
checks = 0
failed = 0


def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print("FAIL calendar-seam  " + what)


named = [i for i, l in enumerate(lines) if "calring::" in l or "calendar/Calendar" in l]
for i in named:
    check(any(MARK in lines[j] for j in range(max(0, i - 2), i + 1)),
          "main.cpp:%d names the calendar without a '%s' mark" % (i + 1, MARK))
text = "\n".join(lines)
refresh = [i for i, l in enumerate(lines) if "calring::agendaRefreshDue()" in l]
check(len(refresh) == 1, "the agenda's midnight redraw is asked %d times, not once" % len(refresh))
arm = [i for i, l in enumerate(lines) if "const uint32_t nextWake = clockring::armWake(" in l]
gate = [i for i, l in enumerate(lines) if "if (timerBroughtSomething) {" in l]
if refresh and arm and gate:
    check(arm[0] < refresh[0] < gate[0],
          "the redraw must be asked after the next wake is armed and before the timer wake decides to boot")
check(re.search(r"calring::agendaRefreshDue\(\)\)\s*timerBroughtSomething = true;", text) is not None,
      "a due redraw must mark the timer wake as having brought something")
print("%s  calendar-seam: %d checks, %d failed" % ("FAIL" if failed else "ok  ", checks, failed))
sys.exit(1 if failed else 0)
PY
