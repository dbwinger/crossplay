#!/bin/sh
# Builds and runs the shared hardware-keyboard module's tests. No device and no
# PlatformIO: HwKeyboard is freestanding C++17 over lib/Utf8, and pressFor
# needs only BlePageTurner's plain header.
#
#   host-tests/hwkeyboard/run.sh
set -e
cd "$(dirname "$0")"
# Keyed to this checkout, so two worktrees never run each other's binary.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-hwkeyboard-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -I../../lib/Utf8 \
  -I../../lib/BlePageTurner/include \
  -I../../freeink-sdk/libs/network/BleKeyboardHost/include \
  ../../lib/Utf8/Utf8.cpp \
  ../../src/apps_local/ui/HwKeyboard.cpp \
  test_hwkeyboard.cpp -o "$BUILD_DIR/test_hwkeyboard"
"$BUILD_DIR/test_hwkeyboard"
