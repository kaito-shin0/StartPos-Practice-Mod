#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$(mktemp -d)"
trap 'rm -rf "$BUILD"' EXIT
CXX="${CXX:-g++}"
FLAGS=(-std=c++20 -Wall -Wextra -Werror)
JUNIT="$ROOT/test-results/junit.xml"

compile() {
  "$CXX" "${FLAGS[@]}" -I"$ROOT/src" "$@" -o "$BUILD/bin"
}

run() {
  local name="$1"; shift
  if "$@" ; then
    echo "  ok  $name"
    TESTS+=("$name|passed")
  else
    echo "  FAIL $name"
    TESTS+=("$name|failed")
    FAILED=1
  fi
}

TESTS=()
FAILED=0

compile "$ROOT/tests/tracker_tests.cpp" "$ROOT/src/Tracker.cpp"
run "tracker, Runs, sessions, legacy migration" "$BUILD/bin" "$BUILD/runs.txt"

compile "$ROOT/tests/tracker_tests.cpp" "$ROOT/src/Tracker.cpp"
run "tracker reload persistence" "$BUILD/bin" "$BUILD/runs.txt" --reload

compile "$ROOT/tests/fluke_tests.cpp" "$ROOT/src/Tracker.cpp"
run "from-0% flukes and 100% protection" "$BUILD/bin" "$BUILD/flukes.txt"

compile "$ROOT/tests/fluke_tests.cpp" "$ROOT/src/Tracker.cpp"
run "fluke reload persistence" "$BUILD/bin" "$BUILD/flukes.txt" --reload

compile "$ROOT/tests/zero_tests.cpp"
run "from-0% session ladder" "$BUILD/bin"

compile "$ROOT/tests/layout_tests.cpp"
run "menu layout, no overlaps" "$BUILD/bin"

compile "$ROOT/tests/recap_tests.cpp"
run "Discord recap wording" "$BUILD/bin"

mkdir -p "$ROOT/test-results"
{
  echo '<?xml version="1.0" encoding="UTF-8"?>'
  echo "<testsuite name=\"startpos-practice\" tests=\"${#TESTS[@]}\">"
  for t in "${TESTS[@]}"; do
    echo "  <testcase name=\"${t%%|*}\"><failure/></testcase>" >/dev/null
    name="${t%%|*}"; status="${t##*|}"
    if [ "$status" = "passed" ]; then
      echo "  <testcase name=\"$name\"/>"
    else
      echo "  <testcase name=\"$name\"><failure message=\"failed\"/></testcase>"
    fi
  done
  echo "</testsuite>"
} > "$JUNIT"

if [ "$FAILED" -ne 0 ]; then
  echo "Some suites failed (see $JUNIT)"
  exit 1
fi
echo "All suites passed."
