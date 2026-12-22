#!/bin/bash
# Build and run the headless engine test under WSL gcc.
# Usage (from repo root):  wsl --cd <repo root> -u <user> bash tools/build_linux.sh [frames] [draw]
REPO="$(pwd)"
OUT="$HOME/dwlinux"
rm -rf "$OUT" && mkdir -p "$OUT"
cp "${ENGINE_SRC:-$REPO/psp/engine}"/*.c "${ENGINE_SRC:-$REPO/psp/engine}"/*.h "$OUT/"
cd "$OUT"
gcc -O1 -g -std=gnu99 -Wall -Wno-unused-function -Wno-unused-variable -o dwtest dw*.c 2>/dev/null || true
gcc -O1 -g -DDW_PROFILE $DW_CFLAGS -std=gnu99 -Wall -Wno-unused-function -o dwtest pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c trophy.c selftest.c gfx_soft.c pngw.c test_linux.c -lm 2>build.log
RC=$?
grep -E "error|warning" build.log | head -40
if [ $RC -ne 0 ]; then echo "BUILD FAILED"; exit 1; fi
echo "BUILD OK"
FRAMES="${1:-60}"; DRAW="${2:-0}"; shift 2; PNGS="$*"; mkdir -p "$REPO/build/shots"
DW_PNG="$REPO/build/shots/f" ./dwtest "$REPO/pack" "$FRAMES" "$DRAW" ${PNGS} 2>&1 | head -${DW_LINES:-150}
