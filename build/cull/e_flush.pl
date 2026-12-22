undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
# gfx.h
edit("psp/engine/gfx.h", sub { my $s = shift; $$s =~ s/(void gfx_frame_end\(void\);\n)/$1void gfx_flush(void);                      \/\/ finish the frame that is still pending on the GPU and show it (test aid: freeze.cfg)\n/ or die "h"; });
edit("psp/engine/gfx_soft.c", sub { my $s = shift; $$s =~ s/(void gfx_frame_end\(void\) \{\}\n)/$1void gfx_flush(void) {}\n/ or die "soft"; });
edit("psp/engine/gfx_null.c", sub { my $s = shift; $$s =~ s/(void gfx_frame_end\(void\) \{\}\n)/$1void gfx_flush(void) {}\n/ or die "null"; });
edit("psp/engine/gfx_psp.c", sub { my $s = shift; $$s =~ s/(void gfx_frame_begin\(void\) \{\n    gfx_t_begin)/void gfx_flush(void) { if (pending) present(); }\n$1/ or die "psp"; });
# main.c
edit("psp/downwell/main.c", sub { my $s = shift;
  $$s =~ s/    int freeze_at = 0;[^\n]*\n    \{ FILE \*ff = fopen\("freeze.cfg", "r"\);[^\n]*\n/    int frz[16], nfrz = 0;     \/\/ freeze.cfg (test aid): after each listed frame the game holds still and writes frozen_<frame>.txt until the host deletes that file, so a window screenshot shows exactly that picture\n    { FILE *ff = fopen("freeze.cfg", "r"); if (ff) { int v; while (nfrz < 16 && fscanf(ff, "%d", &v) == 1) frz[nfrz++] = v; fclose(ff); } }\n/ or die "m1";
  $$s =~ s/        if \(freeze_at > 0 && fr > freeze_at\) \{ sceDisplayWaitVblankStart\(\); continue; \}\n// or die "m2";
  $$s =~ s/(        if \(dw_quit\) \{ if \(lg\) \{ fprintf\(lg, "game_end\(\) at frame)/        for (int k = 0; k < nfrz; k++) if (frz[k] == fr) {\n            char nm[40]; snprintf(nm, sizeof nm, "frozen_%d.txt", fr);\n            gfx_flush();\n            FILE *mk = fopen(nm, "w"); if (mk) { fputs("x", mk); fclose(mk); }\n            for (int w = 0; w < 1800; w++) { sceDisplayWaitVblankStart(); FILE *c = fopen(nm, "r"); if (!c) break; fclose(c); }      \/\/ at most 30 s\n        }\n$1/ or die "m3";
  $$s =~ s/(    if \(dw_dbg & 16\) dw_clock_us = psp_clock;)/    if (dw_dbg & 16384) dw_fast_off = 1;               \/\/ dbg.cfg bit 16384: every event through the VM, no native fast paths (A\/B test)\n$1/ or die "m4";
});
