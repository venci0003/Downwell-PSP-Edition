#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_PRESS_LOOP="1500,7500" DW_DUMPINST="objTrophy:600:603"
bash tools/build_linux.sh 700 0 2>&1 | grep -E "^DUMP" | cut -c1-1400 | head -4
