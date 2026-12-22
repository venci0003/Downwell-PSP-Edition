#!/bin/bash
# A/B of the dry-frame skipping: the same scripted play with DW_DRY=3 (two of three frames dry) with the skipping off and on. The state lines (incl. the world hash) must be identical once the variables the skipped code
# writes (its private animation state) are left out of the hash. usage: dryskip_ab.sh <frames> "<DW_STRESS>" "<skip list: ev:..,fn:..>" [label]
cd "$(dirname "$0")/../.."
N="${1:-3000}"; S="$2"; SK="$3"; L="${4:-dsab}"
HS="$(perl build/cull/dryskip_names.pl $(echo "$SK" | tr ',' ' '))"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_DRY=3 DW_HASHSKIP="$HS"
[ -n "$S" ] && export DW_STRESS="$S"
DW_NODRYSKIP=1 bash tools/build_linux.sh "$N" 1 > build/cull/${L}_off.txt 2>&1
DW_DRYSKIP="$SK" bash tools/build_linux.sh "$N" 1 > build/cull/${L}_on.txt 2>&1
for v in off on; do grep -E "^done in|ops in draw" build/cull/${L}_$v.txt | sed "s/^/[$v] /"; done
for v in on off; do grep -E "^\[ops so far [0-9]+\] .*frame [0-9]+: room" build/cull/${L}_$v.txt | sed 's/^\[ops so far [0-9]*\] //' > build/cull/${L}_$v.state; done
if cmp -s build/cull/${L}_on.state build/cull/${L}_off.state; then echo "STATE IDENTICAL: $(wc -l < build/cull/${L}_on.state) lines (hash without: $(echo $HS | cut -c1-120)...)"; else echo "STATE LINES DIFFER"; diff build/cull/${L}_on.state build/cull/${L}_off.state | head -6; fi
