#!/bin/bash
# splash timeline check: run.sh-like, with the controls splash hidden (DW_CTLHIDE=1) or not (0); prints room changes
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_LINES=${DW_LINES:-80} DW_PRESS=""
if [ "$1" = "hide" ]; then export DW_CTLHIDE=1; fi
shift
bash tools/build_linux.sh "$1" 1 "${@:2}"
