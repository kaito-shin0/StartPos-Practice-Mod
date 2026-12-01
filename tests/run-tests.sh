#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$(mktemp -d)"
trap 'rm -rf "$BUILD"' EXIT
"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/tests/tracker_tests.cpp" "$ROOT/src/Tracker.cpp" -o "$BUILD/tracker-tests"
"$BUILD/tracker-tests" "$BUILD/runs.txt"
"$BUILD/tracker-tests" "$BUILD/runs.txt" --reload
"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/tests/fluke_tests.cpp" "$ROOT/src/Tracker.cpp" -o "$BUILD/fluke-tests"
"$BUILD/fluke-tests" "$BUILD/flukes.txt"
"$BUILD/fluke-tests" "$BUILD/flukes.txt" --reload
"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/tests/autoswitch_tests.cpp" "$ROOT/src/AutoSwitchProfiles.cpp" -o "$BUILD/autoswitch-tests"
"$BUILD/autoswitch-tests" "$BUILD/autoswitch.txt"
"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/tests/original_tests.cpp" "$ROOT/src/Tracker.cpp" "$ROOT/src/AutoSwitchProfiles.cpp" -o "$BUILD/original-tests"
"$BUILD/original-tests" "$BUILD/original"
"$BUILD/original-tests" "$BUILD/original" --reload
"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/tests/visual_tests.cpp" -o "$BUILD/visual-tests"
"$BUILD/visual-tests"
"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -Itests/stubs -Isrc \
  "$ROOT/tests/visual_repair_tests.cpp" "$ROOT/src/VisualRepair.cpp" "$ROOT/tests/stubs/stub_impl.cpp" -o "$BUILD/visual-repair-tests"
"$BUILD/visual-repair-tests"
