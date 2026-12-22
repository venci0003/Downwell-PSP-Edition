// selftest.c - Linux-harness unit tests for engine features that the game only reaches in rare situations (run with DW_SELFTEST=cull,ds after game_start).
// They call the natives exactly the way the VM does. Each prints PASS/FAIL lines; selftest_run() returns the number of failures.
#include "dw.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Value ncallv(const char *name, Inst *self, Inst *other, int n, Value *args) {
    NativeFn fn = native_lookup(name);
    if (!fn) { printf("  FAIL: native %s is missing\n", name); fails++; return v_undef(); }
    Frame fr; memset(&fr, 0, sizeof fr); fr.self = self; fr.other = other; fr.argc = n;
    return fn(&fr, n, args);
}
static Value ncall(const char *name, Inst *self, Inst *other, int n, const double *v) {
    Value args[8]; for (int k = 0; k < n && k < 8; k++) args[k] = v_real((real)v[k]);
    return ncallv(name, self, other, n, args);
}
static int count(int obj) { double v[1] = { (double)obj }; return (int)v_num(ncall("instance_number", NULL, NULL, 1, v)); }
static int in_live(Inst *i) { for (int k = 0; k < W.ninst; k++) if (W.inst[k] == i) return 1; return 0; }

static void test_cull(void) {
    printf("selftest cull:\n");
    int ow = find_obj("objWall_n");
    CHECK(ow >= 0);
    int base = count(ow);
    Inst *a = inst_create(ow, 0, 0, 0, 0), *b = inst_create(ow, 0, 160, 0, 0), *c = inst_create(ow, 0, 400, 0, 0);
    CHECK(count(ow) == base + 3);
    int np0 = W.npark;

    // deactivate self: not counted at once, leaves the live list at the end of the frame, comes back with instance_activate_region
    ncall("instance_deactivate_object", a, NULL, 1, (double[]){ -1 });
    CHECK(a->dead == 2 && count(ow) == base + 2 && W.npark == np0);          // still in W.inst until the frame ends
    world_cleanup();
    CHECK(W.npark == np0 + 1 && !in_live(a));
    ncall("instance_activate_region", NULL, NULL, 5, (double[]){ 0, 0, 1000, 200, 1 });
    CHECK(a->dead == 0 && in_live(a) && W.npark == np0 && count(ow) == base + 3);

    // by object: every instance of the object goes to sleep; a region wakes only what its collision box touches
    ncall("instance_deactivate_object", NULL, NULL, 1, (double[]){ ow });
    world_cleanup();
    CHECK(count(ow) == 0 && W.npark == np0 + 3);
    ncall("instance_activate_region", NULL, NULL, 5, (double[]){ 0, 0, 1000, 200, 1 });
    CHECK(a->dead == 0 && b->dead == 0 && c->dead == 2 && count(ow) == 2 && W.npark == np0 + 1);
    ncall("instance_activate_region", NULL, NULL, 5, (double[]){ 0, 0, 1000, 200, 0 });     // inside = 0: everything OUTSIDE the region
    CHECK(c->dead == 0 && count(ow) == 3 && W.npark == np0);

    // region deactivation, with notme
    ncall("instance_deactivate_region", a, NULL, 6, (double[]){ 0, 0, 1000, 200, 1, 1 });
    world_cleanup();
    CHECK(a->dead == 0 && b->dead == 2 && c->dead == 0);                    // a is the caller (notme), c is outside the region
    ncall("instance_activate_object", NULL, NULL, 1, (double[]){ ow });
    CHECK(b->dead == 0 && in_live(b) && W.npark == np0);

    // by instance id, and activating something that was deactivated earlier in the same frame
    ncall("instance_deactivate_object", NULL, NULL, 1, (double[]){ b->id });
    CHECK(b->dead == 2 && a->dead == 0 && c->dead == 0);
    ncall("instance_activate_object", NULL, NULL, 1, (double[]){ b->id });
    CHECK(b->dead == 0);
    world_cleanup();
    CHECK(in_live(b) && W.npark == np0 && W.parkPending == 0);

    // the pause: instance_deactivate_all/activate_all freeze and thaw only the live ones; a culled instance stays culled
    ncall("instance_deactivate_object", NULL, NULL, 1, (double[]){ c->id });
    world_cleanup();
    ncall("instance_deactivate_all", NULL, NULL, 1, (double[]){ 0 });
    CHECK(a->dead == 3 && b->dead == 3 && c->dead == 2);
    ncall("instance_activate_all", NULL, NULL, 0, NULL);
    CHECK(a->dead == 0 && b->dead == 0 && c->dead == 2 && W.npark == np0 + 1);

    // a room change ends parked instances too (no leak, no crash) and rebuilds the room
    int room = W.room, live0 = W.ninst;
    (void)live0;
    room_goto_now(room);
    CHECK(W.npark == 0);
    printf("  deactivated %ld, woken %ld in this test; %d checks\n", W.parkedTotal, W.wokenTotal, checks);
}

