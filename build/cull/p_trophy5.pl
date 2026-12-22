use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','if (tmFrame && tmFrame == f + 1) { int tm = find_obj("TrophyMenu");','if (tmFrame && tmFrame == f + 1) { int tm = find_obj(getenv("DW_MENUOBJ") ? getenv("DW_MENUOBJ") : "TrophyMenu");');
