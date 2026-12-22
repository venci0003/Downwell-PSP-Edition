#!/bin/bash
# Runs a previously built ~/dwlinux/dwtest with extra env vars.  usage: bash tools/run_linux.sh frames draw
REPO="$(pwd)"
cd "$HOME/dwlinux"
./dwtest "$REPO/pack" "${1:-60}" "${2:-0}" 2>&1 | head -${DW_LINES:-150}
