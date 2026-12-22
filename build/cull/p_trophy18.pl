use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','    { extern unsigned dw_trophy_count; if (getenv("DW_ACH")','    if (getenv("DW_PRINTGLOBAL")) for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), getenv("DW_PRINTGLOBAL"))) { Value *gp = vm_find(&W.globals, G.vars[gi].name); printf("global %s = %.0f\n", getenv("DW_PRINTGLOBAL"), gp && gp->t == T_REAL ? (double)gp->u.r : -1.0); }
    { extern unsigned dw_trophy_count; if (getenv("DW_ACH")');
