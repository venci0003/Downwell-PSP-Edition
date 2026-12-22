#!/bin/bash
cd "$(dirname "$0")/../.."
mkdir -p build/dsshots
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1 DW_STRESS="objCurrency:8:1400:100"
DW_NODRYSKIP=1 bash build/cull/run.sh dsA 4600 1500 3000 4500 >/dev/null 2>&1
for f in 1500 3000 4500; do cp build/shots/f_$f.png build/dsshots/A_$f.png; done
DW_DRY=3 bash build/cull/run.sh dsB 4600 1500 3000 4500 >/dev/null 2>&1
for f in 1500 3000 4500; do cp build/shots/f_$f.png build/dsshots/B_$f.png; done
for f in 1500 3000 4500; do cmp -s build/dsshots/A_$f.png build/dsshots/B_$f.png && echo "$f identical" || echo "$f differs"; done
