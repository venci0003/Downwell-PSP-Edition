#!/bin/bash
# build the PSP EBOOT from the current sources into another folder (never touches build/downwell): pspbuild.sh <outdir relative to repo>
cd "$(dirname "$0")/../.."
R="$(pwd)"
OUT_DIR="$R/$1" bash tools/build_psp.sh downwell
