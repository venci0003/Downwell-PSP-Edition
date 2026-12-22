use strict;
sub slurp { my $f=shift; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; $s }
sub spit { my ($f,$s)=@_; open(my $h,'>:raw',$f) or die; print $h $s; close $h }
sub delline { my ($sref,$re,$what)=@_; my @l = split /(?<=\n)/, $$sref; my $n=0; my @o; for (@l) { if ($_ =~ $re) { $n++; next } push @o,$_ } die "expected 1 line for $what, got $n" unless $n==1; $$sref = join '', @o }
my $f='psp/downwell/main.c'; my $s=slurp($f);
delline(\$s, qr/^extern int gfx_osd_dots; extern unsigned gfx_osd_until;/, 'osd extern');
delline(\$s, qr/^static volatile int pace_req = 0;/, 'pace_req decl');
delline(\$s, qr/^    \{ static unsigned prev_b = 0; if \(\(b & PSP_CTRL_SELECT\)/, 'select edge');
delline(\$s, qr/^    if \(\(dw_dbg & 131072\) && \(fr == 1000/, 'select test hook');
delline(\$s, qr/^    const int pace_live = /, 'pace_live');
delline(\$s, qr/^        if \(pace_req\) \{ pace_req = 0;/, 'pace_req block');
# comments that described the switch
my $old1 = '    int maxsteps = 1, forced = 0;      // (default 1: one step per picture, the game slows down in busy rooms; 2 and 3 allow that many steps per picture to hold the game speed in busy rooms, with fewer pictures; SELECT switches 1 -> 2 -> 3 -> 1)';
my $new1 = '    int maxsteps = 1, forced = 0;      // one game step per picture: the game slows down a little in the busiest rooms and never runs fast. More steps per picture (pacing.cfg, a test aid that is not shipped) are only for experiments.';
my $i = index($s,$old1); die "maxsteps comment" if $i<0; substr($s,$i,length($old1)) = $new1;
spit($f,$s);
# gfx_psp.c: the corner squares
my $g='psp/engine/gfx_psp.c'; my $t=slurp($g);
my $a = index($t,"// A few white squares in the corner for two seconds after SELECT"); my $b = index($t,"void gfx_frame_end(void) {\n    draw_osd();\n");
die "osd block" if $a<0 || $b<0 || $b<$a;
substr($t,$b,length("void gfx_frame_end(void) {\n    draw_osd();\n")) = "void gfx_frame_end(void) {\n";
substr($t,$a,$b-$a) = '';
spit($g,$t);