// ---- ds_list / ds_map
static Value S(const char *s) { return v_cstr(s); }
static Value N(double d) { return v_real((real)d); }
static int is_str(Value v, const char *s) { int ok = v.t == T_STR && !strcmp(v.u.s->s, s); v_free(v); return ok; }
static int is_num(Value v, double d) { int ok = v.t == T_REAL && v.u.r == (real)d; v_free(v); return ok; }
static int is_undef(Value v) { int ok = v.t == T_UNDEF; v_free(v); return ok; }
#define CALL(name, ...) ({ Value _a[] = { __VA_ARGS__ }; Value _r = ncallv(name, NULL, NULL, (int)(sizeof _a / sizeof _a[0]), _a); for (unsigned _i = 0; _i < sizeof _a / sizeof _a[0]; _i++) v_free(_a[_i]); _r; })

static void test_ds(void) {
    printf("selftest ds:\n");
    int err0 = vm_errors;
    // lists
    int L = (int)v_num(CALL("ds_list_create", N(0)));            // (the dummy argument is ignored)
    CHECK(L >= 0);
    CALL("ds_list_add", N(L), N(5), S("hello"), N(7));
    CHECK(is_num(CALL("ds_list_size", N(L)), 3));
    CHECK(is_str(CALL("ds_list_find_value", N(L), N(1)), "hello"));
    CHECK(is_undef(CALL("ds_list_find_value", N(L), N(9))));
    CHECK(is_num(CALL("ds_list_find_index", N(L), S("hello")), 1));
    CHECK(is_num(CALL("ds_list_find_index", N(L), N(99)), -1));
    CALL("ds_list_insert", N(L), N(0), N(42));
    CHECK(is_num(CALL("ds_list_size", N(L)), 4) && is_num(CALL("ds_list_find_value", N(L), N(0)), 42) && is_num(CALL("ds_list_find_value", N(L), N(3)), 7));
    CALL("ds_list_replace", N(L), N(1), S("x"));
    CHECK(is_str(CALL("ds_list_find_value", N(L), N(1)), "x") && is_str(CALL("ds_list_find_value", N(L), N(2)), "hello"));
    CALL("ds_list_delete", N(L), N(0));
    CHECK(is_num(CALL("ds_list_size", N(L)), 3) && is_str(CALL("ds_list_find_value", N(L), N(0)), "x") && is_str(CALL("ds_list_find_value", N(L), N(1)), "hello"));
    CALL("ds_list_clear", N(L));
    CHECK(is_num(CALL("ds_list_empty", N(L)), 1));
    CALL("ds_list_destroy", N(L));
    CHECK(is_num(CALL("ds_list_exists", N(L)), 0));
    CHECK(vm_errors == err0);                                                                   // no error so far
    CHECK(is_num(CALL("ds_list_size", N(L)), 0) && vm_errors == err0 + 1);                      // using a destroyed list is reported
    CHECK(is_num(CALL("ds_list_create", N(0)), L));                                             // the freed handle is reused
    CALL("ds_list_destroy", N(L));

    // maps
    int M = (int)v_num(CALL("ds_map_create", N(0)));
    CHECK(is_num(CALL("ds_map_add", N(M), S("a"), N(1)), 1));
    CHECK(is_num(CALL("ds_map_add", N(M), S("a"), N(2)), 0));                                    // existing key: not overwritten
    CHECK(is_num(CALL("ds_map_find_value", N(M), S("a")), 1));
    CALL("ds_map_replace", N(M), S("a"), N(3));
    CHECK(is_num(CALL("ds_map_find_value", N(M), S("a")), 3));
    CHECK(is_num(CALL("ds_map_exists", N(M), S("a")), 1) && is_num(CALL("ds_map_exists", N(M), S("zz")), 0));
    CHECK(is_num(CALL("ds_map_exists", N(999), S("a")), 0));                                     // a missing map is just "no", not an error
    CHECK(is_undef(CALL("ds_map_find_value", N(M), S("missing"))));
    CALL("ds_map_add", N(M), N(10), S("ten")); CALL("ds_map_add", N(M), N(2), S("two")); CALL("ds_map_add", N(M), S("b"), S("bee"));
    CHECK(is_num(CALL("ds_map_size", N(M)), 4));
    CHECK(is_str(CALL("ds_map_find_value", N(M), N(10)), "ten"));
    // key order: numbers ascending, then strings
    CHECK(is_num(CALL("ds_map_find_first", N(M)), 2));
    CHECK(is_num(CALL("ds_map_find_next", N(M), N(2)), 10));
    CHECK(is_str(CALL("ds_map_find_next", N(M), N(10)), "a"));
    CHECK(is_str(CALL("ds_map_find_next", N(M), S("a")), "b"));
    CHECK(is_undef(CALL("ds_map_find_next", N(M), S("b"))));
    CHECK(is_str(CALL("ds_map_find_last", N(M)), "b"));
    CHECK(is_str(CALL("ds_map_find_previous", N(M), S("b")), "a"));
    CHECK(is_num(CALL("ds_map_find_previous", N(M), S("a")), 10));
    CHECK(is_undef(CALL("ds_map_find_previous", N(M), N(2))));
    CALL("ds_map_delete", N(M), S("a"));
    CHECK(is_num(CALL("ds_map_size", N(M)), 3) && is_num(CALL("ds_map_exists", N(M), S("a")), 0));
    CALL("ds_map_clear", N(M));
    CHECK(is_num(CALL("ds_map_empty", N(M)), 1));
    CALL("ds_map_add", N(M), S("k"), S("v"));
    CALL("ds_map_destroy", N(M));
    CHECK(vm_errors == err0 + 1);
    printf("  %d checks so far\n", checks);
}

