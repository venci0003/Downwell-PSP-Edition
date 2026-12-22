use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','        for (uint32_t ci = 0; ci < G.ncode; ci++) {
            const CodeEnt *ce = &G.code[ci]; const Ins *p = G.ins + ce->first;
            printf("VU %s\tR"',
'        for (uint32_t oi = 0; oi < G.nobj; oi++) printf("VO %s\t%s\n", str_at(G.obj[oi].name), G.obj[oi].parent >= 0 ? str_at(G.obj[G.obj[oi].parent].name) : "-");
        for (uint32_t ci = 0; ci < G.ncode; ci++) {
            const CodeEnt *ce = &G.code[ci]; const Ins *p = G.ins + ce->first;
            printf("VU %s\tR"');
