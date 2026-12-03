#!/bin/sh
# Checks for the unified Frisian engine (8 x 8, 10 x 10, 12 x 12 Frisian and Maleys 10 x 10):
#   1. perft node counts from the start position (values checked by hand and against rules/frisian_ref.py);
#   2. random games: every position's legal moves are replayed in the independent Python reference;
#   3. difftest: the 10 x 10 Frisian rules against an independent array implementation.
# Run from anywhere:  sh engine/run/tests/run_all.sh      (needs g++, make and python3)
# (lidraughts_frisian: the engine folder is engine/run itself, so ROOT is the engine folder)

set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
TMP=${TMPDIR:-/tmp}/run_engine_tests
mkdir -p "$TMP"

make -s -C "$ROOT/src"
make -s -C "$ROOT/tools" perft difftest

cd "$ROOT"
fail=0

echo "== perft from the start position"
expect() {  # variant depth expected-nodes
  got=$(tools/perft "$1" "$2" | tail -1 | awk '{print $NF}')
  if [ "$got" = "$3" ]; then echo "ok    $1 depth $2: $got"; else echo "FAIL  $1 depth $2: $got, expected $3"; fail=1; fi
}
expect frisian8  6 22534
expect frisian10 6 102431
expect frisian12 6 372511
expect maleys10  5 3091

echo "== random games replayed in the Python reference"
walk() {  # variant board games seed [maleys]
  tools/perft "$1" walk "$3" "$4" "$TMP/walk_$1.txt" > /dev/null
  if [ -n "$5" ]; then extra="$5"; else extra=""; fi
  res=$(python3 tools/check_walk.py "$TMP/walk_$1.txt" "$2" $extra | tail -1)
  case "$res" in
    *"mismatches 0 "*) echo "ok    $res" ;;
    *) echo "FAIL  $1: $res"; fail=1 ;;
  esac
}
walk frisian8  8  200 7
walk frisian10 10 200 7
walk frisian12 12 200 7
walk maleys10  10 200 7 maleys

echo "== 10 x 10 Frisian rules: difftest"
if tools/difftest perft 6 > "$TMP/difftest_perft.txt" && tools/difftest random 200 1 > "$TMP/difftest_random.txt"; then
  echo "ok    $(tail -1 "$TMP/difftest_random.txt")"
else
  echo "FAIL  difftest"; fail=1
fi

if [ $fail -eq 0 ]; then echo "all checks passed"; else echo "some checks FAILED"; exit 1; fi
