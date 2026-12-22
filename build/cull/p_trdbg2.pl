use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found: ".substr($old,0,70) if $i<0; die "ambiguous" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/trophy.c','    Value r = vm_run(cDrawScript, t, NULL, 0, NULL); v_free(r);','    if (getenv("DW_TROPHYDBG") && u != 0) printf("TROPHY draw: frame %d unlocked %d notified %d\n", W.frame, u, n);
    Value r = vm_run(cDrawScript, t, NULL, 0, NULL); v_free(r);');
