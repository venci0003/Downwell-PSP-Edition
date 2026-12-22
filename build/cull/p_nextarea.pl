use strict;
my $f = "psp/engine/test_linux.c";
open(my $h, "<", $f) or die; local $/; my $s = <$h>; close $h;
my $anchor = "        if (sgFrame && sgFrame == f + 1) for (uint32_t gi = 0;";
my $pos = index($s, $anchor); die "anchor missing" if $pos < 0;
die "anchor not unique" if index($s, $anchor, $pos + 1) >= 0;
my $new = <<'C';
        if (getenv("DW_NEXTAREA")) {      // DW_NEXTAREA="frame:area[:level]": call the game's own scrNextLevel(area) at that frame (what its debug keys and the teleporter do): the next room is built from scratch for that area. With a level, set global.level to level-1 first... only used with area 0 (plain next level).
            int na_f = 0, na_a = 0; sscanf(getenv("DW_NEXTAREA"), "%d:%d", &na_f, &na_a);
            if (f + 1 == na_f) for (uint32_t fi = 0; fi < G.nfunc; fi++) if (!strcmp(str_at(G.funcName[fi]), "scrNextLevel") || !strcmp(str_at(G.funcName[fi]), "gml_Script_scrNextLevel")) { Value an = v_real(na_a); Value r = vm_call_func((int)fi, inst_first_of(find_obj("objControlerN")), NULL, 1, &an); v_free(r); printf("DW_NEXTAREA: scrNextLevel(%d) at frame %d\n", na_a, f + 1); break; }
        }
C
substr($s, $pos, 0) = $new;
open(my $o, ">", $f) or die; print $o $s; close $o; print "patched\n";
