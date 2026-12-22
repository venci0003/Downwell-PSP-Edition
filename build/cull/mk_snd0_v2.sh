#!/bin/bash
# SND0.AT3 v2: ATRAC3 LP4 (66 kbps joint stereo, the same fmt chunk as a working homebrew SND0) + loop chunk, laid out like at3tool output
set -e
cd "$(dirname "$0")/../.."
mkdir -p "$HOME/dwtools"
gcc -O2 -Wall -o "$HOME/dwtools/at3loop" tools/at3loop.c
cp psp/downwell/xmb/SND0.AT3 build/xmb_audio/SND0_lp2_noloop.AT3
"$HOME/dwtools/at3loop" build/xmb_audio/try_lp4.at3 build/xmb_audio/SND0_lp4_loop.AT3 1323000
"$HOME/dwtools/at3loop" build/xmb_audio/SND0_lp2_noloop.AT3 build/xmb_audio/SND0_lp2_loop.AT3 1323000
