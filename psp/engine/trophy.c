// trophy.c - achievements for the console. The PC game reports its 23 achievements to Steam (script steamAchGet, called wherever one is earned); the game's own data also holds a complete
// trophy system left over from its mobile versions that nothing in the PC build uses: objTrophy (slides a banner in and plays a sound when a bit of global.g_trophyUnlocked is new, and saves the
// flags to save.ini), the TrophyMenu list (icons, names and descriptions from language.ini: trophyName0..22, trophyDesc0..22) and the script that draws the banner. Trophy i is achievement i
// (same order as steamAchInit: 0 = allTrophies, 1 = levelNoDamage ...). This file switches that system on, without changing any game code:
//   - steamAchGet(i) is replaced by a native that sets bit i in g_trophyUnlocked (and has the game write save.ini);
//   - the flags are read back from save.ini ([trophy] trophyFlag) when the first room starts, and an objTrophy instance (persistent) is kept alive;
//   - the end of the GUI draw phase (draw.c) calls scrDrawTrophyNotification, which nothing calls in the PC build (it draws the banner);
//   - RecordMenu (the Records page of the pause menu) gets a TROPHIES entry that opens TrophyMenu, as the mobile versions had it.
// "DONE WELL" (trophy 0, all the others) is awarded once the 22 others are unlocked and their banners have been shown.
#include "dw.h"

real dw_ini_real(const char *name, const char *sec, const char *key, real def);      // save.c
void vm_override_global(const char *name, real v);

enum { ALL_OTHERS = 0x7FFFFE };                 // bits 1..22
static int kShowing = -1, kDisp = -1, kUnl = -2, kNot, kSave, kPause, kTrophyItem, kBackItem, kMaxMenu;
static int cRecCode = -1, cDrawScript = -1, cLang = -1, oTrophy = -1;
static int started = 0;
extern int dw_trophy_on; int dw_trophy_rec_code = -1;
unsigned dw_trophy_count = 0;                   // bits unlocked so far (for the log and the tests)

static int vkey(const char *name) { for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), name)) return G.vars[i].name; return -1; }
static void lookup(void) {
    if (kUnl != -2) return;
    kShowing = vkey("m_showingTrophy"); kDisp = vkey("disp4x3"); kUnl = vkey("g_trophyUnlocked"); kNot = vkey("g_trophyNotified"); kSave = vkey("g_saveDuringGameplayThisFrame");
    kPause = vkey("pauseMenu"); kTrophyItem = vkey("trophyItem"); kBackItem = vkey("backItem"); kMaxMenu = vkey("maxMenu");
    cRecCode = find_code("gml_Object_RecordMenu_Create_0");
    cDrawScript = find_code("gml_Script_scrDrawTrophyNotification"); cLang = find_code("gml_Script_langString"); oTrophy = find_obj("objTrophy");
    if (kUnl < 0 || kNot < 0 || kSave < 0 || oTrophy < 0 || cDrawScript < 0) kUnl = -1;      // not this game's pack: nothing to do
    else if (dw_trophy_on) dw_trophy_rec_code = cRecCode;
}
static int usable(void) { lookup(); return kUnl >= 0; }
static int gget(int key) { real r = 0; return vm_global_real(key, &r) ? (int)r : 0; }
static void gset(int key, real v) { Value *p = vm_slot(&W.globals, key); v_free(*p); *p = v_real(v); }

// called when a room has been set up (world.c)
void dw_trophy_room_start(void) {
    if (!usable()) return;
    if (!started) {
        started = 1;
        int flags = (int)dw_ini_real("save.ini", "trophy", "trophyFlag", 0) & 0x7FFFFF;
        gset(kUnl, flags); gset(kNot, flags);      // trophies already earned are not announced again
        gset(kSave, 0);
        if (getenv("DW_TROPHYDBG")) printf("TROPHY start: trophyFlag %d read from save.ini at frame %d\n", flags, W.frame);
        dw_trophy_count = (unsigned)__builtin_popcount((unsigned)flags);
    }
    if (!inst_first_of(oTrophy)) { Inst *t = inst_create(oTrophy, 0, 0, 0, 0); if (t) t->persistent = 1; }
}

