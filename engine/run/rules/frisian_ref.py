#!/usr/bin/env python3
"""Reference rules and move generator for Frisian draughts on an N x N board.

Deliberately simple and coordinate based (no bitboards, no arrays of indices) so
that it can be checked by reading and used to test the C++ move generator in
movegen.cpp.  N = 10 is the classic Frisian board (used to validate this file
against Scan); N = 12 is the 72-square board this folder is about.

Board geometry
  Dark squares are (r, c) with (r + c) odd.  Numbering for output: dark squares
  are numbered 1..N*N/2 row by row from the top (row 0), left to right, the same
  convention as scan/tools/difftest.cpp.  Black men start in rows 0..R-1 and white
  men in rows N-R..N-1, with R = N/2 - 1 rows each (4 for N=10, 5 for N=12).

Rules implemented (the spec for both implementations)
  * Steps: the eight "neighbour" vectors (-1,-1) (-1,1) (1,-1) (1,1) (-2,0) (2,0)
    (0,-2) (0,2).  Diagonal neighbours are one square away; orthogonal neighbours
    are the next dark square in the same row or column (two cells away, the light
    square in between is not used).
  * Men move one diagonal step forward (white towards row 0, black towards N-1).
  * Men capture in all eight directions: jump an adjacent enemy piece to the
    empty square directly behind it.  Men capture backwards as well.
  * Kings move any distance along the four diagonals (flying).
  * Kings capture in all eight directions, flying over empty squares, jumping one
    enemy piece and landing on any empty square beyond it.
  * Captured pieces stay on the board until the whole capture sequence is
    finished; they cannot be jumped twice and they block landing squares.
  * A man that reaches the far row at the end of a move becomes a king.  A man
    passing the far row during a multi-capture does not promote.
  * Capturing is mandatory.  Among all capture sequences the one that captures the
    greatest value must be played; a man is worth 1000 and a king 1999 (so a king
    is worth a little less than two men).  If the best value can be reached by a
    king capture and by a man capture, the king capture must be chosen.
  * King restriction: a king may make at most three quiet moves in a row.  The
    count is kept per side for one king square; it is reset by any other move of
    that side, by the capture or loss of that king, and while the side has no men.
    A king that has made three quiet moves in a row may not make a fourth quiet
    move while its side still has men (its captures are not restricted).

Maleys draughts (MALEYS = True), from the rules sheet: the same as above except
  * a man captures only over an enemy piece two steps away, with an empty square
    between it and the man (A over the empty B and the piece C, landing on D);
  * a king captures only if the first square on its ray is empty, i.e. at least one
    empty square lies between the king and the enemy piece;
  * kings also move along the rows and columns (the orthogonal steps);
  * a side that has pieces but no legal move wins (the engine scores it so).
"""

import random
import sys

MAN_VALUE = 1000
MALEYS = False  # Maleys draughts (Malay draughts) rules, see the note below; set by main() with "maleys"
KING_VALUE = 1999
DIAG = [(-1, -1), (-1, 1), (1, -1), (1, 1)]
ORTH = [(-2, 0), (2, 0), (0, -2), (0, 2)]
ALL_STEPS = DIAG + ORTH
WHITE, BLACK = "w", "b"


def other(side):
    return BLACK if side == WHITE else WHITE


