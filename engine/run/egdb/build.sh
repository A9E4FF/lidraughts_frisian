#!/bin/sh
# Frisian 8x8 endgame databases (lidraughts_frisian).  Needs g++ with OpenMP, make, python3 and xz.
#   sh engine/run/egdb/build.sh [MAX_PIECES]     build egdb and scan, generate 2..MAX_PIECES (default 4) into
#                                                engine/run/egdb/data/frisian8/, then run every check
# Checks: `egdb verify` (each stored value follows from its successors' values), ref_check.py (all positions up to
# 3 pieces solved independently with the Python reference rules), search_check.py (rún's search never contradicts
# the database), hand_check.sh (hand-analysed positions).  Ends with data/frisian8-egdb.tar.xz.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(dirname "$HERE")
MAX=${1:-4}
make -s -C "$ROOT/src"
make -s -C "$HERE"
cd "$ROOT"
mkdir -p egdb/data
start=$(date +%s)
./egdb/egdb gen frisian8 "$MAX" egdb/data
echo "generation: $(( $(date +%s) - start )) s"
./egdb/egdb verify frisian8 "$MAX" egdb/data | tail -1
python3 egdb/ref_check.py 8 3 egdb/data | tail -1
python3 egdb/search_check.py egdb/data 300 20 "$MAX"
sh egdb/hand_check.sh egdb/data
./egdb/egdb stats frisian8 "$MAX" egdb/data
tar -C egdb/data -cJf egdb/data/frisian8-egdb.tar.xz frisian8
ls -l egdb/data/frisian8-egdb.tar.xz
