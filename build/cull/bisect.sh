#!/bin/bash
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
for flag in NONE DW_OLD_PLACE DW_OLD_SPRITE_ITEM DW_OLD_LUT DW_OLD_TEXT DW_OLD_SORT ALL; do
  if [ "$flag" = NONE ]; then export DW_CFLAGS=""; elif [ "$flag" = ALL ]; then export DW_CFLAGS="-DDW_OLD_PLACE -DDW_OLD_SPRITE_ITEM -DDW_OLD_LUT -DDW_OLD_TEXT -DDW_OLD_SORT"; else export DW_CFLAGS="-D$flag"; fi
  bash build/cull/run.sh bis_$flag ${N:-3000} ${N:-3000} > /dev/null 2>&1
  echo "$flag: $(grep -E 'done in' build/cull/bis_$flag.txt)"
done