static uint32_t ABGR(unsigned r, unsigned g, unsigned b, unsigned a) { return r | (g << 8) | (b << 16) | (a << 24); }
// shaders as palette remaps (shade.c): expected values worked out by hand from the GLSL in the game's shaders (ids = order in data.win: 0 template, 1 player red, 3 afterimage, 8 hit)
static void test_shade(void) {
    printf("selftest shade:\n");
    if (G.nshader < 9) { printf("  skipped: no shaders.bin in the pack\n"); return; }
    CHECK(G.shader[0].kind == 1 && G.shader[1].kind == 1 && G.shader[3].kind == 3 && G.shader[8].kind == 2);
    // theme (template: L=250 M=250,0,0 D=5 S=0,126,250 over 256), alpha untouched
    CHECK(shade_eval(0, ABGR(255, 255, 255, 255), 1) == ABGR(249, 249, 249, 255));
    CHECK(shade_eval(0, ABGR(0, 0, 0, 255), 1) == ABGR(5, 5, 5, 255));
    CHECK(shade_eval(0, ABGR(255, 0, 0, 255), 1) == ABGR(249, 0, 0, 255));
    CHECK(shade_eval(0, ABGR(0, 126, 255, 255), 1) == ABGR(0, 126, 249, 255));
    CHECK(shade_eval(0, ABGR(71, 71, 71, 255), 1) == ABGR(5, 5, 5, 255));          // dark grey: black
    CHECK(shade_eval(0, ABGR(138, 210, 71, 255), 1) == ABGR(249, 249, 249, 255));  // green >= 0.8: white
    CHECK(shade_eval(0, ABGR(255, 255, 255, 120), 1) == ABGR(249, 249, 249, 120));
    CHECK(shade_eval(0, ABGR(255, 255, 255, 120), 0) == ABGR(249, 249, 249, 0));    // as an inner shader the alpha is stepped at 0.5
    // player red: white and red become red, blue stays blue, black turns transparent
    CHECK(shade_eval(1, ABGR(255, 255, 255, 255), 0) == ABGR(255, 0, 0, 255));
    CHECK(shade_eval(1, ABGR(0, 126, 255, 255), 0) == ABGR(0, 126, 255, 255));
    CHECK(shade_eval(1, ABGR(0, 0, 0, 255), 0) == ABGR(0, 0, 0, 0));
    // hit: everything at least half opaque turns white, the alpha stays
    CHECK(shade_eval(8, ABGR(255, 0, 0, 255), 0) == ABGR(255, 255, 255, 255));
    CHECK(shade_eval(8, ABGR(255, 0, 0, 128), 0) == ABGR(255, 255, 255, 128));
    CHECK(shade_eval(8, ABGR(255, 0, 0, 106), 0) == ABGR(255, 0, 0, 106));
    // afterimage: opaque red where green >= 0.7 (whatever the texel alpha), else nothing
    CHECK(shade_eval(3, ABGR(255, 255, 255, 255), 0) == ABGR(255, 0, 0, 255));
    CHECK(shade_eval(3, ABGR(255, 255, 255, 1), 0) == ABGR(255, 0, 0, 255));
    CHECK(shade_eval(3, ABGR(0, 126, 255, 255), 0) == 0);
    // states and palettes
    shade_frame_begin(); shade_set(0); shade_set(0);
    CHECK(shade_rgb(0x000000) == 0x050505 && shade_rgb(0xFFFFFF) == 0xF9F9F9 && shade_rgb(0x0000FF) == 0x0000F9);     // GameMaker colours are BGR: 0x0000FF is red
    uint32_t rgb = 0x0000FF; real al = 0.5f; unsigned gen = 7;
    const uint32_t *p = shade_pal(&rgb, &al, &gen);
    CHECK(p != G.pal && rgb == 0xFFFFFF && al == 0.5f && gen != 0 && p[0] == 0);                  // a tint is folded into the table, alpha is left to the GPU
    CHECK(p[3] == ABGR(249, 0, 0, 255));                                                           // palette entry 3 is opaque white; white x red tint = red, then the theme
    shade_set(8);                                                                                  // hit flash inside the theme: white, then the theme's white
    rgb = 0x123456; al = 0.25f; p = shade_pal(&rgb, &al, &gen);
    CHECK(rgb == 0xFFFFFF && al == 1.0f && p[4] == ABGR(249, 249, 249, 255) && p[0] == 0);       // a shader drops the draw colour and alpha
    shade_reset();                                                                                 // ends the hit flash only
    CHECK(shade_rgb(0xFFFFFF) == 0xF9F9F9);
    shade_reset();                                                                                 // the game's reset after its final blit: the rest of the frame is not themed
    CHECK(shade_rgb(0xFFFFFF) == 0xFFFFFF);
    rgb = 0x0000FF; al = 0.5f; p = shade_pal(&rgb, &al, &gen);
    CHECK(p == G.pal && gen == 0 && rgb == 0x0000FF);
    int per = 0, stp = 0;
    shade_set(3); CHECK(shade_stripe(&per, &stp) == 1 && per == 2 && stp == 100); shade_reset(); CHECK(shade_stripe(&per, &stp) == 0);
    shade_set(1);                                                                                  // player red is a draw shader, not a theme: the theme stays off
    CHECK(shade_rgb(0x000000) == 0x000000); shade_reset();
    shade_frame_begin();
    printf("  %d checks so far\n", checks);
}

