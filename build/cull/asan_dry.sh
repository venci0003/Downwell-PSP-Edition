#!/bin/bash
# the scripted play-through under ASan + UBSan, every second frame dry (Draw events without drawing)
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1 DW_DRY=2
export DW_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g"
bash build/cull/run.sh asanDry 8200 3000 > /dev/null 2>&1
grep -E "ERROR|runtime error|Sanitizer|done in|ops in draw" build/cull/asanDry.txt | head -12
echo "state lines: $(grep -cE 'frame [0-9]+: room' build/cull/asanDry.txt)"
