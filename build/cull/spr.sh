#!/bin/bash
cd "$(dirname "$0")/../.."
bash tools/build_linux.sh 2 0 > /dev/null 2>&1
cd $HOME/dwlinux && DW_SPRFRAMES=1 DW_SPRINFO="$1" DW_SELFTEST=spr ./dwtest "/mnt/d/Git Repos/Downwell PSP Port/pack" 10 0 2>&1 | grep -vE "^pack:|^selftest|^after" | head -${2:-60}
