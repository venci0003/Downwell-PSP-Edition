#!/bin/bash
cd "$(dirname "$0")/../.."
export DW_STRESS="bulletRanged:6:1600:25/bulletCasing:4:1600:25/bulletStandard:6:1700:30/objCurrency:10:2000:150/enmFrog:4:2000:200/TorchFire:5:1800:400/Chain:5:1800:400/spikeTrap:5:1800:400"
export DW_IDXCHECK=1
bash build/cull/asan_run.sh 4500
grep -E "collision index|native scrCheck|MISMATCH|errors=[1-9]" build/cull/asan.txt | head
