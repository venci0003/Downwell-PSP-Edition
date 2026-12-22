use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','        { int16_t blk[735 * 2]; audio_mix(blk, 735);',
'        if (getenv("DW_DUMPINST")) {      // DW_DUMPINST=object:first:last: print every built-in field and variable of that object\'s first instance in those frames (to diff two runs)
            static char dn[64]; static int d0 = -1, d1 = -1, dobj = -2;
            if (dobj == -2) { char *s = strdup(getenv("DW_DUMPINST")); char *a = strchr(s, \':\'); if (a) { *a++ = 0; d0 = atoi(a); char *b = strchr(a, \':\'); d1 = b ? atoi(b + 1) : d0; } snprintf(dn, sizeof dn, "%s", s); dobj = find_obj(dn); }
            if (dobj >= 0 && f + 1 >= d0 && f + 1 <= d1) { Inst *di = inst_first_of(dobj);
                if (di) { printf("DUMP %d x=%g y=%g hsp=%g vsp=%g img=%g spd=%g spr=%d alpha=%g xs=%g ys=%g ang=%g", f + 1, (double)di->x, (double)di->y, (double)di->hspeed, (double)di->vspeed, (double)di->image_index, (double)di->image_speed, di->sprite, (double)di->image_alpha, (double)di->image_xscale, (double)di->image_yscale, (double)di->image_angle);
                    for (int s = 0; s < di->vars.cap; s++) if (di->vars.s[s].key != -1) { const Value *v = &di->vars.s[s].v; printf(" %s=", str_at(di->vars.s[s].key)); if (v->t == T_REAL) printf("%g", (double)v->u.r); else if (v->t == T_STR) printf("\\"%s\\"", v->u.s->s); else printf("<t%d>", v->t); }
                    printf("\\n"); } }
        }
        { int16_t blk[735 * 2]; audio_mix(blk, 735);');
