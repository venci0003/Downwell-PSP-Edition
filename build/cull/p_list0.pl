use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','        int si = find_sprite(getenv("DW_SPRINFO")); if (si < 0) { printf("no such sprite\n"); return 1; }',
'        if (!strcmp(getenv("DW_SPRINFO"), "list0")) { for (uint32_t s = 0; s < G.nspr; s++) if (G.spr[s].frames <= 0) printf("no frames: %d %.*s  w=%d h=%d mask l=%d r=%d t=%d b=%d sepmask=%d\n", (int)s, G.spr[s].nameLen, G.spr[s].nameStr, G.spr[s].w, G.spr[s].h, G.spr[s].ml, G.spr[s].mr, G.spr[s].mt, G.spr[s].mb, G.spr[s].sepmask); return 0; }
        int si = find_sprite(getenv("DW_SPRINFO")); if (si < 0) { printf("no such sprite\n"); return 1; }');
