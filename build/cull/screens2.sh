#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_NOTROPHY=1 DW_SCALE=2 WSLENV=DW_SCALE:DW_PSPMODE:DW_ROT:DW_PRESS:DW_LINES:DW_NOTROPHY
rm -f build/shots/f_*.png
bash tools/build_linux.sh 1000 1 780 900 > build/cull/scr_title.txt 2>&1
for p in 780 900; do cp build/shots/f_$p.png build/screens/title_$p.png; done
ls build/shots
