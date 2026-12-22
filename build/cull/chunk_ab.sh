#!/bin/bash
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_PSPMODE=1 DW_CHUNK=1600
for lo in 1 0; do DW_LOWSPEC=$lo bash build/cull/run.sh chunk$lo 1700 > /dev/null 2>&1; echo "--- lowSpec=$lo"; grep -E "DW_CHUNK|errors=[1-9]" build/cull/chunk$lo.txt | head -4; done
