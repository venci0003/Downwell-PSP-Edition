#!/bin/bash
# earn trophy 4 (WOW COMBO) at frame 2000 and 14 at 2010; banner shots; then the TROPHIES page
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot.cfg DW_LINES=100000 DW_ROT=1
rm -f build/shots/f_*.png
DW_ACH="2000:4,2010:14" bash build/cull/run.sh tro1 2100 2003 2012 2030 2060 2085 2>&1 | tail -3
mkdir -p build/trophy_shots && cp build/shots/f_*.png build/trophy_shots/
grep -E "errors=[1-9]|error:|VM error" build/cull/tro1.txt | head -5
