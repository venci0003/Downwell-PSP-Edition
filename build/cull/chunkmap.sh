#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_PRESS_LOOP="1500,7500" DW_CHUNK="${CH:-1600}"
bash tools/build_linux.sh $((${CH:-1600}+40)) 0 2>&1 | grep -E "DW_CHUNK|^  [.#o]{41}$|BUILD"
