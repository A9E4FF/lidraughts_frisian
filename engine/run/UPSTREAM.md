# Upstream

Scan 3.1 (2019-07-06), Copyright (C) 2015-2019 Fabien Letouzey, GPL-3.0.
Source: https://github.com/rhalbersma/scan (commit 7aae17e7b7bfc47744601afb1ee7655e18983ce5).

Only the data files needed for Frisian draughts are included.  `scan.ini` selects the variant and the
board size; the prebuilt executables and the other variants' data are left out.

## Changes to Scan

- Board size: the 12 x 12 frame is used for every board; `layout_init` (common.cpp) sets the N x N board in its
  corner, N = 8, 10 or 12, and `bit::init` derives the masks from it.  The port to 72 squares is the 12 x 12 project's
  work (`scan72`).
- Evaluation: `src/eval.cpp` is replaced.  The pattern evaluation is gone; the engine uses the summed-vector networks
  `src/nnet10.*` (10 x 10, `data/eval_frisian10.net`) and `src/nnet12.*` (12 x 12, `data/eval_frisian12.net`), and
  material for 8 x 8 and Maleys.  The original evaluation is kept in `tools/legacy/` only for the first round of training
  labels and for comparison matches.
- Maleys draughts: `src/gen_malays.cpp` (captures and move availability), the stuck-side rule in `pos.cpp` and `search.cpp`,
  and king moves along rows and columns in `bit.cpp`.
- Opening book: keys and move order follow the 10 x 10 book file (`list.cpp`, `move_order`).
- `main.cpp`: the variant is read before the position and hash keys are set up.
- `src/Makefile`: `nnet10.o`, `nnet12.o`, `gen_malays.o`; no bitbases.
