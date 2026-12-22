use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/trophy.c','    if (argc >= 1) dw_trophy_unlock((int)v_num(a[0]));','    static int dbg = -1; if (dbg < 0) dbg = getenv("DW_TROPHYDBG") != NULL;
    if (dbg && argc >= 1) printf("TROPHY steamAchGet(%d) called by the game at frame %d\n", (int)v_num(a[0]), W.frame);
    if (argc >= 1) dw_trophy_unlock((int)v_num(a[0]));');
