#!/bin/bash
# builds the SND0 variants for the XMB music test (build/musictest/snd/*.AT3)
set -e
cd "$(dirname "$0")/../.."
R="$(pwd)"; X=build/xmb_audio; S=build/musictest/snd
mkdir -p "$HOME/dwtools" "$S"
gcc -O2 -Wall -o "$HOME/dwtools/at3loop" tools/at3loop.c
perl build/cull/cutwav.pl $X/bgmOverworld_30s.wav $X/bgm_15s.wav 15 1.5
~/atrac/atracdenc/build/src/atracdenc -e atrac3_lp4 --container riff -i $X/bgm_15s.wav -o $X/try_lp4_15s.at3 2>&1 | tr '\r' '\n' | grep -v "done" | tail -3
AL="$HOME/dwtools/at3loop"
$AL $X/try_lp4.at3 $S/A_lp4_skip2048.AT3 1323000 2048
$AL $X/SND0_lp2_noloop.AT3 $S/B_lp2_skip2048.AT3 1323000 2048
cp psp/downwell/xmb/SND0.AT3 $S/C_current.AT3
$AL $X/try_lp4_15s.at3 $S/D_lp4_15s_skip2048.AT3 661500 2048
ls -la $S
