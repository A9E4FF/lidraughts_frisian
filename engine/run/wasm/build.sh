#!/bin/sh
# WebAssembly build of the vendored rún engine for the browser (lidraughts_frisian, task R2).
#   sh engine/run/wasm/build.sh        builds public/vendor/run/ (needs emcc on PATH: source emsdk_env.sh)
# Output (all plain scripts, loadable from file:// with <script> tags):
#   public/vendor/run/run-engine.js           loader (window.RunEngine) + the engine worker (wasm inlined, all 4 variants)
#   public/vendor/run/run-data-<name>.js      data files, loaded by run-engine.js only for the variant that needs them
#                                             (run-data-egdb_frisian8.js: the 8x8 endgame databases, loaded by the first probe)
# See engine/run/wasm/README.md.
set -e
WASM=$(cd "$(dirname "$0")" && pwd)
RUN=$(cd "$WASM/.." && pwd)
REPO=$(cd "$RUN/../.." && pwd)
OUT=${OUT:-$REPO/public/vendor/run}
BUILD=${BUILD:-$WASM/build}
mkdir -p "$BUILD" "$OUT"

# src/Makefile's objects, with thread.cpp (stdin thread) replaced by input_wasm.cpp; no dxp/socket server in the browser
SRCS="bb_stub bit blockade book common dxp eval mobility nnet8 nnet10 nnet12 fen game gen gen_malays hash hub libmy list main move pos
      score search socket sort terms tt util var"

CXXFLAGS="-std=c++14 -fno-rtti -O3 -DNDEBUG -fwasm-exceptions -I$RUN/src"
OBJS=""
for s in $SRCS; do
  case $s in main) DEF=-DRUN_EGDB ;; *) DEF= ;; esac   # main.cpp: the "probe" command (patch 6)
  em++ $CXXFLAGS $DEF -c "$RUN/src/$s.cpp" -o "$BUILD/$s.o"
  OBJS="$OBJS $BUILD/$s.o"
done
em++ $CXXFLAGS -c "$WASM/input_wasm.cpp" -o "$BUILD/input_wasm.o"
# endgame database probe (Frisian 8x8): the database library of engine/run/egdb and the Hub command that uses it
em++ $CXXFLAGS -I"$RUN/egdb" -c "$RUN/egdb/egdb.cpp" -o "$BUILD/egdb.o"
em++ $CXXFLAGS -I"$RUN/egdb" -c "$WASM/probe_wasm.cpp" -o "$BUILD/probe_wasm.o"
OBJS="$OBJS $BUILD/egdb.o $BUILD/probe_wasm.o"

em++ -O3 -fwasm-exceptions $OBJS "$BUILD/input_wasm.o" -o "$BUILD/run-worker.js" \
  -sENVIRONMENT=worker -sSINGLE_FILE=1 -sSINGLE_FILE_BINARY_ENCODE=0 -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=65536 \
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 -sMAXIMUM_MEMORY=2147483648 -sSTACK_SIZE=8388608 \
  -sEXPORTED_FUNCTIONS=_main,_scan_command -sEXPORTED_RUNTIME_METHODS=ccall,FS -sFORCE_FILESYSTEM=1 \
  -sEXIT_RUNTIME=0 $EMFLAGS --pre-js "$WASM/pre.js" --embed-file "$WASM/scan.ini@scan.ini"

# the endgame databases (EGDB, default engine/run/egdb/data; else the committed frisian8-egdb.tar.xz) go into run-data-egdb_frisian8.js
# without generated data (CI, a fresh checkout) the committed archive egdb/frisian8-egdb.tar.xz (2-4 pieces) is used
EGDB=${EGDB:-$RUN/egdb/data}
if [ ! -d "$EGDB/frisian8" ]; then
  EGDB=$(mktemp -d)
  tar -C "$EGDB" -xJf "$RUN/egdb/frisian8-egdb.tar.xz"
fi
node "$WASM/pack.js" "$BUILD/run-worker.js" "$RUN/data" "$WASM/loader.js" "$OUT" "$EGDB"
ls -l "$OUT"
