#!/bin/sh
# Builds and runs the BLOCKFALL rules tests. No device and no PlatformIO:
# BlockfallCore is freestanding C++17.
#
#   host-tests/blockfall/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-blockfall-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/blockfall
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  test_blockfall.cpp -o "$BUILD_DIR/test_blockfall"
"$BUILD_DIR/test_blockfall"
