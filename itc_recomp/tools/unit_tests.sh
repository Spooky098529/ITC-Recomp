#!/bin/bash
# Builds and runs the physics' unit tests (itc_unit_tests,
# docs/archived_docs/unit-tests.md) in a build folder of their own, instrumented for
# clang's source-based coverage, then writes the coverage reports.
#
#   itc_recomp/tools/unit_tests.sh [build dir] [test name filter...]
#
# Run from the repo root. The build dir defaults to
# itc_recomp/out/build/unit-tests; give each writer working at the same time
# a folder of their own (itc_recomp/out/build/unit-tests-<name>). Filters
# pick tests whose names contain any of them (all tests without one); the
# coverage is then only theirs. The game's own build isn't touched.
#
# Writes into <build dir>/coverage/:
#   summary.txt    per file: lines, functions, branches and regions covered
#   functions.txt  per function, the same
#   uncovered.txt  per function: the lines never run, the branches with an
#                  outcome never taken, the functions never called
#   tests.txt      the tests' own output
# for src/car_physics/, src/vehicle/vehicle.cpp, src/track_collision/ and
# src/collision/. Exits with the tests' status (0 all passed).
set -u
cd "$(dirname "$0")/../.." || exit 1
B=${1:-itc_recomp/out/build/unit-tests}; shift || true
case "$B" in /*) ;; *) B="$PWD/$B" ;; esac

# clang's tools, with or without a version suffix (llvm-cov must match the
# compiler's version).
find_tool() {
  local name=$1 version
  version=$(clang++ -dumpversion 2>/dev/null | cut -d. -f1)
  for c in "$name" "$name-$version"; do
    command -v "$c" >/dev/null 2>&1 && { echo "$c"; return; }
  done
  ls /usr/lib/llvm-"$version"/bin/"$name" 2>/dev/null | head -1
}
CXX=$(command -v clang++); CC=$(command -v clang)
COV=$(find_tool llvm-cov); PROFDATA=$(find_tool llvm-profdata)
[ -n "$CXX" ] && [ -n "$COV" ] && [ -n "$PROFDATA" ] || {
  echo "unit_tests.sh: needs clang++, llvm-cov and llvm-profdata" >&2; exit 1; }

GEN=(); command -v ninja >/dev/null && GEN=(-G Ninja)
if [ ! -f "$B/CMakeCache.txt" ]; then
  cmake -S itc_recomp/unit_tests -B "$B" "${GEN[@]}" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_C_COMPILER="$CC" -DCMAKE_CXX_COMPILER="$CXX" \
    -DITC_UNIT_TESTS_COVERAGE=ON >/dev/null || exit 1
fi
cmake --build "$B" --target itc_unit_tests -j"$(nproc)" || exit 1

C="$B/coverage"; mkdir -p "$C"; rm -f "$C"/*.profraw
LLVM_PROFILE_FILE="$C/unit_tests-%p.profraw" "$B/itc_unit_tests" "$@" 2>&1 | tee "$C/tests.txt"
status=${PIPESTATUS[0]}

"$PROFDATA" merge -sparse "$C"/*.profraw -o "$C/unit_tests.profdata" || exit 1
S=itc_recomp/src
SOURCES=("$S"/car_physics/*.cpp "$S"/vehicle/vehicle.cpp "$S"/track_collision/*.cpp "$S"/collision/*.cpp)
COVARGS=(-instr-profile="$C/unit_tests.profdata" "$B/itc_unit_tests")
"$COV" report "${COVARGS[@]}" "${SOURCES[@]}" > "$C/summary.txt"
"$COV" report -show-functions "${COVARGS[@]}" "${SOURCES[@]}" > "$C/functions.txt"
"$COV" export -format=text -skip-expansions "${COVARGS[@]}" "${SOURCES[@]}" > "$C/coverage.json"
python3 itc_recomp/tools/unit_tests_coverage.py "$C/coverage.json" \
  src/car_physics/ src/vehicle/vehicle.cpp src/track_collision/ src/collision/ > "$C/uncovered.txt"

echo
echo "coverage: ${C#$PWD/}/ (summary.txt, functions.txt, uncovered.txt)"
tail -1 "$C/summary.txt"
exit "$status"
