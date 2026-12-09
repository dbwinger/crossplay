#!/bin/sh
# Builds and runs CAMP TO EMPIRE's tests. The rules, the map, the events and
# the save file are freestanding C++17, with only the standard library on the
# include path.
#
#   host-tests/empire/run.sh
set -e
cd "$(dirname "$0")"
# Keyed to this checkout, so two worktrees never run each other's binary.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-empire-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/empire
CXXFLAGS="-std=c++17 -O2 -Wall -Wextra -Werror"

"${CXX:-c++}" $CXXFLAGS $SRC/EmpireRules.cpp test_rules.cpp -o "$BUILD_DIR/test_rules"
"$BUILD_DIR/test_rules"

"${CXX:-c++}" $CXXFLAGS $SRC/EmpireRules.cpp $SRC/EmpireMap.cpp test_map.cpp -o "$BUILD_DIR/test_map"
"$BUILD_DIR/test_map"

"${CXX:-c++}" $CXXFLAGS $SRC/EmpireRules.cpp $SRC/EmpireEvents.cpp test_events.cpp -o "$BUILD_DIR/test_events"
"$BUILD_DIR/test_events"

"${CXX:-c++}" $CXXFLAGS $SRC/EmpireRules.cpp $SRC/EmpireMap.cpp $SRC/EmpireStore.cpp test_store.cpp -o "$BUILD_DIR/test_store"
"$BUILD_DIR/test_store"

# The screens, in the real Jersey cuts, as host-tests/clock builds Clock's.
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons
"${CXX:-c++}" $CXXFLAGS -Wno-missing-field-initializers -Wno-comment \
  -I$SRC -I../../lib/Utf8 -I../../lib/EpdFont -I"$SDK/include" -I"$ICONS/include" \
  test_screens.cpp $SRC/EmpireScreens.cpp \
  "$SDK/src/FreeInkUI.cpp" ../../lib/Utf8/Utf8.cpp ../../lib/EpdFont/EpdFont.cpp \
  -o "$BUILD_DIR/test_screens"
"$BUILD_DIR/test_screens"
