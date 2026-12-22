use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $M='psp/downwell/main.c';
patch($M,'static void poll_input(int fr, int orient) {
    SceCtrlData pad; sceCtrlPeekBufferPositive(&pad, 1);
    unsigned b = pad.Buttons, m = 0;',
'static volatile int pace_req = 0;      // SELECT was pressed: the main loop cycles the most game steps per picture (3 -> 2 -> 1 -> 3), see below
static void poll_input(int fr, int orient) {
    SceCtrlData pad; sceCtrlPeekBufferPositive(&pad, 1);
    unsigned b = pad.Buttons, m = 0;
    { static unsigned prev_b = 0; if ((b & PSP_CTRL_SELECT) && !(prev_b & PSP_CTRL_SELECT)) pace_req = 1; prev_b = b; }');
patch($M,'    for (int fr = 1;; fr++) {
        fs = sceKernelGetSystemTimeLow();
        int steps = 1;',
'    const int pace_live = maxsteps > 1;       // SELECT switches the pacing while playing: 3 steps per picture keeps the game at full speed and shows fewer pictures when the console is busy, 1 shows the most pictures and lets the game slow down, 2 is in between
    for (int fr = 1;; fr++) {
        fs = sceKernelGetSystemTimeLow();
        if (pace_req) { pace_req = 0; if (pace_live) { maxsteps = maxsteps == 3 ? 2 : (maxsteps == 2 ? 1 : 3); if (lg) { fprintf(lg, "pacing: SELECT -> at most %d steps per picture (pass %d)\n", maxsteps, fr); fflush(lg); } } }
        int steps = 1;');
patch($M,'steps %u dry %u ops/step %lu  room=%s inst=%d park=%d err=%d\n", fr,','steps %u dry %u ops/step %lu  pace %d  room=%s inst=%d park=%d err=%d\n", fr,');
patch($M,'ops_win / (steps_win ? steps_win : 1), W.room >= 0','ops_win / (steps_win ? steps_win : 1), maxsteps, W.room >= 0');
