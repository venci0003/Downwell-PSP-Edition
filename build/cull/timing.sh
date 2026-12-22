#!/bin/bash
# engine-only timing (null graphics, -O2, no profiling): timing.sh <frames> "<DW_STRESS>" [VAR=1 ...]  -> runs each of the given env variants 3 times
cd "$(dirname "$0")/../.."
REPO="$(pwd)"; OUT="$HOME/dwtime"; mkdir -p "$OUT"; cp psp/engine/*.c psp/engine/*.h "$OUT/"; cd "$OUT"
gcc -O2 -std=gnu99 -Wno-unused-result -o dwfast pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c selftest.c gfx_null.c test_linux.c -lm 2>build.log || { head build.log; exit 1; }
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat "$REPO/build/cull/shoot.cfg")" DW_PRESS_LOOP="1500,7500" DW_DRY=${DW_DRY:-3}
[ -n "$2" ] && export DW_STRESS="$2"
N="$1"; shift 2
for v in "" "$@"; do
  for r in 1 2 3; do
    t=$( ( [ -n "$v" ] && export "$v"; ./dwfast "$REPO/pack" "$N" 1 2>&1 | grep -E "^done in" ) )
    echo "[${v:-default}] $t"
  done
done
