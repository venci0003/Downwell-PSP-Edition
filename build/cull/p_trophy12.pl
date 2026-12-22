use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/downwell/main.c','    if ((dw_dbg & 131072) && (fr == 1000 || fr == 1300)) pace_req = 1;','    if ((dw_dbg & 262144) && (fr == 1450 || fr == 1800)) { extern void dw_trophy_unlock(int); dw_trophy_unlock(fr == 1450 ? 4 : 14); }      // dbg.cfg bit 262144: test aid, earn two achievements at passes 1450 and 1800
    if ((dw_dbg & 131072) && (fr == 1000 || fr == 1300)) pace_req = 1;');
