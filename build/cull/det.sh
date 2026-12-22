#!/bin/bash
# determinism check: the same scripted run twice must give the same VM op count
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1
for k in 1 2; do bash build/cull/run.sh det$k ${N:-3000} ${N:-3000} > /dev/null 2>&1; grep -E "done in|fast paths" build/cull/det$k.txt; done
