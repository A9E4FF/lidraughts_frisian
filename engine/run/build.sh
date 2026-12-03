#!/bin/sh
# Native build of the vendored rún engine (lidraughts_frisian).  Needs g++ and make.
#   sh engine/run/build.sh          builds engine/run/scan and the test tools perft, parity and difftest
#   sh engine/run/build.sh check    also runs the engine checks (perft, Python reference, Hub variant switch)
# The Makefile uses -mpopcnt -mbmi2 (x86-64 with BMI2); remove -mbmi2 in src/Makefile on older CPUs.
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
make -C "$ROOT/src"
make -C "$ROOT/tools" perft parity difftest
if [ "$1" = "check" ]; then
  sh "$ROOT/tests/run_all.sh"
  sh "$ROOT/tests/hub_variant.sh"
fi
