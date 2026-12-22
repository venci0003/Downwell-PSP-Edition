#!/bin/bash
# the Records page (with its new TROPHIES entry) and the TROPHIES page, with two trophies earned
cd "$(dirname "$0")/../.."
export PRESSCFG=build/cull/shoot_to1990.cfg DW_LINES=100000 DW_ROT=1
rm -f build/shots/f_*.png
DW_ACH="1500:4,1500:1,1500:14" DW_TROPHYMENU=2000 DW_MENUOBJ=RecordMenu bash build/cull/run.sh tro2 2020 2010 2>&1 | tail -2
cp build/shots/f_2010.png build/trophy_shots/menu_record.png
DW_ACH="1500:4,1500:1,1500:14" DW_TROPHYMENU=2000 DW_MENUOBJ=TrophyMenu bash build/cull/run.sh tro3 2040 2010 2030 2>&1 | tail -2
cp build/shots/f_2010.png build/trophy_shots/menu_trophy_a.png; cp build/shots/f_2030.png build/trophy_shots/menu_trophy_b.png
grep -E "errors=[1-9]|VM error" build/cull/tro2.txt build/cull/tro3.txt | head
