#!/bin/bash
# end to end: the game's steamAchGet script, called through the VM function table, must reach trophy.c
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_CALLACH=1500 DW_TROPHYDBG=1
bash tools/build_linux.sh 1600 0 2>&1 | grep -E "trophies unlocked|steamAchGet|DW_CALLACH|VM error" | head -6
