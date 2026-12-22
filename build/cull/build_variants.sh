#!/bin/bash
# builds the PSP EBOOT twice: with the engine as it was before the gem-bar / gfx_psp edits (build/snap1) and with the current engine
cd "$(dirname "$0")/../.."
R="$(pwd)"
ENGINE_SRC=build/snap1 OUT_DIR="$R/build/variants/old" bash tools/build_psp.sh downwell
OUT_DIR="$R/build/variants/new" bash tools/build_psp.sh downwell
