#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_NOTROPHY=1
DW_NEXTAREA="1400:${1:-3}" bash tools/build_linux.sh ${2:-3500} 1 > build/cull/area_nx.txt 2>&1
grep -E "unset variable|done in|DW_NEXTAREA|BUILD|error:" build/cull/area_nx.txt | head -8
grep -E "frame [0-9]+: room" build/cull/area_nx.txt | tail -1 | sed 's/^\[ops so far [0-9]*\] //'