static void test_spr(void) {         // DW_SPRINFO="373,379": prints name, size, origin, mask box and frame count of those sprite indexes
    const char *e = getenv("DW_SPRINFO"); if (!e) return;
    char *s = strdup(e);
    for (char *t = strtok(s, ","); t; t = strtok(NULL, ",")) { int i = atoi(t); if (i < 0 || (uint32_t)i >= G.nspr) continue; const SpriteDef *p = &G.spr[i];
        printf("  sprite %d: %.*s  %dx%d origin (%d,%d) mask l%d r%d t%d b%d frames %d\n", i, p->nameLen, p->nameStr, p->w, p->h, p->ox, p->oy, p->ml, p->mr, p->mt, p->mb, p->frames);
        if (getenv("DW_SPRFRAMES")) for (int f = 0; f < p->frames; f++) {         // per frame: the atlas item (trimmed box) and its tiles, with the alpha of each texel (palette entry) row by row
            uint32_t it = (uint32_t)(p->frameItems[f * 4] | (p->frameItems[f * 4 + 1] << 8) | (p->frameItems[f * 4 + 2] << 16) | ((uint32_t)p->frameItems[f * 4 + 3] << 24));
            if (it == 0xFFFFFFFFu || it >= G.nitem) { printf("    frame %d: empty\n", f); continue; }
            const ItemDef *d = &G.item[it];
            printf("    frame %d: item %u  box at (%d,%d) %ux%u  source %ux%u  tiles %u\n", f, it, d->tx, d->ty, d->tw, d->th, d->sw, d->sh, d->count);
            for (int k = 0; k < d->count; k++) {
                const TileDef *t = &G.tile[d->first + k];
                printf("      tile page %u u %u v %u  %ux%u  at (%u,%u) in the item\n", t->page, t->u, t->v, t->w, t->h, t->dx, t->dy);
                for (int y = 0; y < t->h && y < 12; y++) { printf("        row %d:", y); for (int x = 0; x < t->w && x < 8; x++) { uint8_t px = G.pages[(size_t)t->page * 512 * 512 + (size_t)(t->v + y) * 512 + t->u + x]; printf(" %02x/%08x", px, G.pal[px]); } printf("\n"); }
            }
        }
    }
    free(s);
}

