#!/bin/bash
# screenshots for the repo: title, area 1 play, area 3, area 4, boss, trophy banner; output build/screens/
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500" DW_NOTROPHY=1 DW_SCALE=2 WSLENV=DW_SCALE:DW_PSPMODE:DW_ROT:DW_PRESS:DW_LINES:DW_PRESS_LOOP:DW_NOTROPHY:DW_NEXTAREA:DW_SIDE
mkdir -p build/screens
shot() { # name frames pngframes...
  n=$1; N=$2; shift 2; rm -f build/shots/f_*.png
  bash tools/build_linux.sh "$N" 1 "$@" > build/cull/scr_$n.txt 2>&1
  for p in "$@"; do cp build/shots/f_$p.png build/screens/${n}_$p.png 2>/dev/null; done
}
shot title 900 800
shot area1 2400 1900 2200
DW_NEXTAREA="1400:3" shot area3 2600 2200 2500
DW_NEXTAREA="1400:4" shot area4 2600 2200 2500
DW_NEXTAREA="1400:5" DW_SIDE="1700:FINALBOSS" shot boss 2500 2000 2300
ls -la build/screens
