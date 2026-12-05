#!/bin/sh
# Builds and runs the LEARN core's tests. No device and no PlatformIO:
# LearnCore is freestanding C++17.
#
#   host-tests/learn/run.sh
#
# Only the standard library and lib/Utf8 are on the include path (the shared
# HwKeyboard.h is freestanding too), so the rules
# cannot quietly start depending on the card or the renderer.
set -e
cd "$(dirname "$0")"
# Keyed to this checkout, so two worktrees never run each other's binary.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-learn-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -I../../lib/Utf8 \
  ../../lib/Utf8/Utf8.cpp \
  ../../src/apps_local/learn/LearnCore.cpp \
  ../../src/apps_local/ui/HwKeyboard.cpp \
  test_learn.cpp -o "$BUILD_DIR/test_learn"
"$BUILD_DIR/test_learn"
