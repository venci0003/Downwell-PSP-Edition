#!/bin/bash
# gprof the headless engine over a scripted session.  usage: DW_PRESS=... bash tools/profile_linux.sh <frames>
REPO="$(pwd)"; OUT="$HOME/dwprof"; rm -rf "$OUT"; mkdir -p "$OUT"; cp "$REPO"/psp/engine/*.c "$REPO"/psp/engine/*.h "$OUT/"; cd "$OUT"
gcc -O2 -pg -g -std=gnu99 -o dwtest pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c gfx_soft.c pngw.c test_linux.c -lm 2>build.log || { head build.log; exit 1; }
./dwtest "$REPO/pack" "${1:-2000}" 1 > run.txt 2>&1
gprof -b -p ./dwtest gmon.out 2>/dev/null | head -${2:-30}
