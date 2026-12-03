#!/bin/sh
# Build the C++ movegen and check it against the Python reference.
# Run from this folder:  sh run_tests.sh      (needs g++ and python3)
set -e
OUT=${OUT:-/tmp/frisian12_tests}
mkdir -p "$OUT"
g++ -std=c++17 -O2 -Wall -Wextra -o "$OUT/movegen" movegen.cpp

echo "== perft, C++ vs Python reference"
for n in 10 12; do
  "$OUT/movegen" perft $n 6 > "$OUT/cpp_$n.txt"
  python3 frisian_ref.py perft $n 6 > "$OUT/py_$n.txt"
  diff "$OUT/py_$n.txt" "$OUT/cpp_$n.txt"
  cat "$OUT/cpp_$n.txt"
done

echo "== hand-derived 12x12 positions"
python3 tricky_tests.py "$OUT/tricky.txt"
"$OUT/movegen" check "$OUT/tricky.txt"

echo "== random playouts (every position, all legal moves compared)"
python3 frisian_ref.py playouts 10 300 1010 "$OUT/play10.txt"
"$OUT/movegen" check "$OUT/play10.txt"
python3 frisian_ref.py playouts 12 300 1212 "$OUT/play12.txt"
"$OUT/movegen" check "$OUT/play12.txt"
