#!/bin/bash
# Load test in the Linux harness: scripted shooting run + DW_STRESS spawns, prints VM ops per code entry (top 25) and per-object texture draws.
# usage: stress.sh <label> <frames> "<object:count:first_frame:period>" [nofast]
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=3000
export DW_PRESS_LOOP="1500,7500"
[ -n "$3" ] && export DW_STRESS="$3"
[ "$4" = "nofast" ] && export DW_NOFAST=1
L="$1"; N="$2"
bash tools/build_linux.sh "$N" 1 > "build/cull/$L.txt" 2>&1
grep -E "^done in|ops in draw|fast paths|BUILD" "build/cull/$L.txt"
awk '/VM ops per code entry/{p=1} p&&/texture draws by object/{exit} p' "build/cull/$L.txt" | head -28
