use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/selftest.c','int selftest_run(const char *which) {','// achievements (trophy.c): run on its own (DW_SELFTEST=trophy), the other suites run with DW_NOTROPHY=1 because the extra objTrophy instance sits inside their regions
static int gkey(const char *n) { for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), n)) return G.vars[i].name; return -1; }
static int gval(const char *n) { real r = 0; int k = gkey(n); return k >= 0 && vm_global_real(k, &r) ? (int)r : -1; }
static void test_trophy(void) {
    extern void dw_trophy_unlock(int); extern void dw_trophy_draw(void); extern unsigned dw_trophy_count; extern int dw_trophy_on;
    printf("selftest trophy:\n");
    CHECK(dw_trophy_on);
    int ot = find_obj("objTrophy"); CHECK(ot >= 0);
    CHECK(count(ot) == 1);                                          // kept alive by trophy.c (persistent)
    CHECK(gval("g_trophyUnlocked") == 0 && gval("g_trophyNotified") == 0 && gval("g_saveDuringGameplayThisFrame") == 0);
    dw_trophy_unlock(4);
    CHECK(gval("g_trophyUnlocked") == 16 && gval("g_saveDuringGameplayThisFrame") == 1 && dw_trophy_count == 1);
    dw_trophy_unlock(4); dw_trophy_unlock(0); dw_trophy_unlock(23); dw_trophy_unlock(-1);
    CHECK(gval("g_trophyUnlocked") == 16 && dw_trophy_count == 1);       // earned twice, and out of range: nothing
    NativeFn ov = script_override("steamAchGet"); CHECK(ov != NULL);
    if (ov) { Frame fr; memset(&fr, 0, sizeof fr); Value a5 = v_real(5); Value r = ov(&fr, 1, &a5); v_free(r); }
    CHECK(gval("g_trophyUnlocked") == (16 | 32));                        // the game\'s own script call goes the same way
    for (int i = 1; i <= 22; i++) dw_trophy_unlock(i);
    CHECK(gval("g_trophyUnlocked") == 0x7FFFFE);                         // "DONE WELL" (bit 0) waits until the others have been shown
    dw_trophy_draw();
    CHECK(gval("g_trophyUnlocked") == 0x7FFFFE);
    { Value *p = vm_slot(&W.globals, gkey("g_trophyNotified")); v_free(*p); *p = v_real(0x7FFFFE); }
    dw_trophy_draw();
    CHECK(gval("g_trophyUnlocked") == 0x7FFFFF && dw_trophy_count == 23);
    world_cleanup();
    CHECK(count(ot) == 1);
}
int selftest_run(const char *which) {
    if (strstr(which, "trophy")) test_trophy();');
patch('build/cull/selftest.sh','export DW_SELFTEST="${1:-cull,ds}"','export DW_SELFTEST="${1:-cull,ds}"
[ "$DW_SELFTEST" = "trophy" ] || export DW_NOTROPHY=1      # (the achievements suite runs on its own: objTrophy would sit inside the other suites\' regions)');
