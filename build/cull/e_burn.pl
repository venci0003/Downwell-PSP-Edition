undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
sub sub1 { my ($s, $old, $new, $tag) = @_; my $n = () = $$s =~ /\Q$old\E/g; die "$tag: $n matches" unless $n == 1; $$s =~ s/\Q$old\E/$new/; }
edit("psp/downwell/main.c", sub { my $s = shift;
  sub1($s, "    // burn.cfg (test aid): a busy loop of that many microseconds after every step, to try the pacing out on an emulator by making it look like a slower console.\n",
           "    // burn.cfg (test aid, \"a b\"): a busy loop of a microseconds after every step and b more after a step that draws a picture, to try the pacing out on an emulator by making it look like a slower console.\n", "c1");
  sub1($s, "    int burn_us = 0;\n    { FILE *bf = fopen(\"burn.cfg\", \"r\"); if (bf) { if (fscanf(bf, \"%d\", &burn_us) != 1) burn_us = 0; fclose(bf); } }\n",
           "    int burn_us = 0, burn_draw_us = 0;\n    { FILE *bf = fopen(\"burn.cfg\", \"r\"); if (bf) { int a = 0, b = 0; int n = fscanf(bf, \"%d %d\", &a, &b); if (n >= 1) burn_us = a; if (n >= 2) burn_draw_us = b; fclose(bf); } }\n", "c2");
  sub1($s, "            if (burn_us) { unsigned b0 = sceKernelGetSystemTimeLow(); while (sceKernelGetSystemTimeLow() - b0 < (unsigned)burn_us) {} }\n",
           "            { unsigned bu = (unsigned)burn_us + (st == steps - 1 ? (unsigned)burn_draw_us : 0u); if (bu) { unsigned b0 = sceKernelGetSystemTimeLow(); while (sceKernelGetSystemTimeLow() - b0 < bu) {} } }\n", "c3");
});
