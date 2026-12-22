#!/bin/bash
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
export DW_PSPMODE=1 DW_PRESS="$(cat "$REPO/build/cull/descend.cfg")" DW_CALLS=1 DW_LINES=6000
bash tools/build_linux.sh 3600 1 > build/cull/calls_out.txt 2>&1
grep -A32 "most called functions" build/cull/calls_out.txt
