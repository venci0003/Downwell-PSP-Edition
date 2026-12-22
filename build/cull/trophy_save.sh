#!/bin/bash
# earn two trophies; save.ini gets the flag; a second run in the same folder, earning nothing, must start with those two (no banner for them)
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000
bash tools/build_linux.sh 3 0 >/dev/null 2>&1
cd "$HOME/dwlinux"; rm -f save.ini
echo "--- run 1: earn 4 and 14 at frame 1500"
DW_ACH="1500:4,1500:14" ./dwtest "$REPO/pack" 2400 0 2>&1 | grep -E "trophies unlocked"
grep -a -A2 "\[trophy\]" save.ini | tr -d '\r'
echo "--- run 2: nothing earned"
DW_TROPHYDBG=1 DW_DUMPINST="objTrophy:1500:1500" ./dwtest "$REPO/pack" 2400 0 2>&1 | grep -E "^TROPHY|trophies unlocked|^DUMP" | cut -c1-300
echo "--- run 3: earn 4 again (already earned: no banner) and 6 (new: banner)"
DW_ACH="1500:4,1500:6" DW_TROPHYDBG=1 DW_DUMPINST="objTrophy:1501:1501" ./dwtest "$REPO/pack" 2400 0 2>&1 | grep -E "^TROPHY|trophies unlocked|^DUMP" | cut -c1-300
grep -a -A2 "\[trophy\]" save.ini | tr -d '\r'
