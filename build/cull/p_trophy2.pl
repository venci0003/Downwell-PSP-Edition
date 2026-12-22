use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/world.c','    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) run_event(W.inst[k], 7, 4, NULL);   // Room Start
}','    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) run_event(W.inst[k], 7, 4, NULL);   // Room Start
    if (dw_trophy_on) dw_trophy_room_start();      // trophy.c: saved trophies loaded the first time, the objTrophy instance kept alive
}');
patch('psp/engine/test_linux.c','    if (getenv("DW_NOFAST") && *getenv("DW_NOFAST") == \'1\') dw_fast_off = 1;','    { extern int dw_trophy_on; if (getenv("DW_NOTROPHY") && *getenv("DW_NOTROPHY") == \'1\') dw_trophy_on = 0; }      // trophy.c off
    if (getenv("DW_NOFAST") && *getenv("DW_NOFAST") == \'1\') dw_fast_off = 1;');
patch('psp/engine/test_linux.c','    for (int f = 0; f < frames && !vm_budget_hit; f++) {
        if (chunkFrame > 0','    // DW_ACH="frame:trophy,frame:trophy": earn that achievement at that frame (as steamAchGet does); DW_TROPHYMENU=frame: open the TROPHIES page then (instance_create TrophyMenu)
    int achF[16], achI[16], nach = 0, tmFrame = getenv("DW_TROPHYMENU") ? atoi(getenv("DW_TROPHYMENU")) : 0;
    if (getenv("DW_ACH")) { char *sx = strdup(getenv("DW_ACH")); for (char *tk = strtok(sx, ","); tk && nach < 16; tk = strtok(NULL, ",")) if (sscanf(tk, "%d:%d", &achF[nach], &achI[nach]) == 2) nach++; }
    for (int f = 0; f < frames && !vm_budget_hit; f++) {
        { extern void dw_trophy_unlock(int); for (int k = 0; k < nach; k++) if (achF[k] == f + 1) dw_trophy_unlock(achI[k]);
          if (tmFrame && tmFrame == f + 1) { int tm = find_obj("TrophyMenu"); if (tm >= 0) inst_create(tm, 0, 0, 0, 0); } }
        if (chunkFrame > 0');
