#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot_to1990.cfg)" DW_LINES=400000 DW_ACH="1500:4" DW_TROPHYMENU=2000 DW_MENUOBJ=RecordMenu DW_DUMPINST="RecordMenu:1999:2003"
bash tools/build_linux.sh 2010 1 2>&1 | grep -E "^DUMP|^TROPHY" | cut -c1-900 | head -8
