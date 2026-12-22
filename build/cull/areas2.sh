#!/bin/bash
cd "$(dirname "$0")/../.."
N="${1:-5000}"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_NOTROPHY=1
for A in 1 2 3 4 5; do
  DW_NEXTAREA="1400:$A" bash tools/build_linux.sh "$N" 1 > build/cull/areaN$A.txt 2>&1
  echo "== area $A: $(grep -E '^done in' build/cull/areaN$A.txt)"
  grep -E "frame [0-9]+: room" build/cull/areaN$A.txt | tail -1 | sed 's/^\[ops so far [0-9]*\] //' | cut -c1-160
  grep -i -E "unset variable|unknown (function|object)|not implemented" build/cull/areaN$A.txt | sort | uniq -c | sort -rn | head -4
  grep -i -E "DW_BOSS" build/cull/areaN$A.txt | head -3 | cut -c1-200
done
