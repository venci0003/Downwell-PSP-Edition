undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
sub sub1 { my ($s, $old, $new, $tag) = @_; my $n = () = $$s =~ /\Q$old\E/g; die "$tag: $n matches" unless $n == 1; $$s =~ s/\Q$old\E/$new/; }
edit("psp/downwell/main.c", sub { my $s = shift;
  sub1($s, "    int maxsteps = 3;\n    { FILE *pc = fopen(\"pacing.cfg\", \"r\"); if (pc) { int v; if (fscanf(pc, \"%d\", &v) == 1) maxsteps = v < 1 ? 1 : (v > 5 ? 5 : v); fclose(pc); } }\n    if (!lowspec || npress > 0) maxsteps = 1;\n",
           "    int maxsteps = 3, forced = 0;\n    { FILE *pc = fopen(\"pacing.cfg\", \"r\"); if (pc) { int v; if (fscanf(pc, \"%d\", &v) == 1) { maxsteps = v < 1 ? 1 : (v > 5 ? 5 : v); forced = 1; } fclose(pc); } }\n    if (!lowspec || (npress > 0 && !forced)) maxsteps = 1;       // (a scripted run only paces when pacing.cfg asks for it)\n", "forced");
});
