use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $E='psp/engine/';
patch($E.'dw.h','extern int dw_fast_off;',
'extern int dw_fast_off;
extern int dw_dryskip_off;                // 1: every Draw event and drawing script also runs on dry frames (A/B checks)
extern uint8_t *dw_dryskip_code, *dw_dryskip_fn;      // per code entry / function: skipped while dw_dry (fast.c dw_dryskip_init)');
patch($E.'world.c','void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {
    uint32_t t0',
'void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {
    if (dw_dry && dw_dryskip_code && dw_dryskip_code[code] && type == 8) return;      // a Draw event that only draws and keeps its own animation state: not run on a picture nobody sees (fast.c)
    uint32_t t0');
patch($E.'vm.c','    FuncMeta *m = &G.func[fn];
    m->calls++;','    FuncMeta *m = &G.func[fn];
    if (dw_dry && dw_dryskip_fn && dw_dryskip_fn[fn]) return v_undef();      // drawing helper skipped on dry frames (fast.c)
    m->calls++;');
patch($E.'fast.c','static void reg(const char *code, EvFast fn) {',
'int dw_dryskip_off = 0; uint8_t *dw_dryskip_code = NULL, *dw_dryskip_fn = NULL;
// Draw events and drawing scripts that are not run on a dry frame (the picture is never shown). They only draw and move their own animation counters, which nothing else reads (checked on the bytecode by build/cull/dryskip_an.pl
// and on the running game by comparing the whole game state with and without the skipping, build/cull/dryskip_ab.sh); the price is that those animations advance once per picture instead of once per step while the game is catching up.
static const char *const dryskip_default[] = { "fn:scrDrawHud", NULL };
void dw_dryskip_init(void) {
    dw_dryskip_code = NULL; dw_dryskip_fn = NULL;
    if (dw_dryskip_off) return;
    const char *list[64]; int n = 0; char *envbuf = NULL;
    const char *env = getenv("DW_DRYSKIP");
    if (env) { if (!strcmp(env, "none")) return; envbuf = strdup(env); for (char *t = strtok(envbuf, ","); t && n < 63; t = strtok(NULL, ",")) list[n++] = t; }
    else for (int k = 0; dryskip_default[k] && n < 63; k++) list[n++] = dryskip_default[k];
    dw_dryskip_code = (uint8_t *)calloc(G.ncode + 1, 1); dw_dryskip_fn = (uint8_t *)calloc(G.nfunc + 1, 1);
    int got = 0;
    for (int k = 0; k < n; k++) {
        if (!strncmp(list[k], "ev:", 3)) { int ci = find_code(list[k] + 3); if (ci >= 0 && (uint32_t)ci < G.ncode) { dw_dryskip_code[ci] = 1; got++; } else fprintf(stderr, "[dryskip] no code entry %s\n", list[k] + 3); }
        else if (!strncmp(list[k], "fn:", 3)) { char nm[160]; snprintf(nm, sizeof nm, "gml_Script_%s", list[k] + 3); int hit = 0; for (uint32_t f = 0; f < G.nfunc; f++) if (!strcmp(str_at(G.funcName[f]), nm)) { dw_dryskip_fn[f] = 1; hit = 1; } if (hit) got++; else fprintf(stderr, "[dryskip] no function %s\n", nm); }
    }
    if (!got) { free(dw_dryskip_code); free(dw_dryskip_fn); dw_dryskip_code = dw_dryskip_fn = NULL; }
}

static void reg(const char *code, EvFast fn) {');
patch($E.'fast.c','void fast_init(void) {
    dw_fast = NULL;
    if (dw_fast_off) return;','void fast_init(void) {
    dw_fast = NULL;
    dw_dryskip_init();
    if (dw_fast_off) return;');
patch($E.'test_linux.c','static uint64_t hash_vars(const VarMap *m) {      // order of the slots does not matter
    uint64_t sum = 0;
    for (int s = 0; s < m->cap; s++) if (m->s[s].key != -1) sum +=',
'static uint8_t *hskip;      // DW_HASHSKIP=name,name,...: variables left out of the hash (the private animation state of whatever an A/B run skips on purpose)
static uint64_t hash_vars(const VarMap *m) {      // order of the slots does not matter
    uint64_t sum = 0;
    for (int s = 0; s < m->cap; s++) if (m->s[s].key != -1 && !(hskip && hskip[m->s[s].key])) sum +=');
patch($E.'test_linux.c','    if (getenv("DW_DRAWPROBE")) {',
'    if (getenv("DW_HASHSKIP")) { hskip = (uint8_t *)calloc(G.nstr + 1, 1); char *hs = strdup(getenv("DW_HASHSKIP")); for (char *t = strtok(hs, ","); t; t = strtok(NULL, ",")) for (uint32_t k = 0; k < G.nvar; k++) if (!strcmp(str_at(G.vars[k].name), t)) hskip[G.vars[k].name] = 1; }
    if (getenv("DW_DRAWPROBE")) {');
patch($E.'test_linux.c','    if (getenv("DW_NOFAST") && *getenv("DW_NOFAST") == \'1\') dw_fast_off = 1;',
'    if (getenv("DW_NODRYSKIP") && *getenv("DW_NODRYSKIP") == \'1\') dw_dryskip_off = 1;       // A/B check: the Draw events run in full on dry frames too
    if (getenv("DW_NOFAST") && *getenv("DW_NOFAST") == \'1\') dw_fast_off = 1;');
patch('psp/downwell/main.c','    if (dw_dbg & 16384) dw_fast_off = 1;',
'    if (dw_dbg & 65536) dw_dryskip_off = 1;            // dbg.cfg bit 65536: the Draw events run in full on frames that are not shown too (A/B test)
    if (dw_dbg & 16384) dw_fast_off = 1;');
