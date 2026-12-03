#!/usr/bin/env python3
"""Independent check of the Frisian endgame databases with rún's Python reference rules (rules/frisian_ref.py).

Solves every position with up to MAX_PIECES pieces (both sides to move, every king-move counter state) by a plain
retrograde analysis over the reference move generator, which shares no code with the C++ generator, and compares
win/draw/loss and the distance in plies with `egdb dump` for every slice.

    python3 egdb/ref_check.py [N] [MAX_PIECES] [DIR]      (from engine/run; defaults 8 3 egdb/data)

Only 8 x 8 Frisian is generated so far, so N = 8.  3 pieces take about a minute; 4 pieces would take hours in Python.
"""

import itertools
import os
import subprocess
import sys
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "rules"))
import frisian_ref as ref  # noqa: E402

W, B = ref.WHITE, ref.BLACK


def num_to_rc(n, num):
    half = n // 2
    r = (num - 1) // half
    c = 2 * ((num - 1) % half) + (1 if r % 2 == 0 else 0)
    return (r, c)


def key(pos):
    return (frozenset(pos.board.items()), pos.side,
            pos.streak.get(W), pos.streak.get(B))


def counter_states(board, side):
    """None, or (king square, 1..3) for a side that has men and kings."""
    kings = [p for p, v in board.items() if v == side + "k"]
    men = any(v == side + "m" for v in board.values())
    out = [None]
    if men:
        out += [(p, c) for p in kings for c in (1, 2, 3)]
    return out


def all_positions(n, max_pieces):
    sq = [num_to_rc(n, k) for k in range(1, n * n // 2 + 1)]
    for total in range(2, max_pieces + 1):
        for squares in itertools.combinations(sq, total):
            for kinds in itertools.product(("wm", "wk", "bm", "bk"), repeat=total):
                if not any(k[0] == "w" for k in kinds) or not any(k[0] == "b" for k in kinds):
                    continue
                board = dict(zip(squares, kinds))
                if any(v == "wm" and p[0] == 0 for p, v in board.items()):
                    continue
                if any(v == "bm" and p[0] == n - 1 for p, v in board.items()):
                    continue
                for side in (W, B):
                    for sw in counter_states(board, W):
                        for sb in counter_states(board, B):
                            yield ref.Position(n, board, side, {W: sw, B: sb})


def solve(n, max_pieces):
    """value[key] = ('win' | 'loss', plies); missing keys are draws."""
    succ_count = {}
    preds = defaultdict(list)
    value = {}
    frontier = []
    for pos in all_positions(n, max_pieces):
        k = key(pos)
        moves = ref.legal_moves(pos)
        succ_count[k] = len(moves)
        if not moves:
            value[k] = ("loss", 0)
            frontier.append(k)
            continue
        for mv in moves:
            child = ref.apply_move(pos, mv)
            ck = key(child)
            preds[ck].append(k)
            if not any(v[0] == child.side for v in child.board.values()):
                if ck not in value:
                    value[ck] = ("loss", 0)
                    frontier.append(ck)
    # layered retrograde: a loss in d makes its predecessors wins in d + 1; a position whose successors are all
    # wins becomes a loss once the last of them (the longest) is reached
    remaining = dict(succ_count)
    d = 0
    while frontier:
        nxt = []
        for k in frontier:
            res, dist = value[k]
            for p in preds.get(k, ()):
                if p in value:
                    continue
                if res == "loss":
                    value[p] = ("win", dist + 1)
                    nxt.append(p)
                else:
                    remaining[p] -= 1
                    if remaining[p] == 0:
                        value[p] = ("loss", dist + 1)
                        nxt.append(p)
        frontier = nxt
        d += 1
    return value


def parse_fen(n, fen):
    turn, *parts = fen.split(":")
    board = {}
    for part in parts:
        side = part[0].lower()
        for tok in filter(None, part[1:].split(",")):
            kind = "m"
            if tok.startswith("K"):
                kind, tok = "k", tok[1:]
            if "-" in tok:
                a, b = map(int, tok.split("-"))
                nums = range(a, b + 1)
            else:
                nums = [int(tok)]
            for x in nums:
                board[num_to_rc(n, x)] = side + kind
    return board, W if turn == "W" else B


def main(argv):
    n = int(argv[1]) if len(argv) > 1 else 8
    max_pieces = int(argv[2]) if len(argv) > 2 else 3
    data = argv[3] if len(argv) > 3 else os.path.join(HERE, "data")
    variant = "frisian%d" % n
    egdb = os.path.join(HERE, "egdb")

    value = solve(n, max_pieces)
    print("reference: %d positions solved" % len(value))

    mats = sorted(os.path.basename(f)[:-5] for f in os.listdir(os.path.join(data, variant)) if f.endswith(".egdb"))
    bad = checked = 0
    for mat in mats:
        counts = [int(c) for c in mat.replace("w", "").replace("_b", "m").replace("k", "").split("m") if c]
        if sum(counts) > max_pieces:
            continue
        out = subprocess.run([egdb, "dump", variant, data, mat], check=True, capture_output=True, text=True).stdout
        n_here = bad_here = 0
        for line in out.splitlines():
            fen, wc, bc, res, dist = line.split("\t")
            board, side = parse_fen(n, fen)
            streak = {}
            for s, c in ((W, wc), (B, bc)):
                if c != "-":
                    q, cnt = c.split(":")
                    streak[s] = (num_to_rc(n, int(q)), int(cnt))
            pos = ref.Position(n, board, side, streak)
            want = value.get(key(pos), ("draw", 0))
            got = (res, int(dist))
            n_here += 1
            if want != got:
                if bad_here < 5:
                    print("  %s %s %s: egdb %s, reference %s" % (fen, wc, bc, got, want))
                bad_here += 1
        print("%-14s %8d positions  %s" % (mat, n_here, "ok" if bad_here == 0 else "%d WRONG" % bad_here))
        bad += bad_here
        checked += n_here
    print("%d positions compared, %d differ" % (checked, bad))
    return 1 if bad or checked == 0 else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
