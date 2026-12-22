// test_linux.c - headless harness: boots the game from the converted pack and runs frames, then reports problems.
#include "dw.h"
#include "gfx.h"
#include <time.h>
extern long dw_ops_draw;
extern long vm_budget, vm_ops;
extern int vm_check_balance;
extern int dw_trace_text;
extern uint32_t dw_fixed_seed;
extern unsigned dw_dbg;
extern void vm_override_global(const char *name, real v);
int selftest_run(const char *which);

// Hash of the whole game state (every instance's built-in fields and variables, the room, the instance count): two runs that did the same game work give the same value. Printed with every state line.
static uint64_t h64(uint64_t h, uint64_t v) { h ^= v; h *= 1099511628211ULL; return h; }
static uint64_t hash_val(uint64_t h, const Value *v, int depth) {
    h = h64(h, v->t);
    switch (v->t) {
    case T_REAL: { double d = (double)v->u.r; uint64_t b; memcpy(&b, &d, 8); return h64(h, b); }
    case T_STR: for (int k = 0; k < v->u.s->len; k++) h = h64(h, (unsigned char)v->u.s->s[k]); return h;
    case T_ARR: case T_ARRW: if (depth < 4 && v->u.a) { h = h64(h, (uint64_t)v->u.a->len); for (int k = 0; k < v->u.a->len; k++) h = hash_val(h, &v->u.a->v[k], depth + 1); } return h;
    case T_FUNC: return h64(h64(h, (uint64_t)v->u.f.fn), (uint64_t)v->u.f.inst);
    }
    return h;
}
static uint8_t *hskip;      // DW_HASHSKIP=name,name,...: variables left out of the hash (the private animation state of whatever an A/B run skips on purpose)
static uint64_t hash_vars(const VarMap *m) {      // order of the slots does not matter
    uint64_t sum = 0;
    for (int s = 0; s < m->cap; s++) if (m->s[s].key != -1 && !(hskip && hskip[m->s[s].key])) sum += hash_val(h64(1469598103934665603ULL, (uint64_t)(uint32_t)m->s[s].key), &m->s[s].v, 0);
    return sum;
}
static uint64_t world_hash(void) {
    uint64_t h = 1469598103934665603ULL;
    h = h64(h, (uint64_t)W.room); h = h64(h, (uint64_t)W.ninst); h = h64(h, (uint64_t)W.nextId); h = h64(h, hash_vars(&W.globals));
    for (int k = 0; k < W.ninst; k++) {
        const Inst *i = W.inst[k];
        h = h64(h, (uint64_t)i->id); h = h64(h, (uint64_t)(uint32_t)i->obj); h = h64(h, i->dead);
        const real fl[] = { i->x, i->y, i->hspeed, i->vspeed, i->speed, i->direction, i->image_index, i->image_speed, i->image_xscale, i->image_yscale, i->image_angle, i->image_alpha, i->depth };
        for (size_t q = 0; q < sizeof fl / sizeof fl[0]; q++) { double d = (double)fl[q]; uint64_t b; memcpy(&b, &d, 8); h = h64(h, b); }
        h = h64(h, (uint64_t)(uint32_t)i->sprite); for (int a = 0; a < 12; a++) h = h64(h, (uint64_t)(uint32_t)i->alarm[a]);
        h = h64(h, hash_vars(&i->vars));
    }
    return h;
}

