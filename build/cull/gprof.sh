#!/bin/bash
# flat gprof profile of the headless engine under a stress mix. usage: gprof.sh <frames> "<DW_STRESS>" [dry] [extra cflags]
cd "$(dirname "$0")/../.."
REPO="$(pwd)"; N="${1:-2500}"; S="$2"; DRY="${3:-3}"; CF="$4"
OUT="$HOME/dwgprof"; rm -rf "$OUT" && mkdir -p "$OUT"
cp psp/engine/*.c psp/engine/*.h "$OUT/"
cd "$OUT"
gcc -O2 -pg -g -std=gnu99 -Wno-unused-function $CF -o dwtest pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c selftest.c ${GFX:-gfx_soft.c} pngw.c test_linux.c -lm 2>build.log || { cat build.log | head; exit 1; }
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat "$REPO/build/cull/shoot.cfg")" DW_PRESS_LOOP="1500,7500" DW_LINES=5
[ -n "$S" ] && export DW_STRESS="$S"
[ "$DRY" != "0" ] && export DW_DRY="$DRY"
./dwtest "$REPO/pack" "$N" 1 2>&1 | tail -3
gprof -b -p ./dwtest gmon.out 2>/dev/null | head -${GP_LINES:-45}
