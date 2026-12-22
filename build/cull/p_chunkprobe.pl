use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','            printf("DW_CHUNK +20: %d gems alive (%d before), total getAmount %.0f\n", n, nGemBefore, tot);',
'            printf("DW_CHUNK +20: %d gems alive (%d before), total getAmount %.0f\n", n, nGemBefore, tot);
            {   // where is the destroyed pile still solid? a map of position_meeting(x,y,gemChunk) and (x,y,parentWall) around its position
                Inst *ch = NULL; for (int k = 0; k < W.ninst; k++) if (W.inst[k]->obj == chunkObj && !W.inst[k]->dead) ch = W.inst[k];
                extern NativeFn native_lookup(const char *); NativeFn pm = native_lookup("position_meeting"); int pw = find_obj("parentWall");
                if (ch && pm) {
                    printf("DW_CHUNK map: chunk at (%.1f,%.1f) sprite=%d mask=%d; # = gemChunk here, o = any parentWall here (rows y-20..y+20, columns x-20..x+20)\n", (double)ch->x, (double)ch->y, ch->sprite, ch->mask);
                    for (int dy = -20; dy <= 20; dy++) { char row[64]; int c = 0;
                        for (int dx = -20; dx <= 20; dx++) { Frame fr; memset(&fr, 0, sizeof fr); Value a1[3] = { v_real(ch->x + dx), v_real(ch->y + dy), v_real(chunkObj) }, a2[3] = { v_real(ch->x + dx), v_real(ch->y + dy), v_real(pw) };
                            Value r1 = pm(&fr, 3, a1), r2 = pm(&fr, 3, a2); row[c++] = v_truthy(r1) ? \'#\' : (v_truthy(r2) ? \'o\' : \'.\'); }
                        row[c] = 0; printf("  %s\n", row); }
                }
            }');
