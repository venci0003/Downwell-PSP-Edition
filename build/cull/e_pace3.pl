undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
sub sub1 { my ($s, $old, $new, $tag) = @_; my $n = () = $$s =~ /\Q$old\E/g; die "$tag: $n matches" unless $n == 1; $$s =~ s/\Q$old\E/$new/; }
edit("psp/downwell/main.c", sub { my $s = shift;
  sub1($s, "            owed -= (int)((sleep_pass_us + 8333) / 16667); sleep_pass_us = 0;       // the game's own hit-stop freezes are no time it has to catch up on\n            steps = owed < 1 ? 1 : (owed > maxsteps ? maxsteps : owed);\n            owed -= steps; if (owed > 0) owed = 0; if (owed < -2) owed = -2;\n",
           "            owed -= (int)((sleep_pass_us + 8333) / 16667); sleep_pass_us = 0;       // the game's own hit-stop freezes are no time it has to catch up on\n            if (owed < 0) owed = 0;\n            steps = owed - LAG; if (steps < 1) steps = 1; if (steps > maxsteps) steps = maxsteps;\n            owed -= steps; if (owed > LAG) owed = LAG; if (owed < 0) owed = 0;\n", "pace");
  sub1($s, "    unsigned pace_v = sceDisplayGetVcount(); int owed = 0;\n",
           "    // A standing lag of up to LAG steps is allowed (the game then runs LAG blanks behind the clock, which nobody can see): without it, once a pass has been long enough to need two steps the next one is long enough to\n    // need two again, even in a scene where one step would fit a blank, and the picture would stay at 30 per second for good. With it, extra steps are only run for what is owed beyond the lag.\n    enum { LAG = 2 };\n    unsigned pace_v = sceDisplayGetVcount(); int owed = 0;\n", "lag");
});
