use strict;
my $f = "psp/engine/test_linux.c";
open(my $h, "<", $f) or die; local $/; my $s = <$h>; close $h;
my $anchor = "        if (getenv(\"DW_NEXTAREA\") && (f + 1) % 60 == 0)";
my $pos = index($s, $anchor); die "anchor missing" if $pos < 0;
die "not unique" if index($s, $anchor, $pos + 1) >= 0;
my $new = <<'C';
        if (getenv("DW_BOSSHP")) { int bh_f = 0, bh_v = 0; sscanf(getenv("DW_BOSSHP"), "%d:%d", &bh_f, &bh_v); if (f + 1 == bh_f) { Inst *bi = inst_first_of(find_obj("FINALBOSS")); if (bi) for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), "ehp")) { Value *pv = vm_slot(&bi->vars, G.vars[gi].name); v_free(*pv); *pv = v_real((real)bh_v); printf("DW_BOSSHP: boss ehp set to %d at frame %d\n", bh_v, f + 1); } } }       // DW_BOSSHP="frame:hp": set the final boss's hit points (to see its death and the ending without fighting it)
C
substr($s, $pos, 0) = $new;
open(my $o, ">", $f) or die; print $o $s; close $o; print "patched\n";
