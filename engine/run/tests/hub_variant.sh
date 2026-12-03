#!/bin/sh
# lidraughts_frisian: one binary switches variant over the Hub protocol (set-param name=variant).
# For each variant, a fixed-depth search after switching through the other variants must give the same
# move as a fresh engine set to that variant before "init".  Run from anywhere: sh engine/run/tests/hub_variant.sh
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
[ -x ./scan ] || make -s -C src

search() {  # commands before the search -> the "done" line of a depth-6 search from the start position
  printf "hub\nset-param name=book value=false\n$1pos start\nlevel depth=6\ngo think\nquit\n" | ./scan hub 2>&1 | grep '^done' | tail -1
}

fail=0
for v in frisian8 frisian10 frisian12 maleys10; do
  fresh=$(search "set-param name=variant value=$v\ninit\n")
  switched=""
  for w in frisian8 frisian10 frisian12 maleys10; do
    [ "$w" = "$v" ] && continue
    switched="${switched}set-param name=variant value=$w\npos start\nlevel depth=3\ngo think\n"
  done
  after=$(search "init\n${switched}set-param name=variant value=$v\n")
  if [ -n "$fresh" ] && [ "$fresh" = "$after" ]; then echo "ok    $v: $fresh"; else echo "FAIL  $v: fresh '$fresh', after switching '$after'"; fail=1; fi
done

# a bad variant is refused without stopping the engine
out=$(printf "hub\ninit\nset-param name=variant value=bogus\nping\nquit\n" | ./scan hub 2>&1)
case "$out" in *"error"*pong*) echo "ok    bad variant refused" ;; *) echo "FAIL  bad variant: $out"; fail=1 ;; esac

# the 10 x 10 opening book still answers after a switch (hash keys do not depend on the start variant):
# a book move is reported as "info score=... pv=..." without a search depth
bookline() { printf "hub\n$1init\nset-param name=variant value=frisian10\npos start\nlevel depth=1\ngo think\nquit\n" | ./scan hub 2>&1 | grep '^info' | tail -1; }
b1=$(bookline "")
b2=$(bookline "set-param name=variant value=frisian12\n")
case "$b1" in *depth=*|"") echo "FAIL  10 x 10 book not used: '$b1'"; fail=1 ;; esac
if [ "$b1" = "$b2" ]; then echo "ok    10 x 10 book after switching from frisian12: $b2"; else echo "FAIL  book: fresh '$b1', after switching '$b2'"; fail=1; fi

if [ $fail -eq 0 ]; then echo "all hub checks passed"; else echo "some hub checks FAILED"; exit 1; fi
