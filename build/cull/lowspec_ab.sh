#!/bin/bash
cd "$(dirname "$0")/../.."
FR="2400 3000 3600 4200"
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
rm -rf build/lowab; mkdir -p build/lowab/on build/lowab/off
DW_LOWSPEC=1 bash build/cull/run.sh lowA 4500 $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/lowab/on/; done
echo "--- low spec ON";  grep -E "skipstats|done in|errors" build/cull/lowA.txt | tail -3
DW_LOWSPEC=0 bash build/cull/run.sh lowB 4500 $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/lowab/off/; done
echo "--- low spec OFF"; grep -E "skipstats|done in|errors" build/cull/lowB.txt | tail -3