static void test_natives(void) {      // static room tiles (tile_add / tile_layer_find), scrInView, scrOutofview and the find_event cache
    printf("selftest natives:\n");
    int n0 = draw_tile_count();
    Value id = ncall("tile_add_native", NULL, NULL, 8, (double[]){ 739, 48, 48, 16, 16, 392, 592, 100 });
    CHECK((int)v_num(id) >= 1 && draw_tile_count() == n0 + 1);
    CHECK(v_truthy(ncall("tile_layer_find_native", NULL, NULL, 3, (double[]){ 100, 400, 600 })));        // inside the tile (x 392..408, y 592..608)
    CHECK(!v_truthy(ncall("tile_layer_find_native", NULL, NULL, 3, (double[]){ 100, 408, 600 })));       // just right of it
    CHECK(!v_truthy(ncall("tile_layer_find_native", NULL, NULL, 3, (double[]){ 100, 400, 591 })));       // just above it
    CHECK(!v_truthy(ncall("tile_layer_find_native", NULL, NULL, 3, (double[]){ 99, 400, 600 })));        // another depth
    CHECK(v_num(ncall("tile_layer_find_native", NULL, NULL, 3, (double[]){ 100, 0, 0 })) < 0);           // "none" is -1 like the original script

    real vx = draw_cam_get(0, 0), vy = draw_cam_get(0, 1), vw = draw_cam_get(0, 2), vh = draw_cam_get(0, 3);
    int ow = find_obj("objWall_n"); Inst *w = inst_create(ow, vx + vw / 2, vy + vh / 2, 0, 0);
    CHECK(v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 0, 0, 0 })));
    CHECK(!v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ vw, 0, 0 })));                    // side margin eats the whole width
    CHECK(!v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 0, vh, 0 })));                    // top margin eats the whole height
    w->x = vx - 1; CHECK(!v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 0, 0, 0 })));
    w->x = vx + 1; CHECK(v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 0, 0, 0 })));
    CHECK(!v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 2, 0, 0 })));                     // x = vx + 1 is inside a margin of 2
    w->x = vx + vw / 2; w->y = vy + vh + 50;
    CHECK(!v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 0, 0, 0 })));
    CHECK(v_truthy(ncall("scrInView_native", w, NULL, 3, (double[]){ 0, 0, 100 })));                    // bottom margin extends the view downwards

    int rmMain = find_room("rmMain"), keep = W.room;
    w->y = vy - 200; ncall("scrOutofview_native", w, NULL, 0, NULL); CHECK(w->dead == 0);               // the game only destroys in rmMain
    W.room = rmMain;
    w->y = vy + 100;  ncall("scrOutofview_native", w, NULL, 0, NULL); CHECK(w->dead == 0);
    w->y = vy - 100;  ncall("scrOutofview_native", w, NULL, 0, NULL); CHECK(w->dead == 0);               // above the view by less than 160
    w->y = vy + 3100; ncall("scrOutofview_native", w, NULL, 0, NULL); CHECK(w->dead == 1);               // far below: destroyed
    Inst *u = inst_create(ow, 0, vy - 200, 0, 0); ncall("scrOutofview_native", u, NULL, 0, NULL); CHECK(u->dead == 1);   // far above
    W.room = keep; world_cleanup();

    // the find_event cache must keep giving the same answers on repeated lookups, also for events that do not exist
    for (int pass = 0; pass < 2; pass++) {
        int def = -2, c = find_event(ow, 3, 2, &def);       // Step_2 (End Step)
        CHECK(c >= 0 && def == ow);
        def = -2; CHECK(find_event(ow, 3, 99, &def) < 0 && def == -2);
        CHECK(find_event(-1, 3, 2, NULL) < 0 && find_event((int)G.nobj + 5, 3, 2, NULL) < 0);
    }
    draw_room_start(); CHECK(draw_tile_count() == 0);                                                    // tiles belong to the room
}

// achievements (trophy.c): run on its own (DW_SELFTEST=trophy), the other suites run with DW_NOTROPHY=1 because the extra objTrophy instance sits inside their regions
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
    CHECK(gval("g_trophyUnlocked") == (16 | 32));                        // the game's own script call goes the same way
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
    if (strstr(which, "trophy")) test_trophy();
    if (strstr(which, "cull")) test_cull();
    if (strstr(which, "ds")) test_ds();
    if (strstr(which, "natives")) test_natives();
    if (strstr(which, "shade")) test_shade();
    if (strstr(which, "spr")) test_spr();
    printf("selftest: %d checks, %d failed\n", checks, fails);
    return fails;
}
