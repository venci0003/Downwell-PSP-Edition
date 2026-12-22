#!/bin/bash
# gprof of the engine (null graphics) with a stress spawn: gprof_stress.sh <frames> "<DW_STRESS>" <label>
cd "$(dirname "$0")/../.."
export DW_STRESS="$2"
GPROF_LINES=${GPROF_LINES:-34} bash build/cull/gprof.sh "$1" "$3"
