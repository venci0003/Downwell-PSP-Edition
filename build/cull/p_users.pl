use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','        if (!strcmp(getenv("DW_SPRINFO"), "list0")) {',
'        if (!strcmp(getenv("DW_SPRINFO"), "users0")) {      // who uses the image-less sprites: objects with one as sprite/mask, and code that assigns one
            for (uint32_t o = 0; o < G.nobj; o++) { int sp = G.obj[o].sprite, mk = G.obj[o].mask; if ((sp >= 0 && G.spr[sp].frames <= 0) || (mk >= 0 && G.spr[mk].frames <= 0)) printf("object %s sprite=%d mask=%d\n", str_at(G.obj[o].name), sp, mk); }
            for (uint32_t ci = 0; ci < G.ncode; ci++) { const CodeEnt *ce = &G.code[ci]; const Ins *p = G.ins + ce->first;
                for (int k = 0; k + 1 < ce->count; k++) if (p[k].op == 0x84 && p[k].a >= 0 && (uint32_t)p[k].a < G.nspr && G.spr[p[k].a].frames <= 0) { for (int q = k + 1; q < k + 4 && q < ce->count; q++) if (p[q].op == 0x45 && p[q].a >= 0) { printf("code %s: pushi %d -> pop %s\n", str_at(ce->name), p[k].a, str_at(G.vars[p[q].a].name)); break; } } }
            return 0; }
        if (!strcmp(getenv("DW_SPRINFO"), "list0")) {');
