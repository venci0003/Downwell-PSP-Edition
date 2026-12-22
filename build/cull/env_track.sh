#!/bin/bash
# per-second loudness of the whole title track (to pick the start of the menu music clip)
set -e
cd "$(dirname "$0")/../.."
mkdir -p "$HOME/dwtools" build/xmb_audio
gcc -O2 -I tools -o "$HOME/dwtools/makesnd0" tools/makesnd0.c -lm 2>&1 | grep -E "error" || true
"$HOME/dwtools/makesnd0" build/audio_src/193.ogg build/xmb_audio/full_track.wav 9999 0 0.9
perl -e 'open(F,"<:raw","build/xmb_audio/full_track.wav") or die; local $/; my $d=<F>; my $off=index($d,"data")+8; my $n=int((length($d)-$off)/4); my $w=44100/2; for my $b (0..int($n/$w)-1){ my $s=0; for (my $k=0;$k<$w;$k+=8){ my $v=unpack("s",substr($d,$off+($b*$w+$k)*4,2)); $s+=$v*$v; } printf("%5.1fs %5d %s\n",$b*0.5,sqrt($s/($w/8)),"#" x int(sqrt($s/($w/8))/400)); }' 
