use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $f='psp/downwell/main.c';
patch($f,'    int maxsteps = 2, forced = 0;      // (default: up to 2 steps per picture; 1 shows the most pictures and lets the game slow down in busy rooms, 3 keeps the game speed with the fewest pictures; SELECT switches 2 -> 1 -> 3 -> 2)',
         '    int maxsteps = 1, forced = 0;      // (default 1: one step per picture, the game slows down in busy rooms; 2 and 3 allow that many steps per picture to hold the game speed in busy rooms, with fewer pictures; SELECT switches 1 -> 2 -> 3 -> 1)');
patch($f,'    // that does not; n steps then take (n - 1) * c_dry + c_full, and n is right when that fits n blanks (with a little spare). Counting the blanks that have really passed (owed) catches up what a long pass
    // (a room change, say) lost, up to LAG steps behind the clock: the game running that far behind is invisible, and it keeps one slow pass from forcing the next one to be long too.',
'    // that does not; n steps then take (n - 1) * c_dry + c_full, and n is right when that fits n blanks (with a little spare). The game has a clock of its own (gclk, in blanks; each step moves it on by one):
    // when the real clock (the blank counter) is ahead of it, the game is behind and catches up what a long pass (a room change, say) lost, up to LAG steps behind the clock: the game running that far behind is
    // invisible, and it keeps one slow pass from forcing the next one to be long too. And the game clock is never allowed to run ahead of the real one: a pass that took less time than its steps are worth waits
    // for the blank (without this, 2 steps in a 24 ms pass made the game run 1.36 times too fast).');
patch($f,'    unsigned pace_v = sceDisplayGetVcount(); int owed = 0;
    const int pace_live = maxsteps > 1;       // SELECT switches the pacing while playing: 3 steps per picture keeps the game at full speed and shows fewer pictures when the console is busy, 1 shows the most pictures and lets the game slow down, 2 is in between',
'    unsigned gclk = sceDisplayGetVcount();
    const int pace_live = lowspec && !(npress > 0 && !forced);       // SELECT switches the pacing while playing: 3 steps per picture keeps the game at full speed and shows fewer pictures when the console is busy, 1 shows the most pictures and lets the game slow down, 2 is in between');
patch($f,'maxsteps = maxsteps == 3 ? 2 : (maxsteps == 2 ? 1 : 3); gfx_osd_dots','maxsteps = maxsteps % 3 + 1; gclk = sceDisplayGetVcount(); gfx_osd_dots');
patch($f,'            unsigned v = sceDisplayGetVcount();
            owed += (int)(v - pace_v); pace_v = v;
            owed -= (int)((sleep_pass_us + 8333) / 16667);       // the game\'s own hit-stop freezes are no time it has to catch up on
            if (owed < 0) owed = 0;
            while (steps < maxsteps && (unsigned)(steps - 1) * c_dry + c_full + 1500 > (unsigned)steps * 16667) steps++;
            if (owed - LAG > steps) steps = owed - LAG;
            if (steps > maxsteps) steps = maxsteps;
            owed -= steps; if (owed > LAG) owed = LAG; if (owed < 0) owed = 0;
        }',
'            int lag = (int)(sceDisplayGetVcount() - gclk);       // blanks the game clock is behind the real one
            while (steps < maxsteps && (unsigned)(steps - 1) * c_dry + c_full + 1500 > (unsigned)steps * 16667) steps++;
            if (lag - LAG > steps) steps = lag - LAG;
            if (steps > maxsteps) steps = maxsteps;
            if (lag - steps > LAG) gclk += (unsigned)(lag - steps - LAG);       // still more than LAG behind after these steps: forgive the rest
        }');
patch($f,'        if (dw_quit) { if (lg) { fprintf(lg, "game_end() at frame %d: leaving\n", fr);',
'        if (maxsteps > 1 && !dw_quit) {
            gclk += (unsigned)steps + (sleep_pass_us + 8333) / 16667;       // (the game\'s own hit-stop freezes are game time that has already passed)
            for (int w = 0; w < 8 && (int)(sceDisplayGetVcount() - gclk) < 0; w++) sceDisplayWaitVblankStart();       // never ahead of the real clock
        }
        if (dw_quit) { if (lg) { fprintf(lg, "game_end() at frame %d: leaving\n", fr);');
