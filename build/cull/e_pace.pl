undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
sub sub1 { my ($s, $old, $new, $tag) = @_; my $n = () = $$s =~ /\Q$old\E/g; die "$tag: $n matches" unless $n == 1; $$s =~ s/\Q$old\E/$new/; }
edit("psp/downwell/main.c", sub { my $s = shift;
  # sleep accounting per pass
  sub1($s, "static unsigned sleep_us;       // time spent in the game's own hit-stop delays, so the frame timings can exclude it\nstatic void psp_sleep(int ms) { sceKernelDelayThread((SceUInt)ms * 1000); sleep_us += (unsigned)ms * 1000; }",
           "static unsigned sleep_us, sleep_pass_us;       // time spent in the game's own hit-stop delays (sleep_us: per log window, so the frame timings can exclude it; sleep_pass_us: per pass of the main loop, for the pacing)\nstatic void psp_sleep(int ms) { sceKernelDelayThread((SceUInt)ms * 1000); sleep_us += (unsigned)ms * 1000; sleep_pass_us += (unsigned)ms * 1000; }", "sleep");
  # input polling as a function
  sub1($s, "static void fail(const char *msg) {", <<'C', "poll");
static int psch[300][3], npress;      // press.cfg: "frame:button:len,..." scripted input for automated runs
// Reads the pad (and the script) and hands the game its input for one step.
static void poll_input(int fr, int orient) {
    SceCtrlData pad; sceCtrlPeekBufferPositive(&pad, 1);
    unsigned b = pad.Buttons, m = 0;
    float lx = (pad.Lx - 128) / 127.0f, ly = (pad.Ly - 128) / 127.0f;
    if (lx > -0.2f && lx < 0.2f) lx = 0; if (ly > -0.2f && ly < 0.2f) ly = 0;
    float ah = lx, av = ly;
    if (!orient) {
        // Normal hold: D-pad and the analog nub move/navigate, Cross jumps, shoots and confirms,
        // Circle goes back in menus (gp_face2) and Start pauses (gp_start). Nothing else is mapped.
        if (b & PSP_CTRL_CROSS) m |= 1u << 0;
        if (b & PSP_CTRL_CIRCLE) m |= 1u << 1;
        if (b & PSP_CTRL_START) m |= 1u << 9;
        if (b & PSP_CTRL_UP) m |= 1u << 12; if (b & PSP_CTRL_DOWN) m |= 1u << 13; if (b & PSP_CTRL_LEFT) m |= 1u << 14; if (b & PSP_CTRL_RIGHT) m |= 1u << 15;
    } else {
        // Sideways hold (console turned counter-clockwise, left side down): the nub moves and navigates menus, the D-pad is the action button
        // (any direction = jump / shoot / confirm, so a thumb can rest anywhere on it), L opens the pause menu. The nub is turned with the screen:
        // the player's right is the console's down, the player's up is the console's right.
        if (b & (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_CROSS | PSP_CTRL_SQUARE | PSP_CTRL_TRIANGLE)) m |= 1u << 0;
        if (b & PSP_CTRL_CIRCLE) m |= 1u << 1;             // back (menus)
        if (b & (PSP_CTRL_LTRIGGER | PSP_CTRL_START)) m |= 1u << 9;
        ah = ly; av = -lx;
    }
    for (int k = 0; k < npress; k++) if (fr >= psch[k][0] && fr < psch[k][0] + psch[k][2]) m |= 1u << (psch[k][1] - 32769);
    input_set(m, ah, av, 0, 0);
}
static void fail(const char *msg) {
C
  # lowspec variable
  sub1($s, "{ int low = 1; FILE *lf = fopen(\"lowspec.cfg\", \"r\"); if (lf) { int v; if (fscanf(lf, \"%d\", &v) == 1) low = v != 0; fclose(lf); } if (low) vm_override_global(\"lowSpec\", 1); }",
           "int lowspec = 1;\n    { FILE *lf = fopen(\"lowspec.cfg\", \"r\"); if (lf) { int v; if (fscanf(lf, \"%d\", &v) == 1) lowspec = v != 0; fclose(lf); } if (lowspec) vm_override_global(\"lowSpec\", 1); }", "lowspec");
  sub1($s, "    int psch[300][3], npress = 0;        // optional press.cfg: \"frame:button:len,...\" scripted input for automated runs\n", "", "psch decl");
  # replace the loop
  my $marker = "    unsigned t0 = sceKernelGetSystemTimeLow(), tl = t0, us_logic = 0, fs;\n";
  my $i = index($$s, $marker); die "marker" if $i < 0;
  $$s = substr($$s, 0, $i) . <<'C';
    unsigned t0 = sceKernelGetSystemTimeLow(), tl = t0, us_logic = 0, fs, steps_win = 0, dry_win = 0;
    // Frame pacing. The loop is locked to the vertical blank (the buffer swap waits for it), so a pass that takes even a little longer than 16.7 ms costs two blanks, and the game runs at half speed or less. Instead
    // the game owes one step per blank that has gone by: after a pass of two blanks the next one runs two steps (game logic, then the Draw events without drawing anything; only the last step draws the picture),
    // so the game keeps its speed and the picture simply comes less often. Only with the low-spec look (its effect layers stay empty, so a picture that is skipped loses nothing) and not in scripted runs (they
    // count frames). At most 3 steps per picture; a bigger backlog is dropped (slow motion rather than a fast-forward later). pacing.cfg: the most steps per picture, 1 = off.
    // burn.cfg (test aid): a busy loop of that many microseconds after every step, to try the pacing out on an emulator by making it look like a slower console.
    int maxsteps = 3;
    { FILE *pc = fopen("pacing.cfg", "r"); if (pc) { int v; if (fscanf(pc, "%d", &v) == 1) maxsteps = v < 1 ? 1 : (v > 5 ? 5 : v); fclose(pc); } }
    if (!lowspec || npress > 0) maxsteps = 1;
    int burn_us = 0;
    { FILE *bf = fopen("burn.cfg", "r"); if (bf) { if (fscanf(bf, "%d", &burn_us) != 1) burn_us = 0; fclose(bf); } }
    unsigned pace_v = sceDisplayGetVcount(); int owed = 0;
    for (int fr = 1;; fr++) {
        fs = sceKernelGetSystemTimeLow();
        int steps = 1;
        if (maxsteps > 1) {
            unsigned v = sceDisplayGetVcount();
            owed += (int)(v - pace_v); pace_v = v;
            owed -= (int)((sleep_pass_us + 8333) / 16667); sleep_pass_us = 0;       // the game's own hit-stop freezes are no time it has to catch up on
            steps = owed < 1 ? 1 : (owed > maxsteps ? maxsteps : owed);
            owed -= steps; if (owed > 0) owed = 0; if (owed < -2) owed = -2;
        }
        steps_win += steps; dry_win += steps - 1;
        if (vm_budget_hit) { vm_budget_hit = 0; if (lg) { fprintf(lg, "budget hit before frame %d\n", fr); fflush(lg); } }
        for (int k = 0; k < nshots; k++) if (shots[k] == fr) snprintf(gfx_shot_path, sizeof gfx_shot_path, "shot_%04d.png", fr);
        if (lg && fr >= 590 && fr <= 800) { fprintf(lg, "begin %d room=%d inst=%d\n", fr, W.room, W.ninst); fflush(lg); }
        if ((dw_dbg & 64) && W.room >= 0 && W.room == find_room("rmMain") && fr % 4 == 0) {      // dbg.cfg bit 64: test aid, a gem every 4 frames
            static int og = -2; if (og == -2) og = find_obj("objCurrency");
            static int op = -2; if (op == -2) op = find_obj("objPlayer_n");
            Inst *pl = op >= 0 ? inst_first_of(op) : NULL;      // beside the player so they are always in view
            if (og >= 0 && pl) { real gx = pl->x < 240 ? pl->x + 50 + (fr / 4 % 3) * 10 : pl->x - 50 - (fr / 4 % 3) * 10; if (gx < 176) gx = 176; if (gx > 304) gx = 304; inst_create(og, gx, pl->y + 50, 0, 0); }     // inside the well (room x 160-320), out of pickup range
        }
        if ((dw_dbg & 4096) && W.room >= 0 && W.room == find_room("rmMain") && fr >= 1500) {      // dbg.cfg bit 4096: test aid, once a left side room is within 500 px of the player, move the player and camera into it
            static int done = 0;
            if (!done && dw_debug_side_teleport(500)) { done = 1; if (lg) { fprintf(lg, "side-room teleport at frame %d\n", fr); fflush(lg); } }
        }
        for (int st = 0; st < steps; st++) {
            vm_ops = 0;
            poll_input(fr, orient);
            if (dw_dbg & 256) fx_test_frame(); else world_frame(st == steps - 1 ? 1 : 2);
            if (burn_us) { unsigned b0 = sceKernelGetSystemTimeLow(); while (sceKernelGetSystemTimeLow() - b0 < (unsigned)burn_us) {} }
            if (dw_quit) break;
        }
        if (dw_quit) { if (lg) { fprintf(lg, "game_end() at frame %d: leaving\n", fr); fflush(lg); fclose(lg); } sceKernelExitGame(); }      // pause menu QUIT; the game has already written save.ini
        for (int k = 0; k < nfrz; k++) if (frz[k] == fr) {
            char nm[40]; snprintf(nm, sizeof nm, "frozen_%d.txt", fr);
            gfx_flush();
            FILE *mk = fopen(nm, "w"); if (mk) { fputs("x", mk); fclose(mk); }
            for (int w = 0; w < 1800; w++) { sceDisplayWaitVblankStart(); FILE *c = fopen(nm, "r"); if (!c) break; fclose(c); }      // at most 30 s
        }
        us_logic += gfx_t_begin - fs;
        if (lg && fr % 60 == 0) {
            unsigned t = sceKernelGetSystemTimeLow();
            fprintf(lg, "frame %d  total %u ms  last60 %u ms  [per frame us: logic %u drawcpu %u gpu %u vsync %u slept %u  tex %u binds %u surfpass blit %u/%u clr %u/%u (skipped/asked per 60 frames) surffail %u vram %u aud blk %u avg %u max %u voices %d]  steps %u dry %u  room=%s inst=%d park=%d err=%d\n", fr, (t - t0) / 1000, (t - tl) / 1000,
                    us_logic / 60, gfx_us_draw / 60, gfx_us_gpu / 60, gfx_us_vs / 60, sleep_us / 60, gfx_n_tex / 60, gfx_n_bind / 60, gfx_n_blit_skip, gfx_n_blit, gfx_n_clear_skip, gfx_n_clear, gfx_surf_fail, gfx_vram_top - 0x110000, audio_blocks, audio_blocks ? audio_us_sum / audio_blocks : 0, audio_us_max, audio_active_voices(), steps_win, dry_win, W.room >= 0 ? str_at(G.room[W.room].name) : "?", W.ninst, W.npark, vm_errors);
            if (dw_clock_us) {
                fprintf(lg, "  prof us/frame: bstep %u alarm %u step %u move %u coll %u estep %u draw %u | natives:", dw_phase_us[0] / 60, dw_phase_us[1] / 60, dw_phase_us[2] / 60, dw_phase_us[3] / 60, dw_phase_us[4] / 60, dw_phase_us[5] / 60, dw_phase_us[6] / 60);
                static uint32_t tmp[8192]; uint32_t nf = G.nfunc < 8192 ? G.nfunc : 8192;
                for (uint32_t i = 0; i < nf; i++) { tmp[i] = G.func[i].us; G.func[i].us = 0; }
                for (int r = 0; r < 10; r++) { uint32_t bi = 0, bu = 0; for (uint32_t i = 0; i < nf; i++) if (tmp[i] > bu) { bu = tmp[i]; bi = i; } if (!bu) break; tmp[bi] = 0; fprintf(lg, " %s=%u", str_at(G.funcName[bi]), bu / 60); }
                fprintf(lg, " | queries %u scanned %u matched %u per frame", dw_q_calls / 60, dw_q_scan / 60, dw_q_match / 60); dw_q_calls = dw_q_scan = dw_q_match = 0;
                fprintf(lg, "\n"); memset(dw_phase_us, 0, sizeof dw_phase_us);
            }
            fflush(lg); tl = t; us_logic = sleep_us = gfx_us_draw = gfx_us_gpu = gfx_us_vs = gfx_n_tex = gfx_n_bind = gfx_n_blit = gfx_n_blit_skip = gfx_n_clear = gfx_n_clear_skip = 0; audio_blocks = audio_us_sum = audio_us_max = 0; steps_win = dry_win = 0;
        }
    }
    return 0;
}
C
});