static uint64_t probe_hard(void) { return world_hash() ^ ((uint64_t)dw_rng_state() * 0x9E3779B97F4A7C15ULL); }
static uint64_t probe_soft(void) { return dw_draw_state_hash(); }
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *dir = argc > 1 ? argv[1] : "pack";
    int frames = argc > 2 ? atoi(argv[2]) : 60;
    int draw = argc > 3 ? atoi(argv[3]) : 0;
    if (getenv("DW_ROT")) dw_controls_file = "controls_side.bin";      // sideways play (see below) uses its own controls picture
    if (getenv("DW_CTLHIDE") && *getenv("DW_CTLHIDE") == '1') dw_ctl_hide = 1;                // boot screens already shown (PSP main.c): the game's own controls screen is skipped
    if (getenv("DW_NOIDX") && *getenv("DW_NOIDX") == '1') dw_idx_off = 1;                   // A/B check: collision queries always scan every instance
    if (getenv("DW_IDXCHECK") && *getenv("DW_IDXCHECK") == '1') dw_idx_check = 1;           // every index-served query is repeated as a scan and the answers compared
    if (getenv("DW_NODRYSKIP") && *getenv("DW_NODRYSKIP") == '1') dw_dryskip_off = 1;       // A/B check: the Draw events run in full on dry frames too
    { extern int dw_trophy_on; if (getenv("DW_NOTROPHY") && *getenv("DW_NOTROPHY") == '1') dw_trophy_on = 0; }      // trophy.c off
    if (getenv("DW_NOFAST") && *getenv("DW_NOFAST") == '1') dw_fast_off = 1;                 // A/B check: every event through the VM
    if (pack_load(dir) != 0) { fprintf(stderr, "failed to load pack from %s\n", dir); return 1; }
    audio_init(dir);
    const char *aout = getenv("DW_AUDIO_OUT");             // write the mixed audio of the whole run to this WAV file
    int16_t *abuf = NULL; size_t acap = 0, alen = 0;
    int sc = getenv("DW_SCALE") ? atoi(getenv("DW_SCALE")) : 1; if (sc < 1) sc = 1;
    int pspmode = getenv("DW_PSPMODE") != NULL;      // emulate the PSP configuration: 480x272 screen, 272 px view, compact HUD
    if (sc < 1) sc = 1;
    if (pspmode && getenv("DW_ROT")) {                // sideways play: the engine's view of the PSP, a portrait 272 x 480 screen (the real backend turns it into the 480 x 272 framebuffer; this one just draws it as it is)
        gfx_init(272 * sc, 480 * sc); draw_configure(272 * sc, 480 * sc, (real)(1.7 * sc)); vm_override_global("g_cameraHeight", (int)(480.0f / 1.7f));
        vm_override_global("disp4x3", 0); if (!((getenv("DW_DBG") ? atoi(getenv("DW_DBG")) : 0) & 32)) dw_hud_numbers_only();
    }
    else if (pspmode) { gfx_init(480 * sc, 272 * sc); { double vs = getenv("DW_VSCALE") ? atof(getenv("DW_VSCALE")) : 1.0; draw_configure(480 * sc, 272 * sc, (real)(sc * vs)); vm_override_global("g_cameraHeight", (int)(272.0 / vs)); }      /* DW_VSCALE=1.5: the PSP build default, a 240 px wide view that is 181 game px tall */ vm_override_global("disp4x3", 0); if (!((getenv("DW_DBG") ? atoi(getenv("DW_DBG")) : 0) & 32)) dw_hud_numbers_only(); }
    else { gfx_init(160 * sc, 284 * sc); draw_configure(160 * sc, 284 * sc, sc); }
    if (pspmode && !(getenv("DW_LOWSPEC") && atoi(getenv("DW_LOWSPEC")) == 0)) vm_override_global("lowSpec", 1);      // the PSP build runs the game's low-spec mode by default (lowspec.cfg = 0 turns it off; here DW_LOWSPEC=0)
    printf("pack: %u strings, %u vars, %u funcs, %u code entries, %u instrs, %u objects, %u rooms, %u sprites\n",
           G.nstr, G.nvar, G.nfunc, G.ncode, G.ninstr, G.nobj, G.nroom, G.nspr);
    if (getenv("DW_VIEWS")) {
        for (uint32_t r = 0; r < G.nroom; r++) {
            RoomDef *rd = &G.room[r];
            printf("room %s %ux%u bg=%06x drawbg=%d\n", str_at(rd->name), rd->w, rd->h, rd->bgcolor, rd->drawbg);
            for (int v = 0; v < 8; v++) if (rd->view[v].enabled) { ViewDef *w = &rd->view[v]; printf("  view%d v=(%d,%d,%d,%d) port=(%d,%d,%d,%d) border=(%d,%d) speed=(%d,%d) follow=%s\n", v, w->vx, w->vy, w->vw, w->vh, w->px, w->py, w->pw, w->ph, w->bx, w->by, w->sx, w->sy, w->follow >= 0 ? str_at(G.obj[w->follow].name) : "none"); }
            for (uint32_t l = 0; l < rd->nlayer; l++) printf("  layer %s type=%d depth=%d vis=%d\n", str_at(rd->layer[l].name), rd->layer[l].type, rd->layer[l].depth, rd->layer[l].visible);
        }
        return 0;
    }
    if (getenv("DW_STATS")) {
        int cnt[4] = {0}; for (uint32_t s = 0; s < G.nspr; s++) { if (G.spr[s].sepmask < 4) cnt[G.spr[s].sepmask]++; if (G.spr[s].sepmask == 1) printf("precise: %.*s (%d masks)\n", G.spr[s].nameLen, G.spr[s].nameStr, G.spr[s].nmask); }
        printf("sepmask counts: rect=%d precise=%d rotated=%d\n", cnt[0], cnt[1], cnt[2]);
        for (uint32_t f = 0; f < G.nfont; f++) printf("font %u %s em=%.1f lineh=%d glyphs=%d item=%d\n", f, str_at(G.font[f].name), G.font[f].em, G.font[f].lineh, G.font[f].nglyph, G.font[f].item);
        int ds[256] = {0}; int cev = 0; for (uint32_t o = 0; o < G.nobj; o++) for (int e = 0; e < G.obj[o].nev; e++) { if (G.obj[o].ev[e].type == 8 && G.obj[o].ev[e].sub < 256) ds[G.obj[o].ev[e].sub]++; if (G.obj[o].ev[e].type == 4) cev++; }
        printf("draw event subs:"); for (int k = 0; k < 256; k++) if (ds[k]) printf(" %d(x%d)", k, ds[k]); printf("\ncollision events: %d\n", cev);
        return 0;
    }
    if (getenv("DW_OBJINFO")) {          // DW_OBJINFO=<object name>: its parent chain, sprite, mask, solid flag and event list, then exit
        int oi = find_obj(getenv("DW_OBJINFO")); if (oi < 0) { printf("no such object\n"); return 1; }
        for (int o = oi, g = 0; o >= 0 && (uint32_t)o < G.nobj && g < 16; o = G.obj[o].parent, g++) {
            const ObjDef *od = &G.obj[o];
            printf("object %d %s: sprite=%d mask=%d solid=%d parent=%d events:", o, str_at(od->name), od->sprite, od->mask, od->solid, od->parent);
            for (int e = 0; e < od->nev; e++) printf(" %d/%d", od->ev[e].type, od->ev[e].sub);
            printf("\n");
        }
        return 0;
    }
    if (getenv("DW_SPRINFO")) {          // DW_SPRINFO=<sprite name>: print its size, origin and collision mask box, then exit
        if (!strncmp(getenv("DW_SPRINFO"), "inroom:", 7)) {      // which rooms have an instance of the object (by name) placed in them
            int ob = find_obj(getenv("DW_SPRINFO") + 7);
            for (uint32_t r = 0; r < G.nroom; r++) for (uint32_t k = 0; k < G.room[r].ninst; k++) if (G.room[r].inst[k].obj == ob) printf("ROOMINST %s x=%d y=%d\n", str_at(G.room[r].name), G.room[r].inst[k].x, G.room[r].inst[k].y);
            return 0; }
        if (!strcmp(getenv("DW_SPRINFO"), "users0")) {      // who uses the image-less sprites: objects with one as sprite/mask, and code that assigns one
            for (uint32_t o = 0; o < G.nobj; o++) { int sp = G.obj[o].sprite, mk = G.obj[o].mask; if ((sp >= 0 && G.spr[sp].frames <= 0) || (mk >= 0 && G.spr[mk].frames <= 0)) printf("object %s sprite=%d mask=%d\n", str_at(G.obj[o].name), sp, mk); }
            for (uint32_t ci = 0; ci < G.ncode; ci++) { const CodeEnt *ce = &G.code[ci]; const Ins *p = G.ins + ce->first;
                for (int k = 0; k + 1 < ce->count; k++) if (p[k].op == 0x84 && p[k].a >= 0 && (uint32_t)p[k].a < G.nspr && G.spr[p[k].a].frames <= 0) { for (int q = k + 1; q < k + 4 && q < ce->count; q++) if (p[q].op == 0x45 && p[q].a >= 0) { printf("code %s: pushi %d -> pop %s\n", str_at(ce->name), p[k].a, str_at(G.vars[p[q].a].name)); break; } } }
            return 0; }
        if (!strcmp(getenv("DW_SPRINFO"), "list0")) { for (uint32_t s = 0; s < G.nspr; s++) if (G.spr[s].frames <= 0) printf("no frames: %d %.*s  w=%d h=%d mask l=%d r=%d t=%d b=%d sepmask=%d\n", (int)s, G.spr[s].nameLen, G.spr[s].nameStr, G.spr[s].w, G.spr[s].h, G.spr[s].ml, G.spr[s].mr, G.spr[s].mt, G.spr[s].mb, G.spr[s].sepmask); return 0; }
        int si = find_sprite(getenv("DW_SPRINFO")); if (si < 0) { printf("no such sprite\n"); return 1; }
        const SpriteDef *sp = &G.spr[si];
        printf("sprite %d %s: w=%d h=%d origin=(%d,%d) mask l=%d r=%d t=%d b=%d sepmask=%d nmask=%d frames=%d\n", si, getenv("DW_SPRINFO"), sp->w, sp->h, sp->ox, sp->oy, sp->ml, sp->mr, sp->mt, sp->mb, sp->sepmask, sp->nmask, sp->frames);
        return 0;
    }
    if (getenv("DW_DISASM") && *getenv("DW_DISASM")) {          // DW_DISASM=<code entry name>: print its instructions (symbolic) and exit
        int ci = find_code(getenv("DW_DISASM")); if (ci < 0) { printf("no such code entry\n"); return 1; }
        const CodeEnt *ce = &G.code[ci]; const Ins *b = G.ins + ce->first;
        for (int k = 0; k < ce->count; k++) {
            const Ins *in = &b[k]; char extra[160] = "";
            if (in->op == 0xD9) snprintf(extra, sizeof extra, "call %s(%d)", in->a >= 0 && (uint32_t)in->a < G.nfunc ? str_at(G.funcName[in->a]) : "?", in->b);
            else if ((in->op >= 0xC0 && in->op <= 0xC3) && in->t1 == 5 && in->a >= 0 && (uint32_t)in->a < G.nvar) snprintf(extra, sizeof extra, "push var %s  scope %d ref %02x", str_at(G.vars[in->a].name), in->inst, in->ref);
            else if (in->op == 0x45 && in->a >= 0 && (uint32_t)in->a < G.nvar) snprintf(extra, sizeof extra, "pop var %s  scope %d ref %02x", str_at(G.vars[in->a].name), in->inst, in->ref);
            else if (in->op >= 0xB6 && in->op <= 0xB8) snprintf(extra, sizeof extra, "branch -> %d", in->a);
            else if (in->op == 0x84) snprintf(extra, sizeof extra, "pushi %d", in->a);
            else if (in->op >= 0xC0 && in->op <= 0xC3 && in->t1 == 6) snprintf(extra, sizeof extra, "push str \"%.40s\"", str_at(in->a));
            else if (in->op >= 0xC0 && in->op <= 0xC3 && in->t1 == 0) { double d; unsigned long long bits = ((unsigned long long)(unsigned)in->b << 32) | (unsigned)in->a; if (in->x == 1) { float fl; memcpy(&fl, &in->a, 4); d = fl; } else memcpy(&d, &bits, 8); snprintf(extra, sizeof extra, "push real %g", d); }
            printf("%4d: op %02x t1 %2d t2 %2d x %2d inst %6d ref %02x a %10d b %10d  %s\n", k, in->op, in->t1, in->t2, in->x, in->inst, in->ref, in->a, in->b, extra);
        }
        return 0;
    }
    if (getenv("DW_AUDIO_SELFTEST")) {                       // "snd,seconds[,pitch]": play that sound alone and write the mix to DW_AUDIO_OUT
        int snd = 0; float secs = 2, pitch = 1; int lp = 0; sscanf(getenv("DW_AUDIO_SELFTEST"), "%d,%f,%f,%d", &snd, &secs, &pitch, &lp);
        extern int audio_test_play(int, float, int);
        int h = audio_test_play(snd, pitch, lp); printf("selftest: play %d -> handle %d\n", snd, h);
        int n = (int)(secs * 44100); int16_t *buf = (int16_t *)malloc((size_t)n * 4); audio_mix(buf, n);
        FILE *wf = fopen(getenv("DW_AUDIO_OUT") ? getenv("DW_AUDIO_OUT") : "selftest.wav", "wb");
        uint32_t dl = (uint32_t)n * 4, rl = 36 + dl, sr = 44100, br = 44100 * 4, sixteen = 16; uint16_t fmt = 1, ch = 2, ba = 4, bits = 16;
        fwrite("RIFF", 1, 4, wf); fwrite(&rl, 4, 1, wf); fwrite("WAVEfmt ", 1, 8, wf); fwrite(&sixteen, 4, 1, wf); fwrite(&fmt, 2, 1, wf); fwrite(&ch, 2, 1, wf);
        fwrite(&sr, 4, 1, wf); fwrite(&br, 4, 1, wf); fwrite(&ba, 2, 1, wf); fwrite(&bits, 2, 1, wf); fwrite("data", 1, 4, wf); fwrite(&dl, 4, 1, wf); fwrite(buf, 4, n, wf); fclose(wf);
        return 0;
    }
    if (getenv("DW_DBG")) dw_dbg = (unsigned)atoi(getenv("DW_DBG"));
    dw_fixed_seed = 12345;
    world_init();
    vm_budget = 400000000L;
    clock_t t0 = clock();
    game_start();
    printf("after start: room=%d (%s) instances=%d errors=%d\n", W.room, W.room >= 0 ? str_at(G.room[W.room].name) : "?", W.ninst, vm_errors);
    if (getenv("DW_SELFTEST")) return selftest_run(getenv("DW_SELFTEST")) ? 1 : 0;      // unit tests of rarely reached engine features (selftest.c)
    int psch[300][3], npress = 0;      // DW_PRESS="frame:button:len,..."  (button = gamepad constant 32769..32784)
    if (getenv("DW_PRESS")) { char *s = strdup(getenv("DW_PRESS")); for (char *t = strtok(s, ","); t && npress < 300; t = strtok(NULL, ",")) { if (sscanf(t, "%d:%d:%d", &psch[npress][0], &psch[npress][1], &psch[npress][2]) == 3) npress++; } }
    int pressLoopFrom = 0, pressLoop = 0; if (getenv("DW_PRESS_LOOP") && *getenv("DW_PRESS_LOOP")) sscanf(getenv("DW_PRESS_LOOP"), "%d,%d", &pressLoopFrom, &pressLoop);
    int themeKey = -1, themeVal = getenv("DW_THEME") ? atoi(getenv("DW_THEME")) : 0;      // DW_THEME=n: force global.shaderType (the colour theme picked in the options) every frame
    if (getenv("DW_THEME")) for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), "shaderType")) themeKey = G.vars[i].name;
    // DW_GLOBALS="name=value,...": game globals forced every frame (e.g. a gem streak, to see the afterimage).  DW_HIT="object:frame": spawn that enemy at that frame and keep it in hit stun (hit flash).
    int ngl = 0, glKey[8]; double glVal[8];
    if (getenv("DW_GLOBALS")) { char *s = strdup(getenv("DW_GLOBALS")); for (char *t = strtok(s, ","); t && ngl < 8; t = strtok(NULL, ",")) { char *eq = strchr(t, '='); if (!eq) continue; *eq = 0;
        for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), t)) { glKey[ngl] = G.vars[i].name; glVal[ngl++] = atof(eq + 1); break; } } }
    int hitObj = -1, hitFrame = 0, hitKey = -1;
    if (getenv("DW_HIT")) { char *s = strdup(getenv("DW_HIT")); char *c = strchr(s, ':'); if (c) { *c = 0; hitFrame = atoi(c + 1); } hitObj = find_obj(s);
        for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), "hitStun")) hitKey = G.vars[i].name; }
    // DW_SIDE="frame:object": at that frame list everything standing outside the well (x < 160 or x > 320) and move the player onto the first instance of that object (to look at a side room).
    int sideFrame = -1, sideObj = -1;
    if (getenv("DW_SIDE")) { char *sd = strdup(getenv("DW_SIDE")); char *c = strchr(sd, ':'); if (c) { *c = 0; sideObj = find_obj(c + 1); } sideFrame = atoi(sd); }
    // DW_CHUNK=frame: at that frame spawn a gem chunk (the destructible gem lump of the side rooms) beside the player and mark it destroyed; 20 frames later print how many gems it made and their total value.
    int chunkFrame = getenv("DW_CHUNK") ? atoi(getenv("DW_CHUNK")) : -1, chunkObj = find_obj("gemChunk"), gemObj = find_obj("objCurrency"), destroyedKey = -1, amountKey = -1, nGemBefore = 0;
    for (uint32_t i = 0; i < G.nvar; i++) { if (!strcmp(str_at(G.vars[i].name), "destroyed")) destroyedKey = G.vars[i].name; if (!strcmp(str_at(G.vars[i].name), "getAmount")) amountKey = G.vars[i].name; }
    if (getenv("DW_HASHSKIP")) { hskip = (uint8_t *)calloc(G.nstr + 1, 1); char *hs = strdup(getenv("DW_HASHSKIP")); for (char *t = strtok(hs, ","); t; t = strtok(NULL, ",")) for (uint32_t k = 0; k < G.nvar; k++) if (!strcmp(str_at(G.vars[k].name), t)) hskip[G.vars[k].name] = 1; }
    if (getenv("DW_DRAWPROBE")) { dw_probe_runs = (uint32_t *)calloc(G.ncode, 4); dw_probe_hardn = (uint32_t *)calloc(G.ncode, 4); dw_probe_softn = (uint32_t *)calloc(G.ncode, 4); dw_probe_hard = probe_hard; dw_probe_soft = probe_soft; }
    if (getenv("DW_VARUSE")) {      // static dump: per code entry the variables it reads (R) and writes (W) as name@scope, and the functions it calls (C)
        for (uint32_t oi = 0; oi < G.nobj; oi++) printf("VO %s\t%s\n", str_at(G.obj[oi].name), G.obj[oi].parent >= 0 ? str_at(G.obj[G.obj[oi].parent].name) : "-");
        for (uint32_t ci = 0; ci < G.ncode; ci++) {
            const CodeEnt *ce = &G.code[ci]; const Ins *p = G.ins + ce->first;
            printf("VU %s\tR", str_at(ce->name));
            for (int k = 0; k < ce->count; k++) if (p[k].op >= 0xC0 && p[k].op <= 0xC3 && p[k].t1 == 5 && p[k].a >= 0) printf(" %s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
            printf("\tW");
            for (int k = 0; k < ce->count; k++) if (p[k].op == 0x45 && p[k].a >= 0) printf(" %s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
            printf("\tC");
            for (int k = 0; k < ce->count; k++) if (p[k].op == 0xD9 && p[k].a >= 0 && (uint32_t)p[k].a < G.nfunc) printf(" %s", str_at(G.funcName[p[k].a]));
            printf("\tS");
            for (int k = 0; k < ce->count; k++) {      // the same accesses in code order: r = read, w = write
                if (p[k].op >= 0xC0 && p[k].op <= 0xC3 && p[k].t1 == 5 && p[k].a >= 0) printf(" r:%s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
                else if (p[k].op == 0x45 && p[k].a >= 0) printf(" w:%s@%d", str_at(G.vars[p[k].a].name), p[k].inst);
            }
            printf("\n");
        }
        return 0;
    }
    int dryN = getenv("DW_DRY") ? atoi(getenv("DW_DRY")) : 0;
    // DW_STRESS="object:count:first_frame:period": load test. At first_frame, and then every `period` frames (0 = once), spawn `count` instances of that object around the player inside the view (gems: objCurrency, enemies: any enmXxx).
    // Several can be given, separated by '/': DW_STRESS="objCurrency:30:2000:120/enmBat:6:2000:200".
    int nstr = 0, strObj[8], strCount[8], strFirst[8], strPeriod[8];
    if (getenv("DW_STRESS")) { char *sx = strdup(getenv("DW_STRESS")); for (char *tk = strtok(sx, "/"); tk && nstr < 8; tk = strtok(NULL, "/")) { char *c1 = strchr(tk, ':'); if (!c1) continue; *c1 = 0; strObj[nstr] = find_obj(tk); strCount[nstr] = 0; strFirst[nstr] = 0; strPeriod[nstr] = 0; sscanf(c1 + 1, "%d:%d:%d", &strCount[nstr], &strFirst[nstr], &strPeriod[nstr]); if (strObj[nstr] >= 0) nstr++; } }
    // DW_ACH="frame:trophy,frame:trophy": earn that achievement at that frame (as steamAchGet does); DW_TROPHYMENU=frame: open the TROPHIES page then (instance_create TrophyMenu)
    int achF[16], achI[16], nach = 0, tmFrame = getenv("DW_TROPHYMENU") ? atoi(getenv("DW_TROPHYMENU")) : 0;
    if (getenv("DW_ACH")) { char *sx = strdup(getenv("DW_ACH")); for (char *tk = strtok(sx, ","); tk && nach < 16; tk = strtok(NULL, ",")) if (sscanf(tk, "%d:%d", &achF[nach], &achI[nach]) == 2) nach++; }
    // DW_SETGLOBAL="name=value@frame": set a number global at that frame (e.g. currency=2990@1900 so that the next gems earn the 3000-gem achievement through the game's own script)
    char sgName[48] = ""; double sgVal = 0; int sgFrame = 0;
    if (getenv("DW_SETGLOBAL")) { char *e = getenv("DW_SETGLOBAL"); char *eq = strchr(e, '='); if (eq && (size_t)(eq - e) < sizeof sgName) { memcpy(sgName, e, (size_t)(eq - e)); sgName[eq - e] = 0; sscanf(eq + 1, "%lf@%d", &sgVal, &sgFrame); } }
    for (int f = 0; f < frames && !vm_budget_hit; f++) {
        if (getenv("DW_CALLACH") && f + 1 == atoi(getenv("DW_CALLACH"))) {      // DW_CALLACH=frame: call the game's own steamAchGet(5) through the VM's function table, as GML code does
            for (uint32_t fi = 0; fi < G.nfunc; fi++) if (!strcmp(str_at(G.funcName[fi]), "steamAchGet") || !strcmp(str_at(G.funcName[fi]), "gml_Script_steamAchGet")) { Value a5 = v_real(5); Value r = vm_call_func((int)fi, inst_first_of(find_obj("objControlerN")), NULL, 1, &a5); v_free(r); printf("DW_CALLACH: called function %s (code %d, native %p)\n", str_at(G.funcName[fi]), G.func[fi].code, (void *)G.func[fi].native); break; }
        }
        if (getenv("DW_BOSSHP")) { int bh_f = 0, bh_v = 0; sscanf(getenv("DW_BOSSHP"), "%d:%d", &bh_f, &bh_v); if (f + 1 == bh_f) { Inst *bi = inst_first_of(find_obj("FINALBOSS")); if (bi) for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), "ehp")) { Value *pv = vm_slot(&bi->vars, G.vars[gi].name); v_free(*pv); *pv = v_real((real)bh_v); printf("DW_BOSSHP: boss ehp set to %d at frame %d\n", bh_v, f + 1); } } }       // DW_BOSSHP="frame:hp": set the final boss's hit points (to see its death and the ending without fighting it)
        if (getenv("DW_NEXTAREA") && (f + 1) % 120 == 0) { Inst *bi = inst_first_of(find_obj("FINALBOSS")); if (bi) { double bst = -1, behp = -1; for (uint32_t gi = 0; gi < G.nvar; gi++) { const char *nm = str_at(G.vars[gi].name); Value *pv = NULL; if (!strcmp(nm, "state")) { pv = vm_find(&bi->vars, G.vars[gi].name); if (pv && pv->t == T_REAL) bst = (double)pv->u.r; } else if (!strcmp(nm, "ehp")) { pv = vm_find(&bi->vars, G.vars[gi].name); if (pv && pv->t == T_REAL) behp = (double)pv->u.r; } } printf("DW_BOSS: FINALBOSS present at frame %d (%.0f,%.0f) state=%.0f ehp=%.0f\n", f + 1, (double)bi->x, (double)bi->y, bst, behp); } }
        if (getenv("DW_NEXTAREA")) {      // DW_NEXTAREA="frame:area[:level]": call the game's own scrNextLevel(area) at that frame (what its debug keys and the teleporter do): the next room is built from scratch for that area. With a level, set global.level to level-1 first... only used with area 0 (plain next level).
            int na_f = 0, na_a = 0; sscanf(getenv("DW_NEXTAREA"), "%d:%d", &na_f, &na_a);
            if (f + 1 == na_f) for (uint32_t fi = 0; fi < G.nfunc; fi++) if (!strcmp(str_at(G.funcName[fi]), "scrNextLevel") || !strcmp(str_at(G.funcName[fi]), "gml_Script_scrNextLevel")) { Value an = v_real(na_a); Value r = vm_call_func((int)fi, inst_first_of(find_obj("objControlerN")), NULL, 1, &an); v_free(r); printf("DW_NEXTAREA: scrNextLevel(%d) at frame %d\n", na_a, f + 1); break; }
        }
        if (sgFrame && sgFrame == f + 1) for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), sgName)) { Value *gp = vm_slot(&W.globals, G.vars[gi].name); v_free(*gp); *gp = v_real((real)sgVal); }
        { extern void dw_trophy_unlock(int); for (int k = 0; k < nach; k++) if (achF[k] == f + 1) dw_trophy_unlock(achI[k]);
          if (tmFrame && f + 1 > tmFrame && f + 1 <= tmFrame + 6) { int tm = find_obj(getenv("DW_MENUOBJ") ? getenv("DW_MENUOBJ") : "TrophyMenu"); Inst *mi = tm >= 0 ? inst_first_of(tm) : NULL; printf("TROPHY test: frame %d: %s %s\n", f + 1, tm >= 0 ? str_at(G.obj[tm].name) : "?", mi ? "alive" : "gone"); }
          if (tmFrame && tmFrame == f + 1) { int tm = find_obj(getenv("DW_MENUOBJ") ? getenv("DW_MENUOBJ") : "TrophyMenu"); if (tm >= 0) { for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), "isPaused")) { Value *gp = vm_slot(&W.globals, G.vars[gi].name); v_free(*gp); *gp = v_real(1); }      /* the menus close themselves unless the game is paused */
              Inst *mi = inst_create(tm, 0, 0, 0, 0); printf("TROPHY test: created %s (id %d, depth %.0f, visible %d)\n", str_at(G.obj[tm].name), mi->id, (double)mi->depth, mi->visible); } else printf("TROPHY test: no such object\n"); } }
        if (chunkFrame > 0 && f + 1 == chunkFrame && chunkObj >= 0 && gemObj >= 0) {
            for (int k = 0; k < W.ninst; k++) if (W.inst[k]->obj == gemObj && !W.inst[k]->dead) nGemBefore++;
            int po2 = find_obj("objPlayer_n"); Inst *pl2 = po2 >= 0 ? inst_first_of(po2) : NULL;
            Inst *ch = inst_create(chunkObj, 240, pl2 ? pl2->y - 120 : 400, 0, 0);      // above the player, so the gems are not picked up at once
            if (ch && destroyedKey >= 0) { Value *dp = vm_slot(&ch->vars, destroyedKey); v_free(*dp); *dp = v_real(1); }
            printf("DW_CHUNK: spawned gemChunk at frame %d (%d gems already in the room)\n", f + 1, nGemBefore);
        }
        if (chunkFrame > 0 && f + 1 == chunkFrame + 20 && gemObj >= 0) {
            int n = 0; double tot = 0;
            for (int k = 0; k < W.ninst; k++) if (W.inst[k]->obj == gemObj && !W.inst[k]->dead) { n++; Value *ap = amountKey >= 0 ? vm_find(&W.inst[k]->vars, amountKey) : NULL; tot += ap && ap->t == T_REAL ? ap->u.r : 0; }
            printf("DW_CHUNK +20: %d gems alive (%d before), total getAmount %.0f\n", n, nGemBefore, tot);
            {   // where is the destroyed pile still solid? a map of position_meeting(x,y,gemChunk) and (x,y,parentWall) around its position
                Inst *ch = NULL; for (int k = 0; k < W.ninst; k++) if (W.inst[k]->obj == chunkObj && !W.inst[k]->dead) ch = W.inst[k];
                extern NativeFn native_lookup(const char *); NativeFn pm = native_lookup("position_meeting"); int pw = find_obj("parentWall");
                if (ch && pm) {
                    printf("DW_CHUNK map: chunk at (%.1f,%.1f) sprite=%d mask=%d; # = gemChunk here, o = any parentWall here (rows y-20..y+20, columns x-20..x+20)\n", (double)ch->x, (double)ch->y, ch->sprite, ch->mask);
                    for (int dy = -20; dy <= 20; dy++) { char row[64]; int c = 0;
                        for (int dx = -20; dx <= 20; dx++) { Frame fr; memset(&fr, 0, sizeof fr); Value a1[3] = { v_real(ch->x + dx), v_real(ch->y + dy), v_real(chunkObj) }, a2[3] = { v_real(ch->x + dx), v_real(ch->y + dy), v_real(pw) };
                            Value r1 = pm(&fr, 3, a1), r2 = pm(&fr, 3, a2); row[c++] = v_truthy(r1) ? '#' : (v_truthy(r2) ? 'o' : '.'); }
                        row[c] = 0; printf("  %s\n", row); }
                }
            }
        }
        if (sideFrame > 0 && f + 1 == sideFrame) {
            int po = find_obj("objPlayer_n"); Inst *pl = po >= 0 ? inst_first_of(po) : NULL;
            printf("DW_SIDE frame %d: room %s, player at %.0f,%.0f; instances outside the well:", f + 1, W.room >= 0 ? str_at(G.room[W.room].name) : "?", pl ? (double)pl->x : -1.0, pl ? (double)pl->y : -1.0);
            int shown = 0;
            for (int k = 0; k < W.ninst && shown < 60; k++) { Inst *it = W.inst[k]; if (it->dead == 1 || it->obj < 0) continue; if (it->x < 160 || it->x > 320) { printf(" %s(%.0f,%.0f)", str_at(G.obj[it->obj].name), (double)it->x, (double)it->y); shown++; } }
            printf("\n");
            Inst *tg = sideObj >= 0 ? inst_first_of(sideObj) : NULL;
            if (tg && pl) { pl->x = tg->x; pl->y = tg->y;
                for (uint32_t i = 0; i < G.nvar; i++) { const char *nm = str_at(G.vars[i].name); if (!strcmp(nm, "xx") || !strcmp(nm, "yy")) { Value *pv = vm_slot(&pl->vars, G.vars[i].name); v_free(*pv); *pv = v_real(nm[0] == 'x' ? pl->x : pl->y); } }      // the player's real position
                { int co = find_obj("camMain"); Inst *cm = co >= 0 ? inst_first_of(co) : NULL; if (cm) { cm->x = pl->x; cm->y = pl->y;
                    for (uint32_t i = 0; i < G.nvar; i++) { const char *nm = str_at(G.vars[i].name); double nv = -1; if (!strcmp(nm, "xx") || !strcmp(nm, "camPointx")) nv = pl->x; else if (!strcmp(nm, "yy") || !strcmp(nm, "camPointy")) nv = pl->y + 24; else continue;
                        Value *pv = vm_slot(&cm->vars, G.vars[i].name); v_free(*pv); *pv = v_real((real)nv); } } }      // and the camera with it
                printf("DW_SIDE: player moved to %.0f,%.0f\n", (double)pl->x, (double)pl->y); } else printf("DW_SIDE: no such object to move to\n");
        }
        if (sideFrame > 0 && f + 1 > sideFrame && f + 1 <= sideFrame + 60 && (f + 1 - sideFrame) % 10 == 0) {
            int po = find_obj("objPlayer_n"); Inst *pl = po >= 0 ? inst_first_of(po) : NULL;
            printf("DW_SIDE +%d: player %.0f,%.0f dead=%d  camera view x=%.0f y=%.0f\n", f + 1 - sideFrame, pl ? (double)pl->x : -1.0, pl ? (double)pl->y : -1.0, pl ? pl->dead : -1, (double)draw_cam_get(0, 0), (double)draw_cam_get(0, 1));
        }
        for (int sk = 0; sk < nstr; sk++) if (f + 1 >= strFirst[sk] && (f + 1 == strFirst[sk] || (strPeriod[sk] > 0 && (f + 1 - strFirst[sk]) % strPeriod[sk] == 0))) {
            real cy = draw_cam_get(0, 1);
            static const char *pre[] = { "imgSp", "active", "xx", "yy", "ehp" };
            for (int q = 0; q < strCount[sk]; q++) {
                real sx2 = 180 + (real)((q * 37 + sk * 17) % 120), sy2 = cy + 20 + (real)((q * 53 + sk * 29) % 180);
                Inst *ni = inst_create(strObj[sk], sx2, sy2, 0, 0);
                if (!ni) continue;
                double val[5] = { 0.2, 1, (double)sx2, (double)sy2, 3 };
                for (int pq = 0; pq < 5; pq++) for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), pre[pq])) { if (!vm_find(&ni->vars, G.vars[i].name)) { Value *pv = vm_slot(&ni->vars, G.vars[i].name); v_free(*pv); *pv = v_real((real)val[pq]); } break; }
            }
        }
        for (int k = 0; k < ngl; k++) { Value *gp = vm_find(&W.globals, glKey[k]); if (gp && gp->t == T_REAL) gp->u.r = (real)glVal[k]; }
        if (hitObj >= 0 && hitKey >= 0 && f + 1 >= hitFrame) {
            if (f + 1 == hitFrame) {
                real sy = draw_cam_get(0, 1) + 120; Inst *ni = inst_create(hitObj, 240, sy, 0, 0);      // variables the enemy spawner normally provides
                static const struct { const char *n; double v; } pre[] = { {"imgSp", 0.2}, {"active", 1}, {"xx", 240}, {"yy", 0}, {"ehp", 3} };
                if (ni) for (int q = 0; q < 5; q++) for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), pre[q].n)) { Value *pv = vm_slot(&ni->vars, G.vars[i].name); v_free(*pv); *pv = v_real(q == 3 ? sy : (real)pre[q].v); break; }
            }
            if (f + 1 == hitFrame + 5) for (int k = 0; k < W.ninst; k++) if (W.inst[k]->obj == hitObj) { const Inst *hi = W.inst[k]; printf("DW_HIT +5: %s at (%.0f,%.0f) dead=%d visible=%d sprite=%d alpha=%.2f depth=%.0f; camera y=%.0f\n", str_at(G.obj[hitObj].name), (double)hi->x, (double)hi->y, hi->dead, hi->visible, hi->sprite, (double)hi->image_alpha, (double)hi->depth, (double)draw_cam_get(0, 1)); }
            for (int k = 0; k < W.ninst; k++) if (W.inst[k]->obj == hitObj && !W.inst[k]->dead) { Value *hp = vm_slot(&W.inst[k]->vars, hitKey); v_free(*hp); *hp = v_real(1); }
        }
        if (themeKey >= 0) { Value *tp = vm_find(&W.globals, themeKey); if (tp && tp->t == T_REAL) tp->u.r = themeVal; }
        { int pf = f + 1; if (pressLoop > 0 && pf >= pressLoopFrom) pf = pressLoopFrom + (pf - pressLoopFrom) % pressLoop;      // DW_PRESS_LOOP="from,period": the script repeats from that frame on (long profiling runs)
          uint32_t m = 0; for (int k = 0; k < npress; k++) if (pf >= psch[k][0] && pf < psch[k][0] + psch[k][2]) m |= 1u << (psch[k][1] - 32769); input_set(m, 0, 0, 0, 0); }
        dw_trace_text = (getenv("DW_TRACE") && atoi(getenv("DW_TRACE")) == f + 1);
        { int dr = draw;      // DW_DRY=n: all but every n-th frame run as dry frames (Draw events without drawing), like the catch-up in the PSP main loop; the game state must come out the same
          if (dryN >= 2 && draw && ((f + 1) % dryN) != 0) { int shot = 0; for (int k = 4; k < argc; k++) if (atoi(argv[k]) == f + 1) shot = 1; if (!shot) dr = 2; }
          world_frame(dr); } if (dw_quit)
 { printf("game_end() called at frame %d\n", f + 1); break; }
        if (getenv("DW_DUMPINST")) {      // DW_DUMPINST=object:first:last: print every built-in field and variable of that object's first instance in those frames (to diff two runs)
            static char dn[64]; static int d0 = -1, d1 = -1, dobj = -2;
            if (dobj == -2) { char *s = strdup(getenv("DW_DUMPINST")); char *a = strchr(s, ':'); if (a) { *a++ = 0; d0 = atoi(a); char *b = strchr(a, ':'); d1 = b ? atoi(b + 1) : d0; } snprintf(dn, sizeof dn, "%s", s); dobj = find_obj(dn); }
            if (dobj >= 0 && f + 1 >= d0 && f + 1 <= d1) { Inst *di = inst_first_of(dobj);
                if (di) { printf("DUMP %d x=%g y=%g hsp=%g vsp=%g img=%g spd=%g spr=%d alpha=%g xs=%g ys=%g ang=%g", f + 1, (double)di->x, (double)di->y, (double)di->hspeed, (double)di->vspeed, (double)di->image_index, (double)di->image_speed, di->sprite, (double)di->image_alpha, (double)di->image_xscale, (double)di->image_yscale, (double)di->image_angle);
                    for (int s = 0; s < di->vars.cap; s++) if (di->vars.s[s].key != -1) { const Value *v = &di->vars.s[s].v; printf(" %s=", str_at(di->vars.s[s].key)); if (v->t == T_REAL) printf("%g", (double)v->u.r); else if (v->t == T_STR) printf("\"%s\"", v->u.s->s); else printf("<t%d>", v->t); }
                    printf("\n"); } }
        }
        { int16_t blk[735 * 2]; audio_mix(blk, 735);       // one 60 Hz frame of sound; also advances sound lifetimes for the game logic
          if (aout) { if (alen + 735 * 2 > acap) { acap = acap ? acap * 2 : 1 << 20; abuf = (int16_t *)realloc(abuf, acap * 2); } memcpy(abuf + alen, blk, sizeof blk); alen += 735 * 2; } }
        for (int k = 4; k < argc; k++) if (atoi(argv[k]) == f + 1) { char nm[256]; snprintf(nm, sizeof nm, "%s_%04d.png", argv[3 + 0] ? getenv("DW_PNG") ? getenv("DW_PNG") : "frame" : "frame", f + 1); gfx_save_png(0, nm); printf("saved %s\n", nm); }
        { static unsigned seen[8]; static int shots[8]; const char *ss = getenv("DW_SHADESHOTS");      // DW_SHADESHOTS=n: save the first n frames in which each gameplay shader was used (hit_, stripes_, flicker_ PNGs)
          if (ss) for (int k = 2; k <= 4; k++) if (shade_sets[k] != seen[k] && shots[k] < atoi(ss)) { char nm[256]; snprintf(nm, sizeof nm, "%s_%s_%04d.png", getenv("DW_PNG") ? getenv("DW_PNG") : "frame", k == 2 ? "hit" : (k == 3 ? "stripes" : "flicker"), f + 1); gfx_save_png(0, nm); shots[k]++; printf("saved %s\n", nm); }
          for (int k = 0; k < 8; k++) seen[k] = shade_sets[k]; }
        if ((f % 30) == 29 || f == frames - 1) {
            printf("[ops so far %ld] ", vm_ops);
            { int po2 = find_obj("objPlayer_n"); Inst *p2 = po2 >= 0 ? inst_first_of(po2) : NULL; if (p2) printf("player=(%.0f,%.0f) ", (double)p2->x, (double)p2->y); }
            printf("frame %d: room=%s instances=%d parked=%d errors=%d hash=%016llx\n", f + 1, W.room >= 0 ? str_at(G.room[W.room].name) : "?", W.ninst, W.npark, vm_errors, (unsigned long long)world_hash());
        }
    }
    if (aout && abuf) {
        FILE *wf = fopen(aout, "wb");
        if (wf) {
            uint32_t dl = (uint32_t)(alen * 2), rl = 36 + dl, sr = 44100, br = 44100 * 4; uint16_t fmt = 1, ch = 2, ba = 4, bits = 16; uint32_t sixteen = 16;
            fwrite("RIFF", 1, 4, wf); fwrite(&rl, 4, 1, wf); fwrite("WAVEfmt ", 1, 8, wf); fwrite(&sixteen, 4, 1, wf); fwrite(&fmt, 2, 1, wf); fwrite(&ch, 2, 1, wf);
            fwrite(&sr, 4, 1, wf); fwrite(&br, 4, 1, wf); fwrite(&ba, 2, 1, wf); fwrite(&bits, 2, 1, wf); fwrite("data", 1, 4, wf); fwrite(&dl, 4, 1, wf); fwrite(abuf, 2, alen, wf); fclose(wf);
            printf("wrote %s: %.1f s of audio\n", aout, (double)alen / 2 / 44100);
        }
    }
    printf("tiles: %d static room tiles at the end of the run\n", draw_tile_count());
    printf("culling: deactivated %ld, woken %ld, still parked %d; parked by object:", W.parkedTotal, W.wokenTotal, W.npark);
    { static int cnt[4096]; for (int k = 0; k < W.npark; k++) if (W.park[k]->obj >= 0 && W.park[k]->obj < 4096) cnt[W.park[k]->obj]++;
      for (int o = 0; o < 4096; o++) if (cnt[o]) printf(" %s=%d", str_at(G.obj[o].name), cnt[o]); }
    printf("\n");
    printf("live instances:");
    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) printf(" %s(#%d)", W.inst[k]->obj >= 0 ? str_at(G.obj[W.inst[k]->obj].name) : "?", W.inst[k]->id);
    printf("\n");
    printf("shaders: theme passes %u, hit silhouette %u, afterimage stripes %u, low-health flicker %u; %u palette rebuilds\n", shade_sets[1], shade_sets[2], shade_sets[3], shade_sets[4], shade_rebuilds);
    printf("ops in draw phase: %ld of %ld total (%.0f%%)\n", dw_ops_draw, vm_ops, 100.0 * dw_ops_draw / vm_ops);
    printf("done in %.2fs, vm ops=%ld, budget_hit=%d, errors=%d\n", (double)(clock() - t0) / CLOCKS_PER_SEC, vm_ops, vm_budget_hit, vm_errors);
    if (dw_probe_runs) { printf("DRAWPROBE runs hard soft code\n"); for (uint32_t ci = 0; ci < G.ncode; ci++) if (dw_probe_runs[ci]) printf("DRAWPROBE %u %u %u %s\n", dw_probe_runs[ci], dw_probe_hardn[ci], dw_probe_softn[ci], str_at(G.code[ci].name)); }
    fast_report();
    if (getenv("DW_PRINTGLOBAL")) for (uint32_t gi = 0; gi < G.nvar; gi++) if (!strcmp(str_at(G.vars[gi].name), getenv("DW_PRINTGLOBAL"))) { Value *gp = vm_find(&W.globals, G.vars[gi].name); printf("global %s = %.0f\n", getenv("DW_PRINTGLOBAL"), gp && gp->t == T_REAL ? (double)gp->u.r : -1.0); }
    { extern unsigned dw_trophy_count; if (getenv("DW_ACH") || getenv("DW_TROPHYDBG")) printf("trophies unlocked at the end: %u\n", dw_trophy_count); }
    { extern unsigned dw_ck_hit(void), dw_ck_miss(void); printf("native scrCheckCollisionWith: %u calls done natively, %u run as GML\n", dw_ck_hit(), dw_ck_miss()); }
    printf("collision index: %u builds, %u queries served from an index, %u mismatches against the scan\n", dw_idx_builds, dw_idx_served, dw_idx_bad);
    builtins_report();
