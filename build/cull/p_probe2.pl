use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $E='psp/engine/';
patch($E.'test_linux.c','    int dryN = getenv("DW_DRY") ? atoi(getenv("DW_DRY")) : 0;',
'    if (getenv("DW_DRAWPROBE")) { dw_probe_runs = (uint32_t *)calloc(G.ncode, 4); dw_probe_hardn = (uint32_t *)calloc(G.ncode, 4); dw_probe_softn = (uint32_t *)calloc(G.ncode, 4); dw_probe_hard = probe_hard; dw_probe_soft = probe_soft; }
    int dryN = getenv("DW_DRY") ? atoi(getenv("DW_DRY")) : 0;');
patch($E.'test_linux.c','    fast_report();
    { extern unsigned dw_ck_hit',
'    if (dw_probe_runs) { printf("DRAWPROBE runs hard soft code\n"); for (uint32_t ci = 0; ci < G.ncode; ci++) if (dw_probe_runs[ci]) printf("DRAWPROBE %u %u %u %s\n", dw_probe_runs[ci], dw_probe_hardn[ci], dw_probe_softn[ci], str_at(G.code[ci].name)); }
    fast_report();
    { extern unsigned dw_ck_hit');
