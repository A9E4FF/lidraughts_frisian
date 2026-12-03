# rún, vendored

The Frisian draughts engine rún (Scan 3.1 by Fabien Letouzey, ported to Frisian 8 x 8, 10 x 10, 12 x 12 and Maleys 10 x 10),
copied into lidraughts_frisian so that the site's analysis is built from this repository. GPL-3.0, see `LICENSE`
and `UPSTREAM.md`.

| | |
|---|---|
| Source | https://github.com/A9E4FF/run (read only for this project) |
| Commit | `d2d714cd3bf519f4926fea9cea7795978867dae2` (2026-12-03, "Merge the empty base into the engine port"); 8 x 8 network and `nnet8` from `415d343` (branch `claude/project-thread-cac0xc`, "Add trained 8 x 8 Frisian network (round 2)") |
| Vendored | 2026-12-03 |

## What was copied

| Here | Upstream |
|---|---|
| `engine/run/` (`src/`, `data/`, `tools/`, `scan.ini`, `protocol.txt`, `readme.txt`, `UPSTREAM.md`) | `engine/` |
| `engine/run/rules/` | `rules/` (Python reference and array move generator) |
| `engine/run/tests/run_all.sh` | `tests/run_all.sh` |
| `engine/run/LICENSE` | `LICENSE` |

