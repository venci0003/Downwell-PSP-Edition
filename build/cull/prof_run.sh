#!/bin/bash
cd "$(dirname "$0")/../.."
export PRESSCFG=${PRESSCFG:-build/cull/shoot.cfg} DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
bash build/cull/run.sh ${1:-prof} ${2:-6000} > /dev/null 2>&1
grep -E "ops in draw phase|done in|VM ops per code" build/cull/${1:-prof}.txt
sed -n '/VM ops per code entry/,/place_meeting calls by caller/p' build/cull/${1:-prof}.txt | head -30 | cut -c1-120
