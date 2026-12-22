#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000
printf '[trophy]\r\ntrophyFlag="16400"\r\n' > "$HOME/dwlinux/save.ini"
cat -A "$HOME/dwlinux/save.ini"
DW_TROPHYDBG=1 bash tools/build_linux.sh 60 0 2>&1 | grep -E "^TROPHY|trophies unlocked"
cat -A "$HOME/dwlinux/save.ini" | head -5
sed -n 1,14p tools/build_linux.sh | cut -c1-200
