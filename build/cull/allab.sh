#!/bin/bash
# A/B of everything native (fast paths, native scripts, collision index): all on (index checked against the scan) vs all off. State lines incl. the world hash must be identical.
# usage: allab.sh <frames> "<DW_STRESS spec>" [label]
cd "$(dirname "$0")/../.."
N="${1:-3000}"; S="$2"; L="${3:-allab}"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500"
[ -n "$S" ] && export DW_STRESS="$S"
DW_IDXCHECK=1 bash tools/build_linux.sh "$N" 1 > build/cull/${L}_on.txt 2>&1
DW_NOFAST=1 DW_NOIDX=1 bash tools/build_linux.sh "$N" 1 > build/cull/${L}_off.txt 2>&1
for v in on off; do grep -E "^done in|native scrCheck|collision index|fast paths|ops in draw|gem step branches" build/cull/${L}_$v.txt | sed "s/^/[$v] /"; done
for v in on off; do grep -E "^\[ops so far [0-9]+\] .*frame [0-9]+: room" build/cull/${L}_$v.txt | sed 's/^\[ops so far [0-9]*\] //' > build/cull/${L}_$v.state; done
if cmp -s build/cull/${L}_on.state build/cull/${L}_off.state; then echo "STATE IDENTICAL: $(wc -l < build/cull/${L}_on.state) lines (frames 30..$N, incl. world hash)"; else echo "STATE LINES DIFFER"; diff build/cull/${L}_on.state build/cull/${L}_off.state | head -6; fi
grep -c "MISMATCH" build/cull/${L}_on.txt | sed 's/^/index mismatches reported: /'
