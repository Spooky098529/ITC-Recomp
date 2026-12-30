#!/bin/bash
# Builds the multiplayer server and the network code it shares with the game
# (docs/networking.md), with the sanitizers, and runs their tests.
#
#   itc_recomp/tools/server_tests.sh [build dir] [test name filter...]
#
# Run from the repo root. The build dir defaults to itc_recomp/out/build/server-tests:
# people or agents working at the same time each give their own.
set -eu
cd "$(dirname "$0")/../.."
B=${1:-itc_recomp/out/build/server-tests}; shift || true
[ -f "$B/CMakeCache.txt" ] || cmake -S itc_recomp/server -B "$B" -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DITC_SERVER_SANITIZE=ON >/dev/null
cmake --build "$B" -j"$(nproc)"
"$B/itc_server_tests" "$@"
