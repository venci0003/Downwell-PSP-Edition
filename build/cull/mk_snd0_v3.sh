#!/bin/bash
# New menu-music clip: the title track opens with ~5 s of silence and a slow swell, which made the XMB music "start slow".
# Cut it from 4.9 s (where the swell begins) to 29.3 s (where it has died away: the track's own loop point is silence -> swell), 24.4 s,
# encode like round 2/3 (atracdenc LP4, at3loop with start delay 2048), put into SM64's container numbers like K.
set -e
cd "$(dirname "$0")/../.."
X=build/xmb_audio; T=build/musictest/snd; AD=~/atrac/atracdenc/build/src/atracdenc; AL="$HOME/dwtools/at3loop"
"$HOME/dwtools/makesnd0" build/audio_src/193.ogg $X/bgm_clip_v3.wav 24.4 0.3 0.9 4.9 0.05
$AD -e atrac3_lp4 --container riff -i $X/bgm_clip_v3.wav -o $X/try_lp4_v3.at3 2>&1 | tr '\r' '\n' | grep -v "done" | tail -1
SAMPLES=$(perl -e 'print int(24.4*44100)')
$AL $X/try_lp4_v3.at3 $T/N_lp4_v3_skip2048.AT3 $SAMPLES 2048
perl build/cull/at3feat.pl $T/N_lp4_v3_skip2048.AT3 2>&1 | head -3
F=${1:-1050}
perl build/cull/mk_music_variants3.pl $T/E_sm64_control.AT3 $T/N_lp4_v3_skip2048.AT3 $T/N_v3_24s_sm64hdr.AT3 $F sm64
ls -l $T/N_v3_24s_sm64hdr.AT3; md5sum $T/N_v3_24s_sm64hdr.AT3
