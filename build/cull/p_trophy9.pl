use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $f='psp/engine/trophy.c';
patch($f,'static int kDisp = -1, kUnl = -2,','static int kShowing = -1, kDisp = -1, kUnl = -2,');
patch($f,'    kDisp = vkey("disp4x3");','    kShowing = vkey("m_showingTrophy"); kDisp = vkey("disp4x3");');
patch($f,'    // The banner script lays itself out','    Value *sp = kShowing >= 0 ? vm_find(&t->vars, kShowing) : NULL;
    if (sp && sp->t == T_REAL && sp->u.r < 0) return;      // no banner showing: nothing to draw
    // The banner script lays itself out');
patch('psp/engine/test_linux.c','    { extern unsigned dw_ck_hit(void), dw_ck_miss(void);','    { extern unsigned dw_trophy_count; if (getenv("DW_ACH") || getenv("DW_TROPHYDBG")) printf("trophies unlocked at the end: %u\n", dw_trophy_count); }
    { extern unsigned dw_ck_hit(void), dw_ck_miss(void);');
