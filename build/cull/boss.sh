#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_NOTROPHY=1
DW_NEXTAREA="1400:5" DW_SIDE="${1:-1700}:FINALBOSS" bash tools/build_linux.sh ${2:-6000} 1 > build/cull/boss.txt 2>&1
grep -E "BUILD|error:|^done in" build/cull/boss.txt
grep -E "DW_BOSS" build/cull/boss.txt | awk 'NR%5==1' | head -40
grep -E "frame [0-9]+: room" build/cull/boss.txt | awk 'NR%20==0' | sed 's/^\[ops so far [0-9]*\] //' | cut -c1-150 | head -20
