use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','            printf("\n");
        }
        return 0;
    }
    int dryN','            printf("\tS");
            for (int k = 0; k < ce->count; k++) {      // the same accesses in code order: r = read, w = write
                if (p[k].op >= 0xC0 && p[k].op <= 0xC3 && p[k].t1 == 5 && p[k].a >= 0) printf(" r:%s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
                else if (p[k].op == 0x45 && p[k].a >= 0) printf(" w:%s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
            }
            printf("\n");
        }
        return 0;
    }
    int dryN');
