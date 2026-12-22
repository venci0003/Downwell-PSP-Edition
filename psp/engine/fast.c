// fast.c - native fast paths for the hottest GML events. A profile of a scripted play-through (6000 frames, sideways + low spec) showed three code entries making up two thirds of all VM work:
//   objWall_n Step_2 (1198 VM ops per frame), objWall_n Draw_0 (1083), objPlayer_n Alarm_7 (600). Every active wall block runs both of its events on every frame, and the player's afterimage history is shifted on every frame.
// A fast path does EXACTLY what the GML does in the cases it takes and returns 0 for everything else (the VM then runs the real code), so the game state is identical with and without them
// (the Linux harness checks that: DW_NOFAST=1 turns them off). run_event (world.c) asks dw_fast[code] before it starts the VM.
#include "dw.h"

EvFast *dw_fast = NULL;                  // per code entry (index = code id), NULL = no fast path
int dw_fast_off = 0;                     // set before world_init to run everything through the VM (A/B checks)
unsigned dw_fast_hit[8], dw_fast_miss[8]; int dw_fast_patched = 0;      // dw_fast_patched: gem bar loops turned into hooks

void dw_draw_self(Inst *i);                                   // draw.c: what draw_self() does for instance i
void dw_draw_sprite(int spr, real sub, real x, real y);       // draw.c: what draw_sprite(spr, sub, x, y) does with the current draw state
int dw_draw_sprite_span(int spr, real sub, real xc, real y, int cnt);   // draw.c: a run of overlapping opaque draws as one stretched quad (0 = cannot)

static int vkey(const char *name) {
    for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), name)) return G.vars[i].name;
    return -1;
}
static inline real rabs(real v) { return v < 0 ? -v : v; }

// ---------------------------------------------------------------- objWall_n
static int K_checked, K_area, K_light[4];

// Step_2: `if (global.area == 5) scrOutofview(); if (checked == 1) {...} if (!checked) {...}`. A wall that has been checked once and settled (checked == 2) outside area 5 does nothing at all:
// that is the case for every wall on every frame except the first two.
static int wall_step2(Inst *i) {
    Value *c = vm_find(&i->vars, K_checked);
    if (!c || c->t != T_REAL || c->u.r != 2) { dw_fast_miss[0]++; return 0; }
    Value *a = vm_find(&W.globals, K_area);
    if (!a || a->t != T_REAL || rabs(a->u.r - 5) < 0.00001f) { dw_fast_miss[0]++; return 0; }
    dw_fast_hit[0]++;
    return 1;
}

// Draw_0: `draw_self(); if (image_index == 15) { if (lightUpLeft) draw_sprite(sprite_index, 25, x, y); if (lightUpRight) ... 24; lightDownLeft ... 21; lightDownRight ... 20 }`
static int wall_draw0(Inst *i) {
    if (dw_dry) { dw_fast_hit[1]++; return 1; }          // nothing but drawing in this event
    dw_draw_self(i);
    if (rabs(i->image_index - 15) < 0.00001f) {
        static const int frame[4] = { 25, 24, 21, 20 };
        for (int k = 0; k < 4; k++) {
            Value *v = vm_find(&i->vars, K_light[k]);
            if (v && v_truthy(*v)) dw_draw_sprite(i->sprite, (real)frame[k], i->x, i->y);
        }
    }
    dw_fast_hit[1]++;
    return 1;
}

