use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found: ".substr($old,0,70) if $i<0; die "ambiguous: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','        if (!strcmp(getenv("DW_SPRINFO"), "users0")) {',
'        if (!strncmp(getenv("DW_SPRINFO"), "inroom:", 7)) {      // which rooms have an instance of the object (by name) placed in them
            int ob = find_obj(getenv("DW_SPRINFO") + 7);
            for (uint32_t r = 0; r < G.nroom; r++) for (uint32_t k = 0; k < G.room[r].ninst; k++) if (G.room[r].inst[k].obj == ob) printf("ROOMINST %s x=%d y=%d\n", str_at(G.room[r].name), G.room[r].inst[k].x, G.room[r].inst[k].y);
            return 0; }
        if (!strcmp(getenv("DW_SPRINFO"), "users0")) {');
