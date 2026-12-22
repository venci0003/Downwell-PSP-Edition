#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_ACH="2000:4" DW_TROPHYDBG=1 DW_TRACE=2030
bash tools/build_linux.sh 2040 1 2>&1 | grep -E "^TROPHY|^\[text\]|sprTroph" | cut -c1-200 | head -12
