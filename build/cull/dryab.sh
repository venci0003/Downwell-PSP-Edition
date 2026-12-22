#!/bin/bash
# A/B check of the dry frames (draw=2: Draw events run, nothing drawn): the same scripted play with every n-th frame drawn and the others dry must give the same game state (state lines incl. the world hash) and the same pictures.
cd "$(dirname "$0")/../.."
FR="${FR:-1500 3000 4500 6000 8000}"; N=${N:-8200}
export DW_NODRYSKIP=1 PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
rm -rf build/dryab; mkdir -p build/dryab/n
bash build/cull/run.sh dryA $N $FR > /dev/null 2>&1
for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/dryab/n/; done
grep -E "ops in draw|done in" build/cull/dryA.txt
grep -E "^\[ops so far [0-9]+\] .*frame [0-9]+: room" build/cull/dryA.txt | sed 's/^\[ops so far [0-9]*\] //' > build/dryab/stateA.txt
echo "state lines in the normal run: $(wc -l < build/dryab/stateA.txt), errors: $(grep -c 'errors=[1-9]' build/dryab/stateA.txt)"
for k in ${KS:-2 3 5}; do
  mkdir -p build/dryab/d$k
  DW_DRY=$k bash build/cull/run.sh dryB $N $FR > /dev/null 2>&1
  for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/dryab/d$k/; done
  grep -E "ops in draw|done in" build/cull/dryB.txt
  grep -E "^\[ops so far [0-9]+\] .*frame [0-9]+: room" build/cull/dryB.txt | sed 's/^\[ops so far [0-9]*\] //' > build/dryab/state$k.txt
  if cmp -s build/dryab/stateA.txt build/dryab/state$k.txt; then echo "DW_DRY=$k: state lines identical ($(wc -l < build/dryab/state$k.txt))"; else echo "DW_DRY=$k: STATE LINES DIFFER"; diff build/dryab/stateA.txt build/dryab/state$k.txt | head -6; fi
  same=0; dif=0; for f in $FR; do n=f_$(printf %04d $f).png; if cmp -s build/dryab/n/$n build/dryab/d$k/$n; then same=$((same+1)); else dif=$((dif+1)); echo "  picture differs: $n"; fi; done
  echo "DW_DRY=$k: pictures identical $same, different $dif"
done
