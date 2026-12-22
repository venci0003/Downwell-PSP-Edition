#!/bin/bash
# Builds tools/audioenc.c and converts build/audio_src (from PackAudio.csx) into pack/audio.bin. Run from the repo root under WSL.
set -e
REPO="$(pwd)"
gcc -O2 -o "$HOME/audioenc" "$REPO/tools/audioenc.c" -lm 2>"$HOME/audioenc.log" || { cat "$HOME/audioenc.log" | head -30; exit 1; }
"$HOME/audioenc" "$REPO/build/audio_src" "$REPO/pack" "${1:-22050}"