#ifdef DW_PROFILE
    {
        extern long dw_prof[8192]; static int used2[8192];
        printf("---- VM ops per code entry (exclusive) ----\n");
        for (int rank = 0; rank < 25; rank++) {
            int best = -1; long bc = 0;
            for (uint32_t i = 0; i < G.ncode && i < 8192; i++) if (!used2[i] && dw_prof[i] > bc) { bc = dw_prof[i]; best = (int)i; }
            if (best < 0) break; used2[best] = 1;
            printf("  %-50s %9ld  (%.0f per frame)\n", str_at(G.code[best].name), bc, (double)bc / frames);
        }
    }
#endif
#ifdef DW_PROFILE
    {
        extern long dw_ptex[8192]; static int usedt[8192]; long tot = 0; for (int i = 0; i < 8192; i++) tot += dw_ptex[i];
        printf("---- texture draws by object: %ld total (%.1f per frame) ----\n", tot, (double)tot / frames);
        for (int rank = 0; rank < 22; rank++) { int best = -1; long bc = 0; for (int i = 0; i < 8192; i++) if (!usedt[i] && dw_ptex[i] > bc) { bc = dw_ptex[i]; best = i; }
            if (best < 0) break; usedt[best] = 1; printf("  %-40s %9ld  (%.1f per frame)\n", best == 8191 ? "(room tiles)" : str_at(G.obj[best].name), bc, (double)bc / frames); }
    }
