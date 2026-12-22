#!/bin/bash
# usage: dump_ab.sh <frames> "<stress>" "<skip list>" <object> <first> <last>   -> prints the variables that differ between the run without and with the skipping
cd "$(dirname "$0")/../.."
N="$1"; S="$2"; SK="$3"; OBJ="$4"; F0="$5"; F1="$6"
export DW_PSPMODE=1 DW_ROT=1 DW_PRESS="$(cat build/cull/shoot.cfg)" DW_LINES=400000 DW_PRESS_LOOP="1500,7500" DW_DRY=3 DW_DUMPINST="$OBJ:$F0:$F1"
[ -n "$S" ] && export DW_STRESS="$S"
DW_NODRYSKIP=1 bash tools/build_linux.sh "$N" 1 2>&1 | grep "^DUMP" > build/cull/dump_off.txt
DW_DRYSKIP="$SK" bash tools/build_linux.sh "$N" 1 2>&1 | grep "^DUMP" > build/cull/dump_on.txt
perl -e 'open(A,"<","build/cull/dump_off.txt");open(B,"<","build/cull/dump_on.txt");while($a=<A>){$b=<B>;chomp $a;chomp $b;my %x=map{/^(\S+?)=(.*)$/?($1=>$2):()}split " ",$a;my %y=map{/^(\S+?)=(.*)$/?($1=>$2):()}split " ",$b;my @d=grep{$x{$_} ne $y{$_}}sort keys %x;print "frame ",(split " ",$a)[1],": ",join(" ",map{"$_ $x{$_}->$y{$_}"}@d),"\n" if @d;}' | head -${DL:-12}
