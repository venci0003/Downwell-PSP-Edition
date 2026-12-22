use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $f='psp/engine/trophy.c';
patch($f,'    if (getenv("DW_TROPHYDBG") && u != 0) printf("TROPHY draw: frame %d unlocked %d notified %d\n", W.frame, u, n);
    Value r = vm_run(cDrawScript, t, NULL, 0, NULL); v_free(r);','    // The banner script lays itself out for the display mode: with the PC side-panel layout (global.disp4x3 = 1) it slides down from the top centre of the 160 px wide GUI, the other layouts turn it
    // sideways for a tablet. The port keeps disp4x3 at 0 (compact HUD), so for this one call the PC layout is what the script sees.
    real was = 0; int have = kDisp >= 0 && vm_global_real(kDisp, &was);
    if (have) vm_override_global("disp4x3", 1);
    Value r = vm_run(cDrawScript, t, NULL, 0, NULL); v_free(r);
    if (have) vm_override_global("disp4x3", was);');
patch($f,'static int kUnl = -2, kNot, kSave,','static int kDisp = -1, kUnl = -2, kNot, kSave,');
patch($f,'    kUnl = vkey("g_trophyUnlocked");','    kDisp = vkey("disp4x3"); kUnl = vkey("g_trophyUnlocked");');
patch($f,'real dw_ini_real(const char *name, const char *sec, const char *key, real def);      // save.c','real dw_ini_real(const char *name, const char *sec, const char *key, real def);      // save.c
void vm_override_global(const char *name, real v);');
