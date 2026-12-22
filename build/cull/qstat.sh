#!/bin/bash
# collision query statistics of a stress run: qstat.sh <label> <frames> "<DW_STRESS spec>"
cd "$(dirname "$0")/../.."
bash build/cull/stress.sh "$1" "$2" "$3" > /dev/null 2>&1
grep -E "^done in|ops in draw" "build/cull/$1.txt"
awk '/collision queries by asked type/{p=1} p&&/^----/&&!/collision queries/{exit} p' "build/cull/$1.txt"
awk '/place_meeting calls by caller/{p=1} p' "build/cull/$1.txt" | head -12
