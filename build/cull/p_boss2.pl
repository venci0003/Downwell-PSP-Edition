use strict;
my $f = "psp/engine/test_linux.c";
open(my $h, "<", $f) or die; local $/; my $s = <$h>; close $h;
my $old = 'if (bi) printf("DW_BOSS: FINALBOSS present at frame %d (%.0f,%.0f)\n", f + 1, (double)bi->x, (double)bi->y); }';
my $pos = index($s, $old); die "anchor missing" if $pos < 0;
die "not unique" if index($s, $old, $pos + 1) >= 0;
my $new = 'if (bi) { double bst = -1, behp = -1; for (uint32_t gi = 0; gi < G.nvar; gi++) { const char *nm = str_at(G.vars[gi].name); Value *pv = NULL; if (!strcmp(nm, "state")) { pv = vm_find(&bi->vars, G.vars[gi].name); if (pv && pv->t == T_REAL) bst = (double)pv->u.r; } else if (!strcmp(nm, "ehp")) { pv = vm_find(&bi->vars, G.vars[gi].name); if (pv && pv->t == T_REAL) behp = (double)pv->u.r; } } printf("DW_BOSS: FINALBOSS present at frame %d (%.0f,%.0f) state=%.0f ehp=%.0f\n", f + 1, (double)bi->x, (double)bi->y, bst, behp); } }';
substr($s, $pos, length($old)) = $new;
open(my $o, ">", $f) or die; print $o $s; close $o; print "patched\n";
