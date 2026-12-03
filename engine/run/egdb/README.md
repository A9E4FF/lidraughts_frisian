# Endgame databases (Frisian 8x8)

Perfect win/draw/loss knowledge, with the distance to the end of the game, for every Frisian 8x8 position with
2 to 4 pieces. This is new code for lidraughts_frisian, not part of upstream rún. It links rún's position code and
move generator (`../src`; the only change there is a setter for the king-move counter, see `../VENDORED.md`), so the database plays by exactly the rules the engine plays.

    sh engine/run/egdb/build.sh          # build, generate 2-4 pieces into engine/run/egdb/data/frisian8/, run all checks
    cd engine/run
    ./egdb/egdb probe frisian8 egdb/data "W:WK1,K2,K3:BK32"
    W:WK1,K2,K3:BK32
    white to move: win in 3 plies
      1-24         win in 3 plies
      ...

CI (`egdb` job in `.github/workflows/ci.yml`) runs `build.sh 4` and keeps `frisian8-egdb.tar.xz` as a build artifact
for 30 days. The data is not committed.

## Commands

| | |
|---|---|
| `egdb gen VARIANT MAX DIR` | generate every slice with 2..MAX pieces into `DIR/VARIANT/`, plus `stats.tsv` |
| `egdb probe VARIANT DIR FEN [--white-king-moves SQ:N] [--black-king-moves SQ:N]` | value of the position and of each legal move. Extra FEN fields (lidraughts adds some) are ignored. The options set a side's king-move counter: its king on `SQ` has made `N` (1-3) quiet moves in a row |
| `egdb verify VARIANT MAX DIR` | recomputes every position from its successors' stored values and checks the index round trip |
| `egdb sample VARIANT DIR PIECES COUNT SEED` | random positions with their values (Hub string, FEN, result, distance) |
| `egdb dump VARIANT DIR MATERIAL` | every position of one slice, e.g. `w1m1k_b0m1k` |
| `egdb stats VARIANT MAX DIR` | the size and time table below |

The probe library is `egdb.hpp` / `egdb.cpp` (`egdb::Probe`, `egdb::Index`), with no dependencies
beyond rún's `src/`.

## Sizes and times (8x8, 2-4 pieces)

Generated on the 4-core cloud container (the CI runner is similar), with `-O2` and OpenMP:

| pieces | slices | positions | wins | draws | losses | longest (plies) | bytes | seconds |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2 | 4 | 3,488 | 1,521 | 1,271 | 696 | 15 | 3,608 | 0.0 |
| 3 | 12 | 489,072 | 262,168 | 100,445 | 126,459 | 54 | 496,416 | 1.9 |
| 4 | 25 | 32,321,844 | 18,453,201 | 5,613,189 | 8,255,454 | 58 | 33,137,424 | 130 |

Positions are counted with White to move and include the king-move counter states. All 2-4 piece files take 33 MB
raw and 3.3 MB as `tar.xz` (4.9 MB gzip).

Five pieces would have 1.38 billion index entries (1.4 GB raw) and an estimated few hours of generation on 4 cores.
`egdb gen frisian8 5 DIR` runs it with the same code, but it is too large for the local site, so it is not part of
this step.

## How it works

**Slices and index.** One file per material signature with White to move (white men, white kings, black men, black
kings), e.g. `w1m1k_b0m1k.egdb`. A position with Black to move is looked up through its twin with colours swapped and
the board turned by 180 degrees. The index combines: the white men as a combination over the 28 squares a white man
can stand on (not its promotion row 1-4), the black men likewise (squares 1-28; the rare overlaps of the two are
marked invalid), the white kings over the squares left free, the black kings over what is still free, and then the
king-move counter state of each side.

**File format.** A 24-byte header (`FEGDB1`, board size, variant flag, the four piece counts, the number of
entries) and one byte per index entry: 0 not a position, 1 draw, 2 + d loss in d plies, 129 + d win in d plies
(d up to 126; the longest 8x8 distance with 4 pieces is 58).

**Generation.** Slices are solved from fewer to more pieces and, for the same number, from fewer to more men, so
captures and promotions always lead into a solved slice. Quiet moves of a slice lead into its colour-flipped twin,
so each slice is solved together with its twin. Pass 0 marks the game ends (no legal move: a loss for the side to
move). Pass k then marks a position as won in k if a move reaches a position lost in k-1, and as lost in k if every
move reaches a position won in at most k-1; successors are only counted when their distance is below k, which makes
the distances exact (the winner takes the shortest win, the loser the longest loss). When a pass changes nothing and
k is past the longest distance of the slices it depends on, whatever is left is a draw.

