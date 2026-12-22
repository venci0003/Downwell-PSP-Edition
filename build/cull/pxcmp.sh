#!/bin/bash
# pixel check of the draw-path changes: the same run built with all the DW_OLD_* guards (old code) and without (new code) must give identical screenshots
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
FR="${FR:-1500 1800 2100 2400 3000 3600 4500 6000}"; N=${N:-6100}
rm -rf build/pxcmp; mkdir -p build/pxcmp/new build/pxcmp/old
export DW_CFLAGS=""; bash build/cull/run.sh pxnew $N $FR > /dev/null 2>&1; for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/pxcmp/new/; done
export DW_CFLAGS="-DDW_OLD_PLACE -DDW_OLD_SPRITE_ITEM -DDW_OLD_LUT -DDW_OLD_TEXT -DDW_OLD_SORT"; bash build/cull/run.sh pxold $N $FR > /dev/null 2>&1; for f in $FR; do cp build/shots/f_$(printf %04d $f).png build/pxcmp/old/; done
same=0; diff=0
for f in $FR; do n=f_$(printf %04d $f).png; if cmp -s build/pxcmp/new/$n build/pxcmp/old/$n; then same=$((same+1)); else diff=$((diff+1)); echo "DIFFERS: $n"; fi; done
echo "screenshots identical: $same, different: $diff"
grep -E "done in" build/cull/pxnew.txt build/cull/pxold.txt
