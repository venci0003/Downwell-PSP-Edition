#!/bin/bash
cd "$(dirname "$0")/../.."
echo "== allab torch/chain/spike/gem"; bash build/cull/allab.sh 3500 "Chain:6:1800:0/spikeTrap:6:1800:0/TorchFire:4:1800:0/objCurrency:6:2200:120" fin1 2>&1 | grep -E "STATE|mismatch|done in" 
echo "== dryab (dry frames == normal frames, dry-skip off)"; KS="3" bash build/cull/dryab.sh 2>&1 | tail -6
echo "== ASan stress with dry skip"; DW_DRY=3 bash build/cull/asan_idx.sh 2>&1 | tail -6
