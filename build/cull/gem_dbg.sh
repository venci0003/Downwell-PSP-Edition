#!/bin/bash
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=40000 DW_PRESS_LOOP="1500,7500"
export DW_STRESS="$1"; [ -n "$4" ] && export $4
cd "$HOME/dwlinux" && ./dwtest "$REPO/pack" ${2:-4200} 1 2>&1 | tail -${3:-15}
echo "exit: $?"
