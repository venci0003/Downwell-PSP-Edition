use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','if (tm >= 0) { Inst *mi = inst_create(tm, 0, 0, 0, 0);','if (tm >= 0) { for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), "isPaused")) { Value *gp = vm_slot(&W.globals, G.vars[gi].name); v_free(*gp); *gp = v_real(1); }      /* the menus close themselves unless the game is paused */
              Inst *mi = inst_create(tm, 0, 0, 0, 0);');