#endif
#ifdef DW_PROFILE
    {
        extern long dw_pm_calls[8192], dw_pm_inst[8192]; static int usedpm[8192]; long tot = 0; for (int i = 0; i < 8192; i++) tot += dw_pm_calls[i];
        printf("---- place_meeting calls by caller: %ld total (%.1f per frame) ----\n", tot, (double)tot / frames);
        for (int rank = 0; rank < 14; rank++) { int best = -1; long bc = 0; for (uint32_t i = 0; i < G.ncode && i < 8192; i++) if (!usedpm[i] && dw_pm_calls[i] > bc) { bc = dw_pm_calls[i]; best = (int)i; }
            if (best < 0) break; usedpm[best] = 1; printf("  %-50s %8ld  (%.1f per frame)\n", str_at(G.code[best].name), bc, (double)bc / frames); }
    }
#endif
#ifdef DW_PROFILE
    {
        extern unsigned dw_qs_calls[4096], dw_qs_match[4096]; static int usedq[4096]; unsigned long tot = 0; for (int i = 0; i < 4096; i++) tot += dw_qs_calls[i];
        printf("---- collision queries by asked type: %lu total (%.1f per frame) ----\n", tot, (double)tot / frames);
        for (int rank = 0; rank < 10; rank++) { int best = -1; unsigned bc = 0; for (int i = 0; i < 4096; i++) if (!usedq[i] && dw_qs_calls[i] > bc) { bc = dw_qs_calls[i]; best = i; }
            if (best < 0) break; usedq[best] = 1; printf("  %-30s (%d) %8u queries (%.1f per frame), %.1f instances of the type per query\n", (uint32_t)best < G.nobj ? str_at(G.obj[best].name) : "?", best, bc, (double)bc / frames, (double)dw_qs_match[best] / bc); }
    }
#endif
    if (getenv("DW_CALLS")) {
        printf("---- most called functions (script + native) ----\n");
        for (int rank = 0; rank < 30; rank++) {
            int best = -1; long bc = 0;
            for (uint32_t i = 0; i < G.nfunc; i++) if (G.func[i].calls > bc && (rank == 0 || G.func[i].calls < (int)(-1))) { }
            static int used[4096]; for (uint32_t i = 0; i < G.nfunc && i < 4096; i++) if (!used[i] && G.func[i].calls > bc) { bc = G.func[i].calls; best = (int)i; }
            if (best < 0) break; used[best] = 1;
            printf("  %-36s %8ld  (%.1f per frame)  %s\n", str_at(G.funcName[best]), bc, (double)bc / frames, G.func[best].native ? "native" : "script");
        }
    }
    return 0;
}
