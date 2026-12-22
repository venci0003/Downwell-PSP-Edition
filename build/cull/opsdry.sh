#!/bin/bash
# VM ops per code entry in a pacing-like run (2 of 3 frames dry) with everything on. usage: opsdry.sh <frames> "<DW_STRESS>" [label]
cd "$(dirname "$0")/../.."
N="${1:-3000}"; S="$2"; L="${3:-opsdry}"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_PRESS_LOOP="1500,7500" DW_DRY=3
[ -n "$S" ] && export DW_STRESS="$S"
bash tools/build_linux.sh "$N" 1 > build/cull/${L}.txt 2>&1
grep -E "^done in|ops in draw" build/cull/${L}.txt
sed -n '/VM ops per code entry/,/texture draws/p' build/cull/${L}.txt | head -${TOPN:-30}
