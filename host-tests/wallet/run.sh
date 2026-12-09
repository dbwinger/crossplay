#!/bin/sh
# Builds and runs the wallet's tests: the Money that LEARN pays and the game
# spends. WalletCore is freestanding C++17, with only the standard library on
# the include path.
#
#   host-tests/wallet/run.sh
set -e
cd "$(dirname "$0")"
# Keyed to this checkout, so two worktrees never run each other's binary.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-wallet-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  ../../src/apps_local/wallet/WalletCore.cpp \
  test_wallet.cpp -o "$BUILD_DIR/test_wallet"
"$BUILD_DIR/test_wallet"
