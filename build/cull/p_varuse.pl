use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','    int dryN = getenv("DW_DRY") ? atoi(getenv("DW_DRY")) : 0;',
'    if (getenv("DW_VARUSE")) {      // static dump: per code entry the variables it reads (R) and writes (W) as name@scope, and the functions it calls (C)
        for (uint32_t ci = 0; ci < G.ncode; ci++) {
            const CodeEnt *ce = &G.code[ci]; const Ins *p = G.ins + ce->first;
            printf("VU %s\tR", str_at(ce->name));
            for (int k = 0; k < ce->count; k++) if (p[k].op >= 0xC0 && p[k].op <= 0xC3 && p[k].t1 == 5 && p[k].a >= 0) printf(" %s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
            printf("\tW");
            for (int k = 0; k < ce->count; k++) if (p[k].op == 0x45 && p[k].a >= 0) printf(" %s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
            printf("\tC");
            for (int k = 0; k < ce->count; k++) if (p[k].op == 0xD9 && p[k].a >= 0 && (uint32_t)p[k].a < G.nfunc) printf(" %s", str_at(G.funcName[p[k].a]));
            printf("\n");
        }
        return 0;
    }
    int dryN = getenv("DW_DRY") ? atoi(getenv("DW_DRY")) : 0;');