## Rules, and how the database treats them

- **Majority capture by value** (man 1000, king 1999, a king capture of equal value preferred), captured pieces
  staying until the sequence ends, men capturing in all eight directions, flying kings: all from rún's move
  generator (`src/gen.cpp`), not re-implemented here.
- **King-move limit.** A side that still has men may not move the same king quietly more than three times in a row.
  This makes positions depend on their history, so the counter is part of the index rather than ignored: for each
  side that has both men and kings there are 1 + 3 x kings states (no counter, or king k of that side, sorted by
  square, with 1, 2 or 3 moves made). The counter changes exactly as in rún's `Pos::succ`: a quiet move of the same
  king adds one, another king starts at one, any man move or capture clears it, and the opponent's counter survives
  as long as its king stands and it has men. A side without men has no counter. A FEN carries no counter, so
  `probe` assumes none unless `--white-king-moves` / `--black-king-moves` is given. Example: `W:WK7,10:BK9` is a win
  in 13 plies, but after three quiet moves of the king on 7 it is a loss in 2 (only 10-6 is left).
- **Draws.** The database's draws are the positions neither side can force to an end, i.e. repetition draws, which
  is how rún's search treats them (a repeated position scores 0). The site's extra move-count rules for kings-only
  endings (lidraughts `Frisian.maxDrawingMoves`: one king each is drawn after 2 moves each, two kings against one
  after 7 moves each) are **not** applied: the database gives the result under pure play, and the distance lets the
  caller apply the rule. For example 2 kings against 1 king on 8x8 is a win for the side with two kings in 14,716 of
  14,880 positions with that side to move; the longest of those wins takes 15 plies, so a few of them run past the
  site's 7-move limit (14 plies) and are draws on the site. A caller compares `dist` with the site's counter.

## Checks (all run by `build.sh` and in CI)

1. `egdb verify`: every one of the 32.8 million positions is recomputed from its successors' stored values (win in
   1 + the shortest losing successor, loss in 1 + the longest winning successor when all successors win, draw
   otherwise) and the index round-trips. A table that passes this is the exact game value under the move generator:
   no draw can hide a forced result and every distance is optimal.
2. `ref_check.py`: an independent solver on rún's Python reference rules (`rules/frisian_ref.py`, which shares no
   code with the C++ move generator) solves all 785,292 positions with up to 3 pieces, both sides to move and every
   counter state, and compares them with the database: all 492,560 White-to-move entries match in result and distance.
3. `search_check.py`: 300 random positions per piece count are searched by the native rún engine (`./scan hub`,
   depth 20, no database). Every result rún proves (score beyond +-80, i.e. a forced win or loss) agrees with the
   database: 687 of 900 positions, 686 with the same distance (one 4-piece win where rún found a longer path at that
   depth). rún proves no result in any database draw.
4. `hand_check.sh`: positions analysed by hand, e.g. king against king on the long diagonal (`W:WK29:BK15` win in 1;
   `W:WK29:BK4` loss in 2, the king in the corner cannot capture the king in the other corner and every move is
   taken), a blocked man (`W:W5:BK1` lost at once), the king-move limit example above, and three kings against one
   (`W:WK1,K2,K3:BK32` win in 3 by the sacrifice 1-24).

## Shipping it with the local site (not wired yet)

The UI is not touched in this step (that comes after L2 and R3). The intended path, since the local site must open
from `file://` without `fetch`:

- Compile `egdb.cpp` with the WASM build of rún (R2) and expose a `probe(fen)` call next to `scan_command`.
- Ship the 2-4 piece 8x8 files as one compressed blob (3.3 MB xz, or about 5 MB gzip if the browser has to
  decompress it with `DecompressionStream`), embedded as base64 in a `.js` file loaded with a script tag, like R2's
  nets, and only when a Frisian 8x8 game is opened. 2-3 pieces alone are 0.5 MB raw and could be inlined always.
- The analysis board can then show "win in N" / "draw" for 4 pieces or fewer and use the probe in rún's search
  (`bb::probe` is stubbed today, see `src/bb_stub.cpp`).
- The same generator handles Frisian 10x10 and Maleys (`egdb gen frisian10|maleys10 ...`; Maleys's
  "a blocked side with pieces wins" is already in the game-end rule), but those have not been generated or checked yet.
