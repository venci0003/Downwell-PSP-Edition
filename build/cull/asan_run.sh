#!/bin/bash
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
export DW_PSPMODE=1 DW_PRESS="$(cat build/cull/long.cfg)" ASAN_OPTIONS=detect_leaks=0
bash tools/build_linux.sh 2 0 >/dev/null 2>&1
cd "$HOME/dwlinux" && gcc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=gnu99 -o dwtest_asan pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c selftest.c gfx_soft.c pngw.c test_linux.c -lm 2>asan_build.log || { grep error asan_build.log | head; exit 1; }
./dwtest_asan "$REPO/pack" ${1:-9000} 1 > "$REPO/build/cull/asan.txt" 2>&1
grep -E "ERROR|runtime error|SUMMARY" "$REPO/build/cull/asan.txt" | head
grep -E "^culling|^done in" "$REPO/build/cull/asan.txt"
grep -E "frame [0-9]+: room" "$REPO/build/cull/asan.txt" | awk '{print $5,$6,$7,$8}' | uniq -c -w 14 | head -20
