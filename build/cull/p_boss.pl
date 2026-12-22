use strict;
my $f = "psp/engine/test_linux.c";
open(my $h, "<", $f) or die; local $/; my $s = <$h>; close $h;
my $anchor = "        if (getenv(\"DW_NEXTAREA\")) {";
my $pos = index($s, $anchor); die "anchor missing" if $pos < 0;
die "not unique" if index($s, $anchor, $pos + 1) >= 0;
my $new = <<'C';
        if (getenv("DW_NEXTAREA") && (f + 1) % 300 == 0) { Inst *bi = inst_first_of(find_obj("FINALBOSS")); if (bi) printf("DW_BOSS: FINALBOSS present at frame %d (%.0f,%.0f)\n", f + 1, (double)bi->x, (double)bi->y); }
C
substr($s, $pos, 0) = $new;
open(my $o, ">", $f) or die; print $o $s; close $o; print "patched\n";
