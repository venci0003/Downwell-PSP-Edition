#!/bin/bash
# logs every gem-bar hook invocation (frame, number of streak steps, loop variant) from the scripted shoot run
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1 DW_PSPMODE=1 DW_GEMLOG=1
bash build/cull/run.sh gemlogrun ${N:-8200} > /dev/null 2>&1
grep "^\[gembar\]" build/cull/gemlogrun.txt > build/cull/gemlog.txt
wc -l build/cull/gemlog.txt
