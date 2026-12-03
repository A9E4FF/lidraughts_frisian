#!/bin/sh
# Hand-analysed Frisian 8x8 positions and their expected database values (sh egdb/hand_check.sh DIR, from engine/run).
# Squares: 1-4 on Black's back row (top), 29-32 on White's (bottom); White men move up and promote on 1-4.
cd "$(dirname "$0")/.."
DIR=${1:-egdb/data}
fail=0
check() { # fen, expected first line after the FEN, options
  fen=$1; want=$2; shift 2
  got=$(./egdb/egdb probe frisian8 "$DIR" "$fen" "$@" | sed -n 2p)
  if [ "$got" = "$want" ]; then echo "ok    $fen $*: $got"; else echo "FAIL  $fen $*: got '$got', want '$want'"; fail=1; fi
}
# king against king on the long diagonal: the white king flies over 15 and captures (lands on 8 or 4)
check "W:WK29:BK15" "white to move: win in 1 ply"
# white king in the corner on the long diagonal, black king in the other corner: no capture (no square behind 4),
# every move stays on the diagonal and is captured
check "W:WK29:BK4" "white to move: loss in 2 plies"
# a man on 5 blocked by a king on 1, nothing to capture: no legal move, White has lost
check "W:W5:BK1" "white to move: loss in 0 plies"
# black to move: the king on 9 takes the man on 10 sideways (landing on 11) and goes on over the king on 7 to 2
check "B:WK7,10:BK9" "black to move: win in 1 ply"
# the king-move limit decides: White wins with a free king, but after three quiet moves of the king on 7 (and a man
# still on the board) only 10-6 is left, and Black's king captures the man and then the king
check "W:WK7,10:BK9" "white to move: win in 13 plies"
check "W:WK7,10:BK9" "white to move: loss in 2 plies" --white-king-moves 7:3
# three kings against one in the far corner: 1-24 offers a king that Black must take (32x16 or 32x8, flying on),
# and a white king takes the black king on either landing square
check "W:WK1,K2,K3:BK32" "white to move: win in 3 plies"
if [ $fail -eq 0 ]; then echo "hand checks passed"; else echo "hand checks FAILED"; exit 1; fi
