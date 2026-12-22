#!/bin/bash
# renders sounds with the old and the new mixer and compares the PCM. usage: audio_ab.sh
cd "$(dirname "$0")/../.."
REPO="$(pwd)"; OUT="$HOME/dwaudio"; rm -rf "$OUT"; mkdir -p "$OUT/old" "$OUT/new"
for v in old new; do
  cp psp/engine/*.c psp/engine/*.h "$OUT/$v/"
  [ "$v" = old ] && cp build/cull/audio_old.c "$OUT/$v/audio.c"
  ( cd "$OUT/$v" && gcc -O2 -std=gnu99 -Wno-unused-function -o dwtest pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c selftest.c gfx_null.c pngw.c test_linux.c -lm 2>build.log || { head build.log; exit 1; } )
done
n=0; bad=0
for spec in "0,2,1,0" "1,2,1,0" "3,2,1.0,0" "5,3,0.8,0" "8,3,1.3,0" "12,2,1,1" "20,4,1,1" "30,2,1.5,0" "40,3,0.6,1" "60,3,1,1" "90,3,1,0" "120,2,1,0"; do
  for v in old new; do DW_AUDIO_SELFTEST="$spec" DW_AUDIO_OUT="$OUT/$v/o.wav" "$OUT/$v/dwtest" "$REPO/pack" 1 0 > /dev/null 2>&1; done
  r=$(perl -e 'open(A,"<:raw","'$OUT'/old/o.wav");open(B,"<:raw","'$OUT'/new/o.wav");local $/;$a=<A>;$b=<B>;if(length($a)!=length($b)){print "LEN ",length($a)," ",length($b);exit} @x=unpack("s*",substr($a,44));@y=unpack("s*",substr($b,44));$m=0;$d=0;$nz=0;for $i(0..$#x){$e=abs($x[$i]-$y[$i]);$m=$e if $e>$m;$d++ if $e;$nz++ if $x[$i]} print "max diff $m, differing samples $d of ",scalar(@x)," (non-silent $nz)"')
  echo "snd $spec: $r"
done
