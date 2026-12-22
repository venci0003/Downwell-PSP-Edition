undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
edit("build/snap1/gfx.h", sub { my $s = shift; $$s =~ s/(void gfx_frame_end\(void\);\n)/$1void gfx_flush(void);\n/ or die "h"; });
edit("build/snap1/gfx_psp.c", sub { my $s = shift; $$s =~ s/(void gfx_frame_begin\(void\) \{\n    gfx_t_begin)/void gfx_flush(void) { if (pending) present(); }\n$1/ or die "psp"; });
edit("tools/build_psp.sh", sub { my $s = shift;
  $$s =~ s/cp -r "\$REPO\/psp\/engine" "\$WORK\/engine"; fi/cp -r "\${ENGINE_SRC:-\$REPO\/psp\/engine}" "\$WORK\/engine"; fi/ or die "b1";
  $$s =~ s/mkdir -p "\$REPO\/build\/\$NAME"\ncp EBOOT.PBP "\$REPO\/build\/\$NAME\/EBOOT.PBP"\nls -la "\$REPO\/build\/\$NAME\/EBOOT.PBP"/OUT="\${OUT_DIR:-\$REPO\/build\/\$NAME}"\nmkdir -p "\$OUT"\ncp EBOOT.PBP "\$OUT\/EBOOT.PBP"\nls -la "\$OUT\/EBOOT.PBP"/ or die "b2";
  $$s =~ s/if \[ -d "\$REPO\/psp\/engine" \]/if [ -d "\${ENGINE_SRC:-\$REPO\/psp\/engine}" ]/ or die "b3";
});