// ---------------------------------------------------------------- objPlayer_n Alarm_7 (afterimage history)
static int K_aiOn, K_aiNum, K_aiInterval, K_ai, K_i;
// if (afterImageOn) { for (i = afterImageNumber; i >= 1; i -= 1) { afterImage[i][0..4] = afterImage[i - 1][0..4]; } afterImage[0][0..4] = sprite_index, image_index, image_xscale, x, y; alarm[7] = afterImageInterval; }
// Taken only for the usual layout: a 9 x 5 nested array of reals that nothing else shares; anything else runs the GML.
static int player_alarm7(Inst *self) {
    Value *on = vm_find(&self->vars, K_aiOn);
    if (!on || on->t != T_REAL) { dw_fast_miss[2]++; return 0; }
    if (!v_truthy(*on)) { dw_fast_hit[2]++; return 1; }
    Value *num = vm_find(&self->vars, K_aiNum), *itv = vm_find(&self->vars, K_aiInterval), *ai = vm_find(&self->vars, K_ai);
    if (!num || num->t != T_REAL || !itv || itv->t != T_REAL || !ai || ai->t != T_ARR) { dw_fast_miss[2]++; return 0; }
    int n = (int)num->u.r;
    DwArr *a = ai->u.a;
    if ((real)n != num->u.r || n < 1 || n > 16 || a->rc != 1 || a->len <= n) { dw_fast_miss[2]++; return 0; }
    for (int r = 0; r <= n; r++) {
        const Value *row = &a->v[r];
        if (row->t != T_ARR || row->u.a->rc != 1 || row->u.a->len < 5) { dw_fast_miss[2]++; return 0; }
        for (int k = 0; k < 5; k++) if (row->u.a->v[k].t != T_REAL) { dw_fast_miss[2]++; return 0; }
    }
    for (int r = n; r >= 1; r--) {
        Value *dst = a->v[r].u.a->v, *src = a->v[r - 1].u.a->v;
        for (int k = 0; k < 5; k++) dst[k].u.r = src[k].u.r;
    }
    Value *h = a->v[0].u.a->v;
    h[0].u.r = (real)self->sprite; h[1].u.r = self->image_index; h[2].u.r = self->image_xscale; h[3].u.r = self->x; h[4].u.r = self->y;
    Value *iv = vm_slot(&self->vars, K_i); v_free(*iv); *iv = v_real(0);         // the loop variable is an instance variable and ends at 0
    self->alarm[7] = (int)itv->u.r;
    dw_fast_hit[2]++;
    return 1;
}


