#!/bin/bash
# collision index A/B: same stress run with the index on (checked against the scan), on, and off; the world-state hash lines must be identical.
# usage: idxab.sh <frames> "<DW_STRESS spec>"
cd "$(dirname "$0")/../.."
N="${1:-3000}"; S="$2"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=4000 DW_PRESS_LOOP="1500,7500"
[ -n "$S" ] && export DW_STRESS="$S"
run() { bash tools/build_linux.sh "$N" 1 2>&1; }
echo "=== index on + check"; DW_IDXCHECK=1 run > build/cull/idxA.txt; grep -E "^done in|collision index|MISMATCH|BUILD" build/cull/idxA.txt | head
echo "=== index on";        run > build/cull/idxB.txt; grep -E "^done in|collision index" build/cull/idxB.txt
echo "=== index off";       DW_NOIDX=1 run > build/cull/idxC.txt; grep -E "^done in|collision index" build/cull/idxC.txt
for f in A B C; do grep -E "^\[ops so far" build/cull/idx$f.txt > build/cull/idx$f.state; done
cmp build/cull/idxA.state build/cull/idxC.state && echo "check run == scan-only run: $(wc -l < build/cull/idxC.state) state lines identical"
cmp build/cull/idxB.state build/cull/idxC.state && echo "index run == scan-only run: identical"
