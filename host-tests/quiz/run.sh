#!/bin/sh
# Builds and runs the Quiz core's tests. No device and no PlatformIO:
# QuizCore is freestanding C++17.
#
#   host-tests/quiz/run.sh
#
# Only the standard library and lib/Utf8 are on the include path, so the rules
# cannot quietly start depending on the card or the renderer.
set -e
cd "$(dirname "$0")"
# Keyed to this checkout, so two worktrees never run each other's binary.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-quiz-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -I../../lib/Utf8 \
  ../../lib/Utf8/Utf8.cpp \
  ../../src/apps_local/quiz/QuizCore.cpp \
  test_quiz.cpp -o "$BUILD_DIR/test_quiz"
"$BUILD_DIR/test_quiz"
