#!/bin/bash
# round 2 of the XMB music test: the real PSP played only E (Sony-encoded SM64 file) and not A-D (atracdenc). Sony's file: 3 coded QMF bands, tonal components in 2% of frames; ours: 4 bands, tonal in 50%.
# G = our audio in SM64's exact container numbers, H = no tonal components + no gain control, I = no tonal components, J = no gain control (all LP4 66 kbps, 30 s, start delay 2048, loop)
set -e
cd "$(dirname "$0")/../.."
X=build/xmb_audio; S=build/musictest/snd; AL="$HOME/dwtools/at3loop"; AD=~/atrac/atracdenc/build/src/atracdenc
enc() { $AD -e atrac3_lp4 --container riff "${@:3}" -i $X/bgmOverworld_30s.wav -o $X/$1.at3 2>&1 | tr '\r' '\n' | grep -v "done" | tail -1; $AL $X/$1.at3 $S/$2 1323000 2048; }
enc try_lp4_notonal_nogain H_lp4_notonal_nogain.AT3 --notonal --nogaincontrol
enc try_lp4_notonal I_lp4_notonal.AT3 --notonal
enc try_lp4_nogain J_lp4_nogain.AT3 --nogaincontrol
# G: SM64's file with the data chunk replaced by the first 815 frames of ours (same size, same fmt/fact/smpl bytes as E)
perl -e 'local $/; sub rd { open(F,"<:raw",$_[0]) or die; my $d=<F>; close F; $d }
  my $e = rd("'$S'/E_sm64_control.AT3"); my $a = rd("'$S'/A_lp4_skip2048.AT3");
  my $es = index($e,"data")+8; my $as = index($a,"data")+8; my $n = unpack("V", substr($e,$es-4,4));
  substr($e,$es,$n) = substr($a,$as,$n); open(O,">:raw","'$S'/G_ourdata_in_sm64_container.AT3"); print O $e; close O; print "G: replaced $n data bytes\n";'
for f in H_lp4_notonal_nogain I_lp4_notonal J_lp4_nogain; do perl build/cull/at3feat.pl $S/$f.AT3 2>&1 | head -4; done
ls -la $S
