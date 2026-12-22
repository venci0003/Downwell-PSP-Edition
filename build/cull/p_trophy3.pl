use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $f='psp/engine/trophy.c';
patch($f,'//   - objControlerN\'s GUI draw event is followed by a call of scrDrawTrophyNotification, which nothing calls in the PC build (it draws the banner);','//   - the end of the GUI draw phase (draw.c) calls scrDrawTrophyNotification, which nothing calls in the PC build (it draws the banner);');
patch($f,'static int cGuiCode = -1, cRecCode = -1,','static int cRecCode = -1,');
patch($f,'    cGuiCode = find_code("gml_Object_objControlerN_Draw_64"); cRecCode','    cRecCode');
patch($f,'// after objControlerN\'s GUI draw: the banner; and trophy 0 once everything else has been shown
static void after_gui(Inst *ctl) {
    int u = gget(kUnl), n = gget(kNot);','// end of the GUI draw phase (draw.c, a real picture only): the banner; and trophy 0 once everything else has been shown
void dw_trophy_draw(void) {
    if (!usable()) return;
    Inst *t = inst_first_of(oTrophy); if (!t) return;
    int u = gget(kUnl), n = gget(kNot);');
patch($f,'    if (getenv("DW_TROPHYDBG")) printf("TROPHY after_gui: frame %d unlocked %d notified %d\n", W.frame, u, n);
    Value r = vm_run(cDrawScript, ctl, NULL, 0, NULL); v_free(r);','    Value r = vm_run(cDrawScript, t, NULL, 0, NULL); v_free(r);');
patch($f,'    if (code == cGuiCode) after_gui(i);
    else if (code == cRecCode) after_record_menu(i);','    if (code == cRecCode) after_record_menu(i);');
patch($f,'int dw_trophy_hook_code(int code) { lookup(); return kUnl >= 0 && (code == cGuiCode || code == cRecCode); }','int dw_trophy_hook_code(int code) { lookup(); return kUnl >= 0 && code == cRecCode; }');
patch('psp/engine/draw.c','    for (int k = 0; k < n; k++) if (DRAWABLE(order[k])) run_event(order[k], 8, 64, NULL);
    D.target = 0; gfx_target(0);','    for (int k = 0; k < n; k++) if (DRAWABLE(order[k])) run_event(order[k], 8, 64, NULL);
    if (!dry && dw_trophy_on) dw_trophy_draw();      // trophy.c: the achievement banner (GUI coordinates, on top of everything)
    D.target = 0; gfx_target(0);');
patch('psp/engine/draw.c','// ---------------------------------------------------------------- lookup
typedef struct { const char *name; NativeFn fn; } DTab;','// ---------------------------------------------------------------- lookup
typedef struct { const char *name; NativeFn fn; } DTab;');
