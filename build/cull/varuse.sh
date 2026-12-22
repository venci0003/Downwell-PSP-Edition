#!/bin/bash
cd "$(dirname "$0")/../.."
DW_LINES=1000000 DW_VARUSE=1 bash tools/build_linux.sh 1 0 2>&1 | grep -E "^VU |^VO |BUILD" > build/cull/varuse.txt
wc -l build/cull/varuse.txt