// ---------------------------------------------------------------- scrDrawHud: the gem streak bar
// Two loops of the form  for (i = 0; i <= gemLine; i += 1) { draw_sprite(sprGemBar, F, gemStreakDrawx + i, Y); draw_sprite(sprGemBar, F, gemStreakDrawx - i, Y); }  (Y = gemStreakDrawy - 1 for the full bar,
// gemStreakDrawy for the filling one) cost about 32 VM operations and two quads per step, up to 60 steps: the largest single cost of the HUD. fast_init patches the first instruction of each loop (`pushi 0`)
// into the hook opcode 0xF0; the hook draws the bar as one quad (dw_draw_sprite_span) and leaves `i` where the loop would have, or declines (the VM then runs the loop as it always did).
static int K_gemLine, K_gsx, K_gsy;
static int gembar_hook(Frame *f, const Ins *in) {
    Inst *self = f->self; if (!self) return 0;
    Value *gl = vm_find(&self->vars, K_gemLine), *gx = vm_find(&self->vars, K_gsx), *gy = vm_find(&self->vars, K_gsy);
    if (!gl || gl->t != T_REAL || !gx || gx->t != T_REAL || !gy || gy->t != T_REAL) { dw_fast_miss[3]++; return 0; }
    real L = gl->u.r; int cnt = 0;
    while (cnt < 512 && ((real)cnt < L || rabs((real)cnt - L) < 0.00001f)) cnt++;      // the loop test i <= gemLine, with the VM's own comparison
    real Y = (in->x & 1) ? gy->u.r - 1 : gy->u.r;
    if (!dw_draw_sprite_span(in->ref, (real)in->inst, gx->u.r, Y, cnt)) { dw_fast_miss[3]++; return 0; }
    Value *iv = vm_slot(&self->vars, K_i); v_free(*iv); *iv = v_real((real)cnt);          // the loop variable ends one past the last step
#ifndef __PSP__
    { static int lg = -1; if (lg < 0) lg = getenv("DW_GEMLOG") != NULL; if (lg) fprintf(stderr, "[gembar] frame %d: %d steps (variant %d)\n", W.frame, cnt, in->x & 1); }
#endif
    dw_fast_hit[3]++;
    return 1;
}
static int var_is(const Ins *p, int key) { return p->a >= 0 && (uint32_t)p->a < G.nvar && G.vars[p->a].name == key; }
static int calls_draw_sprite(const Ins *p) { return p->op == 0xD9 && p->b == 4 && p->a >= 0 && (uint32_t)p->a < G.nfunc && !strcmp(str_at(G.funcName[p->a]), "draw_sprite"); }
// Does the code at p (instruction index base) match the gem bar loop? shape 0: y - 1 variant (35 instructions), 1: plain y (31 instructions)
static int gembar_shape(const Ins *p, int base, int shape, int *frame, int *spr, int *exitpc) {
    int len = shape == 0 ? 35 : 31;
    if (!(p[0].op == 0x84 && p[0].a == 0 && p[1].op == 0x45 && var_is(&p[1], K_i) && p[2].op == 0xC0 && var_is(&p[2], K_i) && p[3].op == 0xC0 && var_is(&p[3], K_gemLine) &&
          p[4].op == 0x15 && p[4].x == 2 && p[5].op == 0xB8 && p[5].a == base + len)) return 0;
    int o = shape == 0 ? 10 : 8;                                         // offset of `push i` inside the first draw's argument list
    // first draw
    if (shape == 0) { if (!(p[6].op == 0xC0 && var_is(&p[6], K_gsy) && p[7].op == 0x84 && p[7].a == 1 && p[8].op == 0x0D && p[9].op == 0xC0 && var_is(&p[9], K_gsx))) return 0; }
    else            { if (!(p[6].op == 0xC0 && var_is(&p[6], K_gsy) && p[7].op == 0xC0 && var_is(&p[7], K_gsx))) return 0; }
    if (!(p[o].op == 0xC0 && var_is(&p[o], K_i) && p[o + 1].op == 0x0C && p[o + 2].op == 0x84 && p[o + 3].op == 0x07 && p[o + 4].op == 0x84 && p[o + 5].op == 0x07 && calls_draw_sprite(&p[o + 6]) && p[o + 7].op == 0x9E)) return 0;
    int F = p[o + 2].a, S = p[o + 4].a;
    // second draw (x - i), the loop increment and the branch back
    int q = o + 8;
    if (shape == 0) { if (!(p[q].op == 0xC0 && var_is(&p[q], K_gsy) && p[q + 1].op == 0x84 && p[q + 1].a == 1 && p[q + 2].op == 0x0D && p[q + 3].op == 0xC0 && var_is(&p[q + 3], K_gsx) && p[q + 4].op == 0xC0 && var_is(&p[q + 4], K_i) && p[q + 5].op == 0x0D)) return 0; q += 6; }
    else            { if (!(p[q].op == 0xC0 && var_is(&p[q], K_gsy) && p[q + 1].op == 0xC0 && var_is(&p[q + 1], K_gsx) && p[q + 2].op == 0xC0 && var_is(&p[q + 2], K_i) && p[q + 3].op == 0x0D)) return 0; q += 4; }
    if (!(p[q].op == 0x84 && p[q].a == F && p[q + 1].op == 0x07 && p[q + 2].op == 0x84 && p[q + 2].a == S && p[q + 3].op == 0x07 && calls_draw_sprite(&p[q + 4]) && p[q + 5].op == 0x9E)) return 0;
    q += 6;
    if (!(p[q].op == 0xC0 && var_is(&p[q], K_i) && p[q + 1].op == 0x84 && p[q + 1].a == 1 && p[q + 2].op == 0x0C && p[q + 3].op == 0x45 && var_is(&p[q + 3], K_i) && p[q + 4].op == 0xB6 && p[q + 4].a == base + 2 && q + 5 == len)) return 0;
    if (F < 0 || F > 32767 || S < 0 || S > 65535 || (uint32_t)S >= G.nspr) return 0;
    *frame = F; *spr = S; *exitpc = base + len;
    return 1;
}
static int patch_gembar(const char *codeName) {
    int ci = find_code(codeName); if (ci < 0 || (uint32_t)ci >= G.ncode) return 0;
    const CodeEnt *ce = &G.code[ci]; Ins *code = (Ins *)(G.ins + ce->first); int n = 0;
    for (int base = 0; base + 36 < ce->count; base++) {
        for (int shape = 0; shape < 2; shape++) {
            int F, S, ex;
            if (!gembar_shape(code + base, base, shape, &F, &S, &ex)) continue;
            Ins *q = &code[base]; q->op = 0xF0; q->t1 = q->t2 = 0; q->x = (uint8_t)(shape == 0); q->inst = (int16_t)F; q->ref = (uint16_t)S; q->a = 0; q->b = ex; n++;
            break;
        }
    }
    return n;
}
// ---------------------------------------------------------------- objCurrency Draw_0 (every gem, every drawn frame)
// `if (size == 0) { sprite_index = sprGemS; if (mask_index != sprite_index) mask_index = sprite_index; } else if (size == 1) { sprite_index = sprGemM; (same) } if (!dflash) drawFx();`
// and drawFx() is `if (!global.death && !global.lowSpec) { <draw into the effects surface> } else draw_self();`. Taken only in low-spec mode (or when dead), where drawFx is draw_self();
// the effects-surface path (full spec) always runs the GML. The sprite / mask assignments happen on dry frames too, exactly as in the GML.
static int K_size, K_dflash, K_death, K_lowSpec, gemSprS = -1, gemSprM = -1;
static int gem_draw0(Inst *i) {
    Value *sz = vm_find(&i->vars, K_size), *df = vm_find(&i->vars, K_dflash); real de, lo;
    if (!sz || sz->t != T_REAL || !df || df->t != T_REAL || !vm_global_real(K_death, &de) || !vm_global_real(K_lowSpec, &lo) || !(de >= 0.5f || lo >= 0.5f)) { dw_fast_miss[4]++; return 0; }
    int spr = -1;
    if (rabs(sz->u.r) < 0.00001f) spr = gemSprS; else if (rabs(sz->u.r - 1) < 0.00001f) spr = gemSprM;
    if (spr >= 0) {
        if (i->sprite != spr) geom_dirty(i);
        i->sprite = spr;
        if (!(rabs((real)i->mask - (real)i->sprite) < 0.00001f)) { if (i->mask != i->sprite) geom_dirty(i); i->mask = i->sprite; }
    }
    if (!v_truthy(*df) && !dw_dry) dw_draw_self(i);
    dw_fast_hit[4]++;
    return 1;
}

