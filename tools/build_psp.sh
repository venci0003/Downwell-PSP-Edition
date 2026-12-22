#!/bin/bash
# Build a PSP project from psp/<name> inside WSL and copy EBOOT.PBP to build/<name>/ in the repo.
# Usage (from repo root, Windows side):  wsl --cd <repo root> -u <user> bash tools/build_psp.sh <name>
# Sources are copied into the Linux home first because the repo path contains spaces and /mnt/d is slow.
set -e
NAME="$1"
REPO="$(pwd)"
export PSPDEV="$HOME/pspdev"
export PATH="$PSPDEV/bin:/usr/bin:/bin"
WORK="$HOME/dwpsp/$NAME"
rm -rf "$WORK" && mkdir -p "$WORK"
cp -r "$REPO/psp/$NAME/." "$WORK/"
if [ -d "${ENGINE_SRC:-$REPO/psp/engine}" ]; then cp -r "${ENGINE_SRC:-$REPO/psp/engine}" "$WORK/engine"; fi
cd "$WORK" && rm -rf build && mkdir build && cd build
psp-cmake .. > cmake.log 2>&1 || { cat cmake.log; exit 1; }
make 2>&1 | grep -E "error|warning|Built target|EBOOT" || true
test -f EBOOT.PBP
OUT="${OUT_DIR:-$REPO/build/$NAME}"
mkdir -p "$OUT"
cp EBOOT.PBP "$OUT/EBOOT.PBP"
ls -la "$OUT/EBOOT.PBP"
