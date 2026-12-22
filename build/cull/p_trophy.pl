use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/trophy.c','    Value *s0 = arr_slot(pm->u.a, 0), *s1 = arr_slot(pm->u.a, 1);
    s0 = arr_slot(pm->u.a, 0);                      // (arr_slot may have grown the array: take both again)
    v_free(*s1); *s1 = *s0;                         // BACK moves to 1
    *s0 = txt;
    gset_inst: ;
','    Value *s1 = arr_slot(pm->u.a, 1);               // (grows the array first)
    Value *s0 = arr_slot(pm->u.a, 0);
    v_free(*s1); *s1 = *s0;                         // BACK moves to 1
    *s0 = txt;
');
# save.c: read a value from an ini file by C code
patch('psp/engine/save.c','NF(ini_open) {','// a number from an ini file for the engine itself (trophy.c), without touching the game\'s current ini
real dw_ini_real(const char *name, const char *sec, const char *key, real def) {
    IniFile *hit = NULL;
    for (int i = 0; i < nfiles; i++) if (!strcmp(files[i].name, name)) { hit = &files[i]; break; }
    if (!hit && nfiles < MAXFILES) { hit = &files[nfiles++]; memset(hit, 0, sizeof *hit); snprintf(hit->name, sizeof hit->name, "%s", name); load(hit); }
    if (!hit) return def;
    int i = find(hit, sec, key);
    return i >= 0 ? (real)atof(hit->e[i].val) : def;
}
NF(ini_open) {');
# world.c: hooks
patch('psp/engine/world.c','    if (dw_ev_us) { dw_ev_us[code] += dw_clock_us() - t0; dw_ev_n[code]++; }
    if (probe)','    if (dw_trophy_on && dw_trophy_hook_code(code)) dw_trophy_after_event(i, code);      // trophy.c: the achievement banner after the GUI draw, the TROPHIES entry in the Records menu
    if (dw_ev_us) { dw_ev_us[code] += dw_clock_us() - t0; dw_ev_n[code]++; }
    if (probe)');
patch('psp/engine/world.c','void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {','int dw_trophy_on = 1;      // trophy.c on (DW_NOTROPHY=1 in the harness turns it off)
int dw_trophy_hook_code(int code); void dw_trophy_after_event(Inst *i, int code); void dw_trophy_room_start(void);
void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {');
patch('psp/engine/builtins.c','    if (!strcmp(name, "scrInView")) return draw_native_lookup("scrInView_native");','    if (!strcmp(name, "steamAchGet")) return trophy_native_lookup("steamAchGet_native");      // achievements: trophy.c
    if (!strcmp(name, "scrInView")) return draw_native_lookup("scrInView_native");');
patch('psp/engine/dw.h','NativeFn collide_native_lookup(const char *name);','NativeFn collide_native_lookup(const char *name);
NativeFn trophy_native_lookup(const char *name);        // trophy.c');
patch('tools/build_linux.sh','fast.c selftest.c gfx_soft.c','fast.c trophy.c selftest.c gfx_soft.c');
patch('build/cull/selftest.sh','fast.c selftest.c gfx_soft.c','fast.c trophy.c selftest.c gfx_soft.c');
patch('psp/downwell/CMakeLists.txt','${E}/fast.c ${E}/gfx_psp.c','${E}/fast.c ${E}/trophy.c ${E}/gfx_psp.c');
