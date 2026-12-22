use strict;
local $/; open(my $h,'<:raw','tools/makesnd0.c') or die; my $s=<$h>; close $h;
my $n = ($s =~ s/\\n    double fadeIn/\n    double fadeIn/); die "1" unless $n==1;
$n = ($s =~ s/\\n    pcm \+= /\n    pcm += /); die "2" unless $n==1;
$n = ($s =~ s/frames -= skip;\\n    int want/frames -= skip;\n    int want/); die "3" unless $n==1;
open($h,'>:raw','tools/makesnd0.c') or die; print $h $s; close $h;
