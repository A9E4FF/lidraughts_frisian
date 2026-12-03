# 12x12 Frisian draughts: board and move generation (step one)

This folder is the first step of adapting the FrisianDraughts engine to the
12x12 board.  It covers the board representation and the move generator only.
The evaluation net, search and training are not touched yet.

| File | What |
|---|---|
| `frisian_ref.py` | independent reference: rules, move generation, perft, random playouts (Python, coordinate based) |
| `movegen.cpp` | array-based C++ board and move generator for N = 10 or 12, `perft` and `check` modes |
| `tricky_tests.py` | hand-picked 12x12 positions, with move lists worked out by hand |
| `run_tests.sh` | builds the C++ and runs every comparison below |

Run the tests with `sh run_tests.sh` (g++ and python3 needed; outputs go to `$OUT`, default `/tmp/frisian12_tests`).

## Assumptions

1. **Board.** 12x12, 72 dark squares.  Dark squares are `(r + c)` odd, numbered 1..72 row by
   row from the top (same convention as the 10x10 `difftest.cpp`: square `r*6 + c/2 + 1`).
2. **Setup.** 5 rows of men per side (30 men each), rows 5 and 6 empty.  This follows the
   10x10 layout (4 rows per side) scaled to 12 rows.  White moves first, as in the 10x10 engine.
3. **Geometry.** Men and kings move diagonally.  The "orthogonal" neighbour is the next dark
   square in the same row or column (two cells away, the light square between is not used).
   This is how the existing 10x10 reference defines it.
4. **Men** move one diagonal step forward.  They capture in all eight directions, backwards
   and orthogonally included.  A man promotes only when a move ends on the far row.
5. **Kings** move any distance along the four diagonals.  They capture in all eight
   directions, flying over empty squares, and may land on any empty square beyond the captured piece.
6. **Captures** are mandatory and must be maximal in value: a man is worth 1000, a king 1999.
   Captured pieces stay on the board until the sequence ends, so they block landings and cannot be jumped twice.
   If a king capture and a man capture reach the same value, the king capture is required.
7. **King restriction.** A king may make three quiet moves in a row; a fourth is forbidden while
   its side still has men.  Captures are not restricted.
8. **Scaling.** Nothing in the rules changes with the board size.  The king value is the
   10x10 value (1999).  This is an assumption, not something checked against a rulebook.

A point for B to confirm: the task description says kings are "valued less than men".  The
reference (and the 10x10 engine) values a king at 1999, that is, slightly less than two men
but more than one man.  If the intended rule is that a king is worth less than one man, the
value table in both files must change.

## What was verified

* **10x10 check of the reference.** `frisian_ref.py perft 10 6` gives
  9, 81, 658, 3874, 21265, 102431, the same as Scan's Frisian move generator (`scan/tools/difftest perft 6`).
  So the Python reference agrees with the engine that the project already validates.
* **12x12 perft, C++ against Python** (identical at every depth):

  | depth | 1 | 2 | 3 | 4 | 5 | 6 |
  |---|---|---|---|---|---|---|
  | nodes | 11 | 121 | 1222 | 9246 | 64093 | 372511 |

  10x10, depth 7: 540126 nodes, identical in both.
* **Random playouts.** Every position on random games is written out with its full legal
  move list by the Python reference and checked by the C++ generator: 21,833 positions on
  10x10 and 35,886 on 12x12, 0 mismatches.  These include kings, king captures and
  positions with a restricted king.
* **Hand-derived positions.** Nine 12x12 positions with move lists worked out by hand, covering
  all eight capture directions, the no-double-jump and blocking rules, the greatest-value rule,
  the king-capture rule for equal values, promotion at the end of a capture (and no promotion
  in the middle), the king restriction in both directions, and edge squares.  All pass in
  both implementations.  Two of the first hand derivations missed a legal continuation (a
  backward capture after a forward one, and a vertical king capture); the reference was right
  both times and the expectations were corrected.
* **Mutation check.** Deliberately broken C++ (men without sideways captures, restriction at four
  moves, king-capture rule removed) is caught by the random playouts and the hand positions.

## What remains

1. **Wire into Scan.** Scan's `Pos`, move and bitboard code is hard-wired to 50 squares in a
   64-bit word (`Bit`, `Square_Size`, `Dense_Size`, the 0x7DF3… masks).  72 squares need 128-bit
   bitboards or a different square representation.  This is the largest part of the next step.
2. **Engine I/O.** The hub and text protocols, the opening book and the bitbases assume 10x10.
3. **Evaluation.** The net's input (9 overlapping 4x4 windows on 50 squares) must be redesigned
   for 72 squares, and the net retrained from scratch.  Not started, as agreed.
4. **Rules.** The king value and the king restriction for 12x12 are taken from the 10x10 rules
   and need confirming (see above).
5. **Repository.** The fork repository itself has not been created yet (see the report).