// an achievement was earned (steamAchGet in the game; also the tests)
void dw_trophy_unlock(int i) {
    if (!usable() || i < 1 || i > 22) return;
    dw_trophy_room_start();                         // (flags loaded, objTrophy there)
    int u = gget(kUnl);
    if (u & (1 << i)) return;
    u |= 1 << i;
    gset(kUnl, u); gset(kSave, 1);
    dw_trophy_count = (unsigned)__builtin_popcount((unsigned)u);
}
static Value nf_steamAchGet(Frame *f, int argc, Value *a) {
    (void)f;
    static int dbg = -1; if (dbg < 0) dbg = getenv("DW_TROPHYDBG") != NULL;
    if (dbg && argc >= 1) printf("TROPHY steamAchGet(%d) called by the game at frame %d\n", (int)v_num(a[0]), W.frame);
    if (argc >= 1) dw_trophy_unlock((int)v_num(a[0]));
    return v_undef();
}

// end of the GUI draw phase (draw.c, a real picture only): the banner; and trophy 0 once everything else has been shown
void dw_trophy_draw(void) {
    if (!usable()) return;
    Inst *t = inst_first_of(oTrophy); if (!t) return;
    int u = gget(kUnl), n = gget(kNot);
    if (!(u & 1) && (u & ALL_OTHERS) == ALL_OTHERS && (n & ALL_OTHERS) == ALL_OTHERS) { u |= 1; gset(kUnl, u); gset(kSave, 1); dw_trophy_count = (unsigned)__builtin_popcount((unsigned)u); }
    Value *sp = kShowing >= 0 ? vm_find(&t->vars, kShowing) : NULL;
    if (sp && sp->t == T_REAL && sp->u.r < 0) return;      // no banner showing: nothing to draw
    // The banner script lays itself out for the display mode: with the PC side-panel layout (global.disp4x3 = 1) it slides down from the top centre of the 160 px wide GUI, the other layouts turn it
    // sideways for a tablet. The port keeps disp4x3 at 0 (compact HUD), so for this one call the PC layout is what the script sees.
    real was = 0; int have = kDisp >= 0 && vm_global_real(kDisp, &was);
    if (have) vm_override_global("disp4x3", 1);
    Value r = vm_run(cDrawScript, t, NULL, 0, NULL); v_free(r);
    if (have) vm_override_global("disp4x3", was);
}
// after RecordMenu's Create: items TROPHIES (opens TrophyMenu), BACK
static void after_record_menu(Inst *m) {
    if (kPause < 0 || kTrophyItem < 0 || kBackItem < 0 || kMaxMenu < 0 || cLang < 0) return;
    Value *pm = vm_find(&m->vars, kPause);
    if (!pm || pm->t != T_ARR) return;
    if (pm->u.a->rc > 1) { DwArr *c = arr_clone(pm->u.a); arr_release(pm->u.a); pm->u.a = c; }
    Value name = v_cstr("menuTrophies");
    Value txt = vm_run(cLang, m, NULL, 1, &name); v_free(name);
    Value *s1 = arr_slot(pm->u.a, 1);               // (grows the array first)
    Value *s0 = arr_slot(pm->u.a, 0);
    v_free(*s1); *s1 = *s0;                         // BACK moves to 1
    *s0 = txt;
    { Value *p = vm_slot(&m->vars, kTrophyItem); v_free(*p); *p = v_real(0); }
    { Value *p = vm_slot(&m->vars, kBackItem); v_free(*p); *p = v_real(1); }
    { Value *p = vm_slot(&m->vars, kMaxMenu); v_free(*p); *p = v_real(1); }
}
// world.c asks this after every event it ran
void dw_trophy_after_event(Inst *i, int code) {
    if (!usable()) return;
    if (code == cRecCode) after_record_menu(i);
}

typedef struct { const char *name; NativeFn fn; } TTab;
static const TTab ttab[] = { {"steamAchGet_native", nf_steamAchGet}, {NULL, NULL} };
NativeFn trophy_native_lookup(const char *name) {
    for (int i = 0; ttab[i].name; i++) if (!strcmp(ttab[i].name, name)) return ttab[i].fn;
    return NULL;
}
