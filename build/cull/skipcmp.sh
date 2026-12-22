#!/bin/bash
# A/B check of the empty-surface skipping: same scripted play, skipping on (with DW_CHKSKIP) vs off; screenshots must be byte-identical.
cd "$(dirname "$0")/../.."
FR="1500 1800 2100 2400 3000 3600 4500 6000 8000"
rm -rf build/skipcmp; mkdir -p build/skipcmp/skip build/skipcmp/noskip
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000
DW_CHKSKIP=1 bash build/cull/run.sh skipA 8200 $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/skipcmp/skip/; done
grep -E "skipstats|done in" build/cull/skipA.txt
DW_NOSKIP=1 bash build/cull/run.sh skipB 8200 $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/skipcmp/noskip/; done
grep -E "skipstats|done in" build/cull/skipB.txt
same=0; diff=0
for f in $FR; do n=f_$(printf %04d $f).png; if cmp -s build/skipcmp/skip/$n build/skipcmp/noskip/$n; then same=$((same+1)); else diff=$((diff+1)); echo "DIFFERS: $n"; fi; done
echo "screenshots identical: $same, different: $diff"
