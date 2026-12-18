#!/bin/sh
# Builds and runs the LICHESS core's tests. No device, no PlatformIO and no
# network: LichessCore is freestanding C++17, and ChessCore is linked in for
# the board it replays.
#
#   host-tests/lichess/run.sh
#
# Only the standard library and lib/Utf8 are on the include path. If the core
# ever reaches for ArduinoJson, the TLS client or the card, this build fails
# instead of the parsing quietly becoming device-only and untested.
set -e
cd "$(dirname "$0")"
# Keyed to this checkout, so two worktrees never run each other's binary.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-lichess-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -I../../lib/Utf8 \
  ../../lib/Utf8/Utf8.cpp \
  ../../src/apps_local/chess/ChessCore.cpp \
  ../../src/apps_local/lichess/LichessJson.cpp \
  ../../src/apps_local/lichess/LichessCore.cpp \
  test_lichess.cpp -o "$BUILD_DIR/test_lichess"
"$BUILD_DIR/test_lichess"

# The screens, against the real font cuts. -Wno-missing-field-initializers for
# the generated font headers and -Wno-comment for the SDK's icon header, as in
# host-tests/calendar.
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons
LI=../../src/apps_local/lichess
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-comment \
  -I$LI -I../../lib/Utf8 -I../../lib/EpdFont -I"$SDK/include" -I"$ICONS/include" \
  test_screens.cpp $LI/LichessScreens.cpp $LI/LichessCore.cpp $LI/LichessJson.cpp ../../src/apps_local/chess/ChessCore.cpp \
  "$SDK/src/FreeInkUI.cpp" ../../lib/Utf8/Utf8.cpp ../../lib/EpdFont/EpdFont.cpp \
  -o "$BUILD_DIR/test_lichess_screens"
"$BUILD_DIR/test_lichess_screens"
