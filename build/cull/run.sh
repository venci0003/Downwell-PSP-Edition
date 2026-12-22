#!/bin/bash
# usage: run.sh <label> <frames> <pngframes...>   (env: DW_PRESS file in build/cull/press.cfg)
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_PRESS="$(cat ${PRESSCFG:-build/cull/descend.cfg})" DW_LINES=${DW_LINES:-400}
L="$1"; N="$2"; shift 2
bash tools/build_linux.sh "$N" 1 "$@" > build/cull/$L.txt 2>&1
grep -E "frame [0-9]+: room|done in|saved|BUILD" build/cull/$L.txt | awk 'NR%12==0 || /done|saved|BUILD/'
