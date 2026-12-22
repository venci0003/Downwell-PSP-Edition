#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_NOTROPHY=1
DW_NEXTAREA="1400:5" DW_SIDE="1700:FINALBOSS" DW_BOSSHP="2300:10" bash tools/build_linux.sh ${1:-9000} 1 > build/cull/boss2.txt 2>&1
grep -E "BUILD|error:|^done in|DW_BOSSHP" build/cull/boss2.txt
grep -E "DW_BOSS:" build/cull/boss2.txt | head -40
grep -E "frame [0-9]+: room" build/cull/boss2.txt | sed 's/^\[ops so far [0-9]*\] //' | grep -o "frame [0-9]*: room=[A-Za-z0-9]* instances=[0-9]* \|errors=[0-9]*" | paste - - | awk '{print}' | uniq -f2 | head -40
