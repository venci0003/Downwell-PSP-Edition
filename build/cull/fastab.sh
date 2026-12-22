#!/bin/bash
# A/B check of the native fast paths (fast.c): same scripted play with and without them; the per-30-frame state lines and the screenshots must be identical, VM ops must drop.
cd "$(dirname "$0")/../.."
FR="${FR:-1500 1800 2100 2400 3000 3600 4500 6000 8000}"; N=${N:-8200}
rm -rf build/fastab; mkdir -p build/fastab/on build/fastab/off
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
bash build/cull/run.sh fastA $N $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/fastab/on/; done
grep -E "fast paths|ops in draw|done in" build/cull/fastA.txt
DW_NOFAST=1 bash build/cull/run.sh fastB $N $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/fastab/off/; done
grep -E "fast paths|ops in draw|done in" build/cull/fastB.txt
same=0; diff=0
for f in $FR; do n=f_$(printf %04d $f).png; if cmp -s build/fastab/on/$n build/fastab/off/$n; then same=$((same+1)); else diff=$((diff+1)); echo "DIFFERS: $n"; fi; done
echo "screenshots identical: $same, different: $diff"
# state lines: everything except the ops counter at the start of the line
grep -E "^\[ops so far [0-9]+\] .*frame [0-9]+: room" build/cull/fastA.txt | sed 's/^\[ops so far [0-9]*\] //' > build/fastab/stateA.txt
grep -E "^\[ops so far [0-9]+\] .*frame [0-9]+: room" build/cull/fastB.txt | sed 's/^\[ops so far [0-9]*\] //' > build/fastab/stateB.txt
if cmp -s build/fastab/stateA.txt build/fastab/stateB.txt; then echo "state lines identical ($(wc -l < build/fastab/stateA.txt) lines)"; else echo "STATE LINES DIFFER"; diff build/fastab/stateA.txt build/fastab/stateB.txt | head -10; fi
