#!/bin/bash
# Build the headless test with AddressSanitizer and run a scripted-input session.  usage: bash tools/run_asan.sh <frames>
REPO="$(pwd)"; OUT="$HOME/dwasan"; rm -rf "$OUT"; mkdir -p "$OUT"; cp "$REPO"/psp/engine/*.c "$REPO"/psp/engine/*.h "$OUT/"; cd "$OUT"
gcc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=gnu99 -o dwtest pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c gfx_soft.c pngw.c test_linux.c -lm 2>build.log || { cat build.log | head; exit 1; }
DW_PRESS="900:32769:3,1000:32784:90" ./dwtest "$REPO/pack" "${1:-1300}" 1 2>&1 | grep -v "^frame \|^\[ops\|calls$" | head -40
