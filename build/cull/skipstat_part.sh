#!/bin/bash
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000
bash build/cull/run.sh skipC 1450 > /dev/null 2>&1; grep skipstats build/cull/skipC.txt
