#!/usr/bin/env python3
"""Hand-picked 12x12 positions with move lists worked out by hand.

Each expected move list below was derived on paper from the rules in
frisian_ref.py (squares are numbered 1..72 row by row, see that file).  The
script asserts that frisian_ref.py gives exactly these lists, then writes the
same positions in the playout format so that movegen.cpp can be checked on them:

    python3 tricky_tests.py tricky.txt
    ./movegen check tricky.txt
"""

import sys

import frisian_ref as ref

N = 12


def pos_from(pieces, side, streak=None):
    """pieces: list of (piece, r, c); streak: {side: ((r, c), count)}."""
    board = {}
    for piece, r, c in pieces:
        assert (r + c) % 2 == 1, "light square in test: %s %d %d" % (piece, r, c)
        board[(r, c)] = piece
    return ref.Position(N, board, side, streak)


def moves_of(pos):
    return ref.canonical_moves(pos)


CASES = []


def case(name, pos, expected):
    CASES.append((name, pos, expected))


# 1. A man captures forwards, backwards and sideways (orthogonally) in one turn.
# The man jumps (3,4) forwards to (2,3), then jumps (4,3) backwards and
# sideways-down the column to (6,3).  That 2-piece chain (2000) is the only
# maximal capture, so the 1-piece captures are not legal.
case("men capture in all eight directions, maximal chain",
     pos_from([("wm", 4, 5), ("bm", 3, 4), ("bm", 5, 6), ("bm", 4, 3)], ref.WHITE),
     ["27>38(21,26)"])

# 2. A multi-capture cannot jump the same piece twice, so the chain must go on.
case("chain capture, no double jump",
     pos_from([("wm", 6, 5), ("bm", 5, 4), ("bm", 3, 2)], ref.WHITE),
     ["39>13(20,33)"])

# 3. A king capture of value 1999 plus a man (2999) beats a man capture (1000).
#    The only way to 2999 is the king jumping the black king along the diagonal,
#    landing on (5,6) and then to (5,10), or landing on (3,8) and then jumping
#    the black man on (5,8) vertically to (7,8), (9,8) or (11,8).
case("greatest value: king takes king then man",
     pos_from([("wm", 6, 9), ("wk", 10, 1), ("bm", 5, 8), ("bk", 7, 4)], ref.WHITE),
     ["61>36(35,45)", "61>47(35,45)", "61>59(35,45)", "61>71(35,45)"])

# 4. Equal value (1000 each): a king capture must be chosen over a man capture.
case("equal value: king capture is mandatory",
     pos_from([("wm", 6, 5), ("wk", 10, 1), ("bm", 8, 3), ("bm", 5, 6)], ref.WHITE),
     ["61>45(50)"])

# 5. A man that ends its capture on the far row is promoted (white, row 0).
case("promotion when the capture ends on the far row",
     pos_from([("wm", 2, 3), ("bm", 1, 4)], ref.WHITE),
     ["14>3(9)"])

# 6. A man that passes the far row during a capture is not promoted, so it
#    must continue jumping (the capture to (0,5) alone is not a finished move).
case("no promotion in the middle of a capture",
     pos_from([("wm", 2, 3), ("bm", 1, 4), ("bm", 1, 6)], ref.WHITE),
     ["14>16(9,10)"])

# 7. A king that has made three quiet moves in a row may not make a fourth
#    while its side still has men: only the man's move is left.
case("king restriction: fourth quiet move forbidden",
     pos_from([("wk", 6, 5), ("wm", 11, 0), ("bm", 0, 1)], ref.WHITE,
              streak={ref.WHITE: ((6, 5), 3)}),
     ["67>61"])

# 8. With two quiet moves in a row the king may still move: 20 king moves
#    (5+6+4+5 along the four diagonals from (6,5), the down-left ray stops
#    before the white man on (11,0)) plus the man's one move = 21.
case("king restriction: third quiet move allowed",
     pos_from([("wk", 6, 5), ("wm", 11, 0), ("bm", 0, 1)], ref.WHITE,
              streak={ref.WHITE: ((6, 5), 2)}),
     None)  # count checked below

# 9. Black man on (10,1) cannot jump the white man on (11,0): the landing
#    square (12,-1) is off the board.  Its only move is forward to (11,2).
case("edge: no capture off the board",
     pos_from([("bm", 10, 1), ("wm", 11, 0)], ref.BLACK),
     ["61>68"])


def main(argv):
    out = argv[1] if len(argv) > 1 else None
    lines = []
    failures = 0
    for name, pos, expected in CASES:
        got = moves_of(pos)
        if expected is None:
            ok = len(got) == 21
            print("%-48s %s (%d moves)" % (name, "OK" if ok else "FAIL", len(got)))
        else:
            ok = got == sorted(expected)
            print("%-48s %s" % (name, "OK" if ok else "FAIL got %s" % got))
        failures += 0 if ok else 1
        lines.append(ref.position_line(pos))
    if out:
        with open(out, "w") as f:
            f.write("\n".join(lines) + "\n")
        print("wrote %d positions to %s" % (len(lines), out))
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