class Position:
    """board: dict (r, c) -> piece, piece in 'wm', 'wk', 'bm', 'bk'.
    streak: dict side -> (square, count) or None; square is (r, c) of a king."""

    def __init__(self, n, board, side, streak=None):
        self.n = n
        self.board = dict(board)
        self.side = side
        self.streak = {WHITE: None, BLACK: None}
        if streak:
            self.streak.update(streak)

    # ---- helpers -------------------------------------------------------

    def inside(self, p):
        r, c = p
        return 0 <= r < self.n and 0 <= c < self.n and (r + c) % 2 == 1

    def owner(self, piece):
        return piece[0]

    def is_king(self, piece):
        return piece[1] == "k"

    def has_men(self, side):
        return any(v[0] == side and v[1] == "m" for v in self.board.values())

    @staticmethod
    def square_number(n, p):
        r, c = p
        return r * (n // 2) + c // 2 + 1

    def num(self, p):
        return self.square_number(self.n, p)


def start_position(n):
    rows = n // 2 - 1
    board = {}
    for r in range(n):
        for c in range(n):
            if (r + c) % 2 != 1:
                continue
            if r < rows:
                board[(r, c)] = "bm"
            elif r >= n - rows:
                board[(r, c)] = "wm"
    return Position(n, board, WHITE)


# ---- capture generation -----------------------------------------------

def capture_sequences(pos):
    """Return the complete capture sequences as tuples
    (value, by_king, start, end, frozenset(captured))."""
    out = {}
    board = pos.board
    for start, piece in list(board.items()):
        if piece[0] != pos.side:
            continue
        king = pos.is_king(piece)
        work = dict(board)
        del work[start]  # the moving piece is lifted off the board
        _capture_rec(pos, king, start, start, work, frozenset(), 0, 0, out)
    return list(out.keys())


def _capture_rec(pos, king, start, at, work, taken, value, ncap, out):
    found = False
    if king:
        for step in ALL_STEPS:
            if MALEYS and (at[0] + step[0], at[1] + step[1]) in work:
                continue  # Maleys: at least one empty square between king and piece
            # fly over empty squares to the first occupied square on this ray
            x = (at[0] + step[0], at[1] + step[1])
            while pos.inside(x) and x not in work:
                x = (x[0] + step[0], x[1] + step[1])
            if not pos.inside(x):
                continue
            over = x
            if work[over][0] == pos.side or over in taken:
                continue
            land = (over[0] + step[0], over[1] + step[1])
            v = value + (KING_VALUE if pos.is_king(work[over]) else MAN_VALUE)
            while pos.inside(land) and land not in work:
                found = True
                _capture_rec(pos, king, start, land, work, taken | {over}, v, ncap + 1, out)
                land = (land[0] + step[0], land[1] + step[1])
    else:
        for step in ALL_STEPS:
            if MALEYS:  # the man jumps from at over the empty square at+step and the piece at+2*step
                gap = (at[0] + step[0], at[1] + step[1])
                if not pos.inside(gap) or gap in work:
                    continue
                over = (at[0] + 2 * step[0], at[1] + 2 * step[1])
                land = (at[0] + 3 * step[0], at[1] + 3 * step[1])
            else:
                over = (at[0] + step[0], at[1] + step[1])
                land = (at[0] + 2 * step[0], at[1] + 2 * step[1])
            if not pos.inside(over) or not pos.inside(land):
                continue
            if over not in work or work[over][0] == pos.side or over in taken:
                continue
            if land in work:
                continue
            found = True
            v = value + (KING_VALUE if pos.is_king(work[over]) else MAN_VALUE)
            _capture_rec(pos, False, start, land, work, taken | {over}, v, ncap + 1, out)
    if not found and ncap > 0:
        key = (value, king, start, at, taken)
        out[key] = True


def legal_captures(pos):
    seqs = capture_sequences(pos)
    if not seqs:
        return []
    best = max(v for (v, _, _, _, _) in seqs)
    best_seqs = [s for s in seqs if s[0] == best]
    if any(s[1] for s in best_seqs):  # a king capture of equal value must be played
        best_seqs = [s for s in best_seqs if s[1]]
    moves = set()
    for (_, king, start, end, taken) in best_seqs:
        moves.add((start, end, taken))
    return sorted(moves, key=lambda m: (pos.num(m[0]), pos.num(m[1]), sorted(pos.num(q) for q in m[2])))


# ---- quiet moves --------------------------------------------------------

def quiet_moves(pos):
    moves = []
    side = pos.side
    fwd = -1 if side == WHITE else 1
    for p, piece in pos.board.items():
        if piece[0] != side:
            continue
        if not pos.is_king(piece):
            for dc in (-1, 1):
                q = (p[0] + fwd, p[1] + dc)
                if pos.inside(q) and q not in pos.board:
                    moves.append((p, q, frozenset()))
        else:
            st = pos.streak.get(side)
            if st and st[0] == p and st[1] >= 3 and pos.has_men(side):
                continue  # the king has made three quiet moves in a row
            for step in (ALL_STEPS if MALEYS else DIAG):
                q = (p[0] + step[0], p[1] + step[1])
                while pos.inside(q) and q not in pos.board:
                    moves.append((p, q, frozenset()))
                    q = (q[0] + step[0], q[1] + step[1])
    return sorted(moves, key=lambda m: (pos.num(m[0]), pos.num(m[1])))


def legal_moves(pos):
    caps = legal_captures(pos)
    if caps:
        return caps
    return quiet_moves(pos)


# ---- making a move -------------------------------------------------------

def apply_move(pos, move):
    start, end, taken = move
    side = pos.side
    opp = other(side)
    n = pos.n
    board = dict(pos.board)
    piece = board.pop(start)
    was_king = pos.is_king(piece)
    for q in taken:
        del board[q]
    if not was_king and ((side == WHITE and end[0] == 0) or (side == BLACK and end[0] == n - 1)):
        piece = side + "k"
    board[end] = piece
    new = Position(n, board, opp)

    quiet = not taken and was_king
    if quiet and new.has_men(side):
        old = pos.streak.get(side)
        count = old[1] + 1 if old and old[0] == start else 1
        new.streak[side] = (end, count)
    else:
        new.streak[side] = None

    # the opponent's count survives our move as long as its king stands and it has men
    st = pos.streak.get(opp)
    if st and not (new.has_men(opp) and board.get(st[0]) == opp + "k"):
        new.streak[opp] = None
    else:
        new.streak[opp] = st
    return new


# ---- perft and playouts ---------------------------------------------------

def perft(pos, depth):
    if depth == 0:
        return 1
    moves = legal_moves(pos)
    if depth == 1:
        return len(moves)
    return sum(perft(apply_move(pos, m), depth - 1) for m in moves)


def canonical_move(pos, move):
    start, end, taken = move
    s = str(pos.num(start)) + ">" + str(pos.num(end))
    if taken:
        s += "(" + ",".join(str(x) for x in sorted(pos.num(q) for q in taken)) + ")"
    return s


def canonical_moves(pos):
    return sorted(canonical_move(pos, m) for m in legal_moves(pos))


def position_line(pos):
    """One line per position, the format read by movegen.cpp --check."""
    pieces = []
    for p, piece in sorted(pos.board.items(), key=lambda kv: pos.num(kv[0])):
        pieces.append(piece[0] + piece[1] + str(pos.num(p)))
    st = []
    for side in (WHITE, BLACK):
        s = pos.streak.get(side)
        st.append("-" if not s else "%d,%d" % (pos.num(s[0]), s[1]))
    return "N=%d\tside=%s\tstreak_w=%s\tstreak_b=%s\tpieces=%s\tmoves=%s" % (
        pos.n, pos.side, st[0], st[1], ",".join(pieces), ";".join(canonical_moves(pos)))


def playouts(n, games, seed, max_plies=400):
    rng = random.Random(seed)
    lines = []
    for _ in range(games):
        pos = start_position(n)
        for _ply in range(max_plies):
            lines.append(position_line(pos))
            moves = legal_moves(pos)
            if not moves:
                break
            pos = apply_move(pos, rng.choice(moves))
    return lines


def parse_pieces(text, n):
    """Inverse of the 'pieces' field: 'wm31,bk5,...' -> board dict."""
    board = {}
    if not text:
        return board
    for tok in text.split(","):
        code, num = tok[:2], int(tok[2:])
        r, c = _num_to_rc(n, num)
        board[(r, c)] = code
    return board


def _num_to_rc(n, num):
    idx = num - 1
    r = idx // (n // 2)
    c = 2 * (idx % (n // 2)) + (1 if r % 2 == 0 else 0)
    return r, c


def main(argv):
    global MALEYS
    if "maleys" in argv[2:]:  # e.g. frisian_ref.py perft 10 6 maleys
        MALEYS = True
        argv = [a for a in argv if a != "maleys"]
    usage = ("usage: frisian_ref.py perft N DEPTH\n"
             "       frisian_ref.py playouts N GAMES SEED OUTFILE\n"
             "       frisian_ref.py check-start N DEPTH")
    if len(argv) < 2:
        print(usage)
        return 2
    cmd = argv[1]
    if cmd == "perft":
        n, depth = int(argv[2]), int(argv[3])
        pos = start_position(n)
        for d in range(1, depth + 1):
            print("N=%d depth %d  nodes %d" % (n, d, perft(pos, d)))
        return 0
    if cmd == "playouts":
        n, games, seed, out = int(argv[2]), int(argv[3]), int(argv[4]), argv[5]
        lines = playouts(n, games, seed)
        with open(out, "w") as f:
            f.write("\n".join(lines) + "\n")
        print("wrote %d positions to %s" % (len(lines), out))
        return 0
    print(usage)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
