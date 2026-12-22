#!/bin/bash
# DW_DRAWPROBE: which Draw events ever change the game state (hard) or the draw state (soft)? usage: probe.sh <frames> "<DW_STRESS>" [label]   (all frames run as dry frames)
cd "$(dirname "$0")/../.."
N="${1:-3000}"; S="$2"; L="${3:-probe}"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_PRESS_LOOP="1500,7500" DW_DRAWPROBE=1 DW_DRY=1000000
[ -n "$S" ] && export DW_STRESS="$S"
bash tools/build_linux.sh "$N" 1 > build/cull/${L}.txt 2>&1
grep -E "^DRAWPROBE|^done in|BUILD" build/cull/${L}.txt | sort -k2 -n -r | head -${PL:-70}
