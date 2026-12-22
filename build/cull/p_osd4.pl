use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f: ".substr($old,0,60) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/gfx_psp.c','    gfx_rect(2, 2, 6 + 9 * gfx_osd_dots, 14, 0x000000, 1, 0);
    for (int i = 0; i < gfx_osd_dots; i++) gfx_rect(5 + 9 * i, 5, 11 + 9 * i, 11, 0xFFFFFF, 1, 0);',
'    gfx_rect(2, 2, 8 + 14 * gfx_osd_dots, 20, 0x000000, 1, 0);
    for (int i = 0; i < gfx_osd_dots; i++) gfx_rect(6 + 14 * i, 6, 16 + 14 * i, 16, 0xFFFFFF, 1, 0);');
patch('psp/downwell/main.c','(default 2 steps per picture: on the real console 3 felt too choppy and 1 lets the game slow down in busy rooms; SELECT switches 2 -> 1 -> 3 -> 2)','(default: up to 2 steps per picture; 1 shows the most pictures and lets the game slow down in busy rooms, 3 keeps the game speed with the fewest pictures; SELECT switches 2 -> 1 -> 3 -> 2)');
