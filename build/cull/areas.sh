#!/bin/bash
# usage: areas.sh <frames> : run each area (forced via DW_GLOBALS) with the looped shoot script, report errors, rooms and notable stubs
cd "$(dirname "$0")/../.."
N="${1:-3500}"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_NOTROPHY=1
for A in 1 2 3 4 5; do
  DW_GLOBALS="area=$A,level=1" bash tools/build_linux.sh "$N" 1 > build/cull/area$A.txt 2>&1
  echo "== area $A: $(grep -E '^done in' build/cull/area$A.txt)"
  grep -E "frame [0-9]+: room" build/cull/area$A.txt | tail -1 | sed 's/^\[ops so far [0-9]*\] //' | cut -c1-200
  grep -i -E "VM error|unset variable|unknown|not implemented" build/cull/area$A.txt | sort | uniq -c | sort -rn | head -5
done
