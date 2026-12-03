#!/usr/bin/env bash
# Builds and runs every tools/tests/test_*.cpp on the PC. Exit code != 0 on any failure.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${TEST_OUT:-${CLAUDE_JOB_DIR:-/tmp}/tmp/cezanne-tests}"
mkdir -p "$OUT"
rc=0; n=0
for f in "$ROOT"/tools/tests/test_*.cpp; do
  [ -e "$f" ] || continue
  n=$((n+1)); name="$(basename "$f" .cpp)"
  if ! g++ -std=c++17 -Wall -I "$ROOT/sketchbook/cezanne" -I "$ROOT/sketchbook/libraries/ArduinoJson/src" -I "$ROOT/tools/tests" -DFIXTURES="\"$ROOT/tools/tests/fixtures/\"" \
       -o "$OUT/$name" "$f"; then echo "$name: COMPILE FAILED"; rc=1; continue; fi
  "$OUT/$name" || rc=1
done
echo "ran $n test files, rc=$rc"
exit $rc
