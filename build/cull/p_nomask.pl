use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $C='psp/engine/collide.c';
patch($C,'    for (uint32_t s = 0; s < G.nspr; s++) {
        const SpriteDef *sp = &G.spr[s];
        int l = sp->ml - sp->ox,',
'    for (uint32_t s = 0; s < G.nspr; s++) {
        const SpriteDef *sp = &G.spr[s];
        // A sprite without any image (sprMaskNothing, noMask, sprite357: 32 x 32, mask 0,0,0,0) is the game\'s "no collision mask": a gem pile that has been broken swaps its mask to noMask. Read as a rectangle it left a solid
        // 1 x 1 pixel at the top-left corner of the old pile, an invisible peg the player could stand on or get stuck in. Its box is empty and inverted, so no query ever overlaps it.
        if (sp->frames <= 0) { sbb[s].l = 30000; sbb[s].t = 30000; sbb[s].r = -30000; sbb[s].b = -30000; continue; }
        int l = sp->ml - sp->ox,');
patch($C,'    const SpriteDef *sp = &G.spr[s];
    real xs = i->image_xscale, ys = i->image_yscale;
    if (xs == 1 && ys == 1 && i->image_angle == 0) {          // the usual case',
'    const SpriteDef *sp = &G.spr[s];
    if (sp->frames <= 0) return 0;                            // no image = no collision mask (see sbb_build)
    real xs = i->image_xscale, ys = i->image_yscale;
    if (xs == 1 && ys == 1 && i->image_angle == 0) {          // the usual case');
