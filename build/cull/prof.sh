#!/bin/bash
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
bash tools/build_linux.sh 2 0 >/dev/null 2>&1
cd "$HOME/dwlinux" && rm -f gmon.out && gcc -O2 -pg -g -fno-inline-functions -std=gnu99 -DDW_PROFILE -o dwprof pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c selftest.c gfx_soft.c pngw.c test_linux.c -lm 2>prof_build.log || { grep error prof_build.log | head; exit 1; }
DW_PSPMODE=1 DW_PRESS="$(cat "$REPO/build/cull/descend.cfg")" ./dwprof "$REPO/pack" 3600 1 > prof_run.txt 2>&1
gprof -b -p ./dwprof gmon.out 2>/dev/null | grep -vE " (gfx_|plot|png|_init)" | head -${1:-32}
