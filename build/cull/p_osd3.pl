use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f: ".substr($old,0,60) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/downwell/main.c',"prev_b = b; }\n    float lx","prev_b = b; }\n    if ((dw_dbg & 131072) && (fr == 1000 || fr == 1300)) pace_req = 1;      // dbg.cfg bit 131072: test aid, SELECT pressed at passes 1000 and 1300\n    float lx");
