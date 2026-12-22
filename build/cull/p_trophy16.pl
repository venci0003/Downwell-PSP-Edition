use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','    for (int f = 0; f < frames && !vm_budget_hit; f++) {
        { extern void dw_trophy_unlock(int);','    // DW_SETGLOBAL="name=value@frame": set a number global at that frame (e.g. currency=2990@1900 so that the next gems earn the 3000-gem achievement through the game\'s own script)
    char sgName[48] = ""; double sgVal = 0; int sgFrame = 0;
    if (getenv("DW_SETGLOBAL")) { char *e = getenv("DW_SETGLOBAL"); char *eq = strchr(e, \'=\'); if (eq && (size_t)(eq - e) < sizeof sgName) { memcpy(sgName, e, (size_t)(eq - e)); sgName[eq - e] = 0; sscanf(eq + 1, "%lf@%d", &sgVal, &sgFrame); } }
    for (int f = 0; f < frames && !vm_budget_hit; f++) {
        if (sgFrame && sgFrame == f + 1) for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), sgName)) { Value *gp = vm_slot(&W.globals, G.vars[gi].name); v_free(*gp); *gp = v_real((real)sgVal); }
        { extern void dw_trophy_unlock(int);');
