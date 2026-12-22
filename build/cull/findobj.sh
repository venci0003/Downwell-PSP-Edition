#!/bin/bash
cd "$(dirname "$0")/../.."
bash tools/build_linux.sh 2 0 >/dev/null 2>&1
DW_SPRINFO="inroom:$1" $HOME/dwlinux/dwtest pack 1 0 2>&1 | grep "^ROOMINST" | head -20
