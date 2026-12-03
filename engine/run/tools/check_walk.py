#!/usr/bin/env python3
"""Replay a walk file written by `perft N walk ...` in the independent Python reference.

    python3 check_walk.py WALKFILE N [maleys]      (N = 8, 10 or 12; the reference is in ../rules)

For every position of every game the reference must produce the same sorted move list as the
engine, and the move the engine played must be legal in the reference.  Prints the counts and the
number of mismatches (0 means the move generators agree).
"""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rules"))
import frisian_ref as ref

if len(sys.argv) not in (3, 4):
    sys.exit(__doc__)

path, n = sys.argv[1], int(sys.argv[2])
if len(sys.argv) == 4 and sys.argv[3] == "maleys":
    ref.MALEYS = True

games = 0; plies = 0; bad = 0; kings_seen = 0; restricted = 0
pos = None
for line in open(path):
    line = line.rstrip('\n')
    if line == 'G':
        pos = ref.start_position(n); games += 1; continue
    tag, *rest = line.split('\t')
    scan_moves = rest[0]
    chosen = rest[1] if len(rest) > 1 else None
    ref_moves = ';'.join(ref.canonical_moves(pos))
    if ref_moves != scan_moves:
        bad += 1
        if bad <= 5:
            print('MISMATCH game', games, 'ply', plies)
            print('  scan:', scan_moves)
            print('  ref :', ref_moves)
        break
    plies += 1
    if any(p[1] == 'k' for p in pos.board.values()): kings_seen += 1
    if pos.streak.get(pos.side) and pos.streak[pos.side][1] >= 3: restricted += 1
    if chosen is None: continue
    for m in ref.legal_moves(pos):
        if ref.canonical_move(pos, m) == chosen:
            pos = ref.apply_move(pos, m); break
    else:
        print('chosen move not legal in reference:', chosen); bad += 1; break
print('N=%d%s games %d plies %d mismatches %d positions_with_kings %d restricted_positions %d'
      % (n, ' maleys' if ref.MALEYS else '', games, plies, bad, kings_seen, restricted))