Not copied: `docs/` (the 10 x 10 project's notes), `tools/hub_match_patch/` (a patch for an external match tool).

The data files are committed as plain files (no Git LFS, the repository does not use it); all are below GitHub's
50 MB warning size: `data/eval_frisian12.net` 11.2 MB, `data/eval_frisian8.net` 7.6 MB, `tools/legacy/data/eval_frisian` 8.5 MB,
`data/eval_frisian10.net` 7.7 MB, `data/book_frisian10` 5.2 MB.

## Site variant → rún variant

| Site key (lidraughts_frisian) | rún `variant` | Board | Evaluation |
|---|---|---|---|
| `frisian8` | `frisian8` | 8 x 8, 3 rows of men | network `data/eval_frisian8.net` (round 2 of self-play, from A9E4FF/run `415d343`) |
| `frisian` | `frisian10` | 10 x 10, 4 rows | network `data/eval_frisian10.net`, book `data/book_frisian10` |
| `frisian12` | `frisian12` | 12 x 12, 5 rows | network `data/eval_frisian12.net` |
| `maleys` | `maleys10` | 10 x 10, 4 rows | material only |

Squares are numbered 1..N²/2 row by row from the top, White at the bottom, on every board (as on the site).

## Build and check

    sh engine/run/build.sh          # builds engine/run/scan, tools/perft, tools/difftest (g++, make)
    sh engine/run/build.sh check    # plus all checks below (needs python3)

- `tests/run_all.sh` (upstream): perft from the start position for all four variants, random games replayed in the
  Python reference, the 10 x 10 rules against the array implementation.
- `tests/hub_variant.sh` (new): one binary switches variant over the Hub protocol and searches exactly like a fresh
  engine set to that variant; the 10 x 10 book still answers after a switch; a bad variant is refused.

CI runs `build.sh check` in the `engine` job of `.github/workflows/ci.yml`.

Run the engine from `engine/run` (it reads `scan.ini` and `data/` relative to the current folder):

    cd engine/run && ./scan hub
    hub
    set-param name=variant value=frisian12
    init
    pos start
    level depth=10
    go analyze

## Local patches

Every patch is marked `lidraughts_frisian` in a comment where it is not obvious.

1. **Hub `variant` parameter** (`src/main.cpp`): `hub` lists `variant` as an enum of `frisian8 frisian10 frisian12 maleys10`
   (upstream still listed Scan's `normal killer bt frisian losing`). `set-param name=variant value=...` validates the
   value (`error` "bad variant" otherwise, instead of exiting), and when it changes the variant it redoes the
   variant-dependent set-up: bit masks, hash keys and start position (`setup_variant`), and if `init` was already
   received, book and evaluation too; it clears the hash table and resets the game to the new start position. So the
   variant can be set before `init` (the usual Hub order) or at any time later. `scan.ini` stays the default.
2. **Re-initialisation is safe** (needed by 1):
   - `src/bit.cpp`: `bit::init` clears its move and capture tables before filling them (they were or-ed into, so a
     second init with another board size mixed the two boards; e.g. Maleys → Frisian 10 x 10 crashed in the book loader).
   - `src/eval.cpp`: `eval_init` drops the previous variant's networks.
   - `src/book.cpp`: `book::init` forgets the previous book when the new variant has none.
   - `src/libmy.*` (`ml::rand_reset`) and `setup_variant`: hash keys are always drawn from the default-seeded generator,
     as at upstream start-up, so they do not depend on the variant the engine started with (the 10 x 10 book is
     keyed by them).
3. **`scan.ini` comment**: upstream said "maleys10 is not implemented yet"; it is (perft 9, 25, 128, 606, 3091 and
   200 random games match the Python reference), so the comment now lists all four variants. The INI reader only
   accepts one comment line before a setting.
4. **King-move counter setter** (`src/pos.hpp`, for the endgame databases): `Pos::set_king_moves(side, wolf, count)`
   sets a side's three-move counter on a position built from its pieces. Nothing in the engine calls it; search and
   move generation are unchanged.
5. **Paths for the new layout**: `tools/check_walk.py` finds the reference in `../rules` (upstream `../../rules`);
   `tests/run_all.sh` uses `engine/run` as its root.

7. **8 x 8 network** (task "Bring 8x8 network into the site"): `src/nnet8.cpp` and `src/nnet8.hpp` copied unchanged
   from A9E4FF/run `415d343` (`engine/src/`), `data/eval_frisian8.net` from the same commit (trained by the person,
   round 2 of self-play, about 83 % against material at depth 6 over 400 games). `src/eval.cpp`: the `frisian8`
   branch loads the network and scores with it (`dense8`, the dense square numbers the network uses); a missing file
   falls back to material. Maleys stays material only, so the Maleys branch of the upstream evaluation is not copied.
   `src/Makefile` builds `nnet8.o`; `wasm/build.sh` compiles `nnet8`; `wasm/pack.js` ships `eval_frisian8.net`.
   Re-copy these files when A9E4FF/run trains a new 8 x 8 network, and keep the evaluation hook in `eval.cpp` in step.
8. **Maleys search speed** (`src/search.cpp`, the one-ply threat extension in `qs`): the extension for a side that
   can capture next ("threat" positions) was applied at every quiescence node. Maleys has threats almost everywhere,
   so the search never reached its horizon: depth 5 from the start took 7.6 M nodes and 15 s. Now the extension is
   not used in Maleys beyond the nominal depth (`ply <= depth`), so it still ends. Depth 8 from the start: about
   4.8 k nodes (was 7.6 M at depth 4). Frisian and the other variants are unchanged, and perft and the 200-game
   Python comparison are unchanged (the patch changes search only, not move generation).

New files: `VENDORED.md`, `build.sh`, `.gitignore` (build products), `tests/hub_variant.sh`, and `egdb/` (endgame
database generator, probe and checks for Frisian 8x8, see `egdb/README.md`; its only change in `src/` is patch 4).

## Updating from upstream

Copy the same folders from a newer commit of A9E4FF/run, re-apply the patches above (`git diff` of this folder
against the commit listed here shows them), update the commit in this file and run `sh engine/run/build.sh check`.

## Browser build (task R2)

`engine/run/wasm/` builds the engine to WebAssembly for the local site (`public/vendor/run/`); see
`wasm/README.md`. It compiles the unchanged `src/` files and only replaces `src/thread.cpp` (stdin thread) with
`wasm/input_wasm.cpp`; no upstream file is patched for it. CI job `engine-wasm` rebuilds it and compares it with
the native engine in headless Chromium.

