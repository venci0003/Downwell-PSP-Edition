use strict;
# game speed per log window in rmMain: steps per 1/60 s of wall time (1.00 = real time)
my ($n,$sum,$max)=(0,0,0);
while (<>) { if (/^frame (\d+)\s+total (\d+) ms\s+last60 (\d+) ms.*steps (\d+) dry (\d+) ops\/step (\d+)\s+pace (\d) +room=(\w+)/) { next unless $8 eq "rmMain"; my $spd=$4/($3/16.667); printf("%5d pace %d steps %3d dry %3d win %4d ms  pictures/s %4.1f  speed %.2f\n",$1,$7,$4,$5,$3,($4-$5)*1000/$3,$spd); $n++; $sum+=$spd; $max=$spd if $spd>$max; } }
printf("windows %d, mean speed %.2f, max %.2f\n",$n,$n?$sum/$n:0,$max);