int dw_dryskip_off = 0; uint8_t *dw_dryskip_code = NULL, *dw_dryskip_fn = NULL;
// Draw events and drawing scripts that are not run on a dry frame (the picture is never shown). They only draw and move their own animation counters, which nothing else reads (checked on the bytecode by build/cull/dryskip_an.pl
// and on the running game by comparing the whole game state with and without the skipping, build/cull/dryskip_ab.sh); the price is that those animations advance once per picture instead of once per step while the game is catching up.
static const char *const dryskip_default[] = { "fn:scrDrawHud", "fn:scrGemmyText", "fn:drawShadedText", "fn:scrDrawBorderTextBlack", "fn:scrDrawBorderTextRed", "fn:timerNumber", "ev:gml_Object_gasWander_Draw_0", "ev:gml_Object_objControlerN_Draw_64", "ev:gml_Object_fxRisingText_Draw_0", "ev:gml_Object_comboRewardText_Draw_0", "ev:gml_Object_objDmgCalcFxEnemy_Draw_0", "ev:gml_Object_objDmgCalcFxPlayer_Draw_0", NULL };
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

static void reg(const char *code, EvFast fn) {
    int ci = find_code(code);
    if (ci >= 0 && (uint32_t)ci < G.ncode) dw_fast[ci] = fn;
}
void fast_init(void) {
    dw_fast = NULL;
    dw_dryskip_init();
    if (dw_fast_off) return;
    dw_fast = (EvFast *)calloc(G.ncode + 1, sizeof(EvFast));
    if (!dw_fast) return;
    K_checked = vkey("checked"); K_area = vkey("area");
    K_light[0] = vkey("lightUpLeft"); K_light[1] = vkey("lightUpRight"); K_light[2] = vkey("lightDownLeft"); K_light[3] = vkey("lightDownRight");
    K_aiOn = vkey("afterImageOn"); K_aiNum = vkey("afterImageNumber"); K_aiInterval = vkey("afterImageInterval"); K_ai = vkey("afterImage"); K_i = vkey("i");
    if (K_checked >= 0 && K_area >= 0) reg("gml_Object_objWall_n_Step_2", wall_step2);
    if (K_light[0] >= 0 && K_light[1] >= 0 && K_light[2] >= 0 && K_light[3] >= 0) reg("gml_Object_objWall_n_Draw_0", wall_draw0);
    if (K_aiOn >= 0 && K_aiNum >= 0 && K_aiInterval >= 0 && K_ai >= 0 && K_i >= 0) reg("gml_Object_objPlayer_n_Alarm_7", player_alarm7);
    if (dw_gem_init()) reg("gml_Object_objCurrency_Step_0", dw_gem_step);
    if (dw_misc_init()) { reg("gml_Object_Chain_Step_0", dw_chain_step); reg("gml_Object_Chain_Draw_0", dw_chain_draw); reg("gml_Object_spikeTrap_Step_0", dw_spike_step); }
    if (dw_torch_init()) { reg("gml_Object_TorchFire_Step_0", dw_torch_step); reg("gml_Object_TorchFire_Draw_0", dw_torch_draw); }
    K_size = vkey("size"); K_dflash = vkey("dflash"); K_death = vkey("death"); K_lowSpec = vkey("lowSpec"); gemSprS = find_sprite("sprGemS"); gemSprM = find_sprite("sprGemM");
    if (K_size >= 0 && K_dflash >= 0 && K_death >= 0 && K_lowSpec >= 0 && gemSprS == 133 && gemSprM == 134) reg("gml_Object_objCurrency_Draw_0", gem_draw0);
    K_gemLine = vkey("gemLine"); K_gsx = vkey("gemStreakDrawx"); K_gsy = vkey("gemStreakDrawy");
    if (K_gemLine >= 0 && K_gsx >= 0 && K_gsy >= 0 && K_i >= 0) { dw_vm_hook[0] = gembar_hook; dw_fast_patched = patch_gembar("gml_GlobalScript_scrDrawHud"); if (!dw_fast_patched) dw_vm_hook[0] = NULL; }
}
#ifdef DW_PROFILE
extern unsigned dw_gem_cov[10];
#endif
void fast_report(void) {
#ifdef DW_PROFILE
    printf("gem step branches: stuck-probe %u destroyed %u timestopped %u thin-bounce %u floor-bounce %u wall-bounce-x %u became-attracted %u attracted-steps %u water %u sounds %u\n", dw_gem_cov[0], dw_gem_cov[1], dw_gem_cov[2], dw_gem_cov[3], dw_gem_cov[4], dw_gem_cov[9], dw_gem_cov[5], dw_gem_cov[6], dw_gem_cov[7], dw_gem_cov[8]);
#endif
    printf("fast paths: wall Step_2 %u taken / %u to the VM, wall Draw_0 %u taken, afterimage Alarm_7 %u taken / %u to the VM, gem bar loops patched %d: %u as one quad / %u to the VM, gem Step_0 %u native / %u to the VM, gem Draw_0 %u native / %u to the VM, torch Step %u native / %u to the VM, torch Draw %u native / %u to the VM, chain Step %u/%u Draw %u/%u, spike Step %u/%u (native/to the VM)\n", dw_fast_hit[0], dw_fast_miss[0], dw_fast_hit[1], dw_fast_hit[2], dw_fast_miss[2], dw_fast_patched, dw_fast_hit[3], dw_fast_miss[3], dw_gem_hit, dw_gem_miss, dw_fast_hit[4], dw_fast_miss[4], dw_tf_hit[0], dw_tf_miss[0], dw_tf_hit[1], dw_tf_miss[1], dw_ms_hit[0], dw_ms_miss[0], dw_ms_hit[1], dw_ms_miss[1], dw_ms_hit[2], dw_ms_miss[2]);
}
