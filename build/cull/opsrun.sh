#!/bin/bash
# VM ops per code entry for a stress mix with the natives off. usage: opsrun.sh <frames> "<DW_STRESS>" [label]
cd "$(dirname "$0")/../.."
N="${1:-1500}"; S="$2"; L="${3:-opsrun}"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_PRESS_LOOP="1500,7500" DW_NOFAST=1 DW_NOIDX=1
[ -n "$S" ] && export DW_STRESS="$S"
bash tools/build_linux.sh "$N" 1 > build/cull/${L}.txt 2>&1
grep -E "^done in|VM ops per" build/cull/${L}.txt
