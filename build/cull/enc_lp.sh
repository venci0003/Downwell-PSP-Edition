#!/bin/bash
cd ~/atrac/atracdenc
REPO="/mnt/d/Git Repos/Downwell PSP Port"
rm -f "$REPO"/build/xmb_audio/try_*.at3
build/src/atracdenc -e atrac3_lp4 --container riff -i "$REPO/build/xmb_audio/bgmOverworld_30s.wav" -o "$REPO/build/xmb_audio/try_lp4.at3" 2>&1 | tr '\r' '\n' | grep -v "done" | tail -6
build/src/atracdenc -e atrac3 --bitrate=105 --container riff -i "$REPO/build/xmb_audio/bgmOverworld_30s.wav" -o "$REPO/build/xmb_audio/try_br105.at3" 2>&1 | tr '\r' '\n' | grep -v "done" | tail -6
ls -la "$REPO/build/xmb_audio"
