// world.c - instances, events, rooms and the per-frame loop
#include "dw.h"
#include <limits.h>

World W;
int cur_ev_obj = -1, cur_ev_type = -1, cur_ev_sub = -1;
static Inst **graveyard = NULL; static int ngrave = 0, capgrave = 0;
static Inst *globalInst = NULL;
extern void vm_init_tables(void);

// ---------------------------------------------------------------- variable maps
Value *vm_find(VarMap *m, int key) {
    if (!m->cap) return NULL;
    unsigned mask = (unsigned)m->cap - 1, h = ((unsigned)key * 2654435761u) & mask;
    for (;;) {
        VarSlot *s = &m->s[h];
        if (s->key == key) return &s->v;
        if (s->key == -1) return NULL;
        h = (h + 1) & mask;
    }
}
static void vm_grow(VarMap *m) {
    int ncap = m->cap ? m->cap * 2 : 8;
    VarSlot *ns = (VarSlot *)malloc(ncap * sizeof(VarSlot));
    for (int i = 0; i < ncap; i++) { ns[i].key = -1; ns[i].v = v_undef(); }
    for (int i = 0; i < m->cap; i++) if (m->s[i].key != -1) {
        unsigned mask = (unsigned)ncap - 1, h = ((unsigned)m->s[i].key * 2654435761u) & mask;
        while (ns[h].key != -1) h = (h + 1) & mask;
        ns[h] = m->s[i];
    }
    if (!m->inl) free(m->s);
    m->inl = 0; m->s = ns; m->cap = ncap;
}
Value *vm_slot(VarMap *m, int key) {
    Value *p = vm_find(m, key);
    if (p) return p;
    if ((m->n + 1) * 2 > m->cap) vm_grow(m);
    unsigned mask = (unsigned)m->cap - 1, h = ((unsigned)key * 2654435761u) & mask;
    while (m->s[h].key != -1) h = (h + 1) & mask;
    m->s[h].key = key; m->s[h].v = v_undef(); m->n++;
    return &m->s[h].v;
}
void vm_clear(VarMap *m) {
    for (int i = 0; i < m->cap; i++) if (m->s[i].key != -1) v_free(m->s[i].v);
    if (!m->inl) free(m->s);
    m->s = NULL; m->cap = m->n = 0; m->inl = 0;
}

// ---------------------------------------------------------------- motion helpers
void set_speed_dir(Inst *i) {
    real r = i->direction * 3.14159265358979323846 / 180.0;
    i->hspeed = i->speed * cos(r);
    i->vspeed = -i->speed * sin(r);
}
void set_hv(Inst *i) {
    i->speed = sqrt(i->hspeed * i->hspeed + i->vspeed * i->vspeed);
    if (i->hspeed != 0 || i->vspeed != 0) {
        real d = atan2(-i->vspeed, i->hspeed) * 180.0 / 3.14159265358979323846;
        if (d < 0) d += 360.0;
        i->direction = d;
    }
}

// ---------------------------------------------------------------- objects / instances
// obj_is_a is on every collision query and every with/instance_number loop, so ancestry is a precomputed bit matrix (nobj x nobj bits, built on first use)
// The matrix is stored by ANCESTOR: row[a] has bit o set when object o is a (or a child of) a. A collision query against one object type then reads a single
// small row (about 49 bytes) for every instance it tests.
static uint8_t *descBits; static uint32_t isaN, isaStride;
static void isa_build(void) {
    isaN = G.nobj; isaStride = (isaN + 7) / 8;
    descBits = (uint8_t *)calloc((size_t)isaN * isaStride + 1, 1);
    for (uint32_t o = 0; o < isaN; o++) {
        int a = (int)o, guard = 0;
        while (a >= 0 && (uint32_t)a < isaN && guard++ < 64) { descBits[(size_t)a * isaStride + (o >> 3)] |= (uint8_t)(1u << (o & 7)); a = G.obj[a].parent; }
    }
}
const uint8_t *obj_desc_row(int ancestor) {
    if (!descBits) isa_build();
    if (ancestor < 0 || (uint32_t)ancestor >= isaN) return NULL;
    return descBits + (size_t)ancestor * isaStride;
}
int obj_is_a(int obj, int ancestor) {
    if (!descBits) isa_build();
    if (obj < 0 || ancestor < 0) return 0;
    if ((uint32_t)obj >= isaN || (uint32_t)ancestor >= isaN) return obj == ancestor;
    return (descBits[(size_t)ancestor * isaStride + (obj >> 3)] >> (obj & 7)) & 1;
}
// find_event walks the parent chain and scans every event table; it runs about 800 times a frame and the answer never changes (object data is read-only),
// so the answers, including "no such event", are kept in a small direct-mapped cache.
typedef struct { int32_t obj1, type, sub, code, def; } EvCache;       // obj1 = obj + 1, so a zeroed entry is empty
static EvCache evcache[2048];
static int find_event_slow(int obj, int type, int sub, int *definedIn) {
    int guard = 0;
    while (obj >= 0 && (uint32_t)obj < G.nobj && guard++ < 64) {
        const ObjDef *o = &G.obj[obj];
        for (int e = 0; e < o->nev; e++)
            if (o->ev[e].type == type && o->ev[e].sub == sub && o->ev[e].code >= 0) { if (definedIn) *definedIn = obj; return o->ev[e].code; }
        obj = o->parent;
    }
    return -1;
}
int find_event(int obj, int type, int sub, int *definedIn) {
    if (obj < 0 || (uint32_t)obj >= G.nobj) return -1;
    EvCache *c = &evcache[((uint32_t)obj * 31u + (uint32_t)type * 7u + (uint32_t)sub * 131u) & 2047u];
    if (c->obj1 != obj + 1 || c->type != type || c->sub != sub) {
        int def = -1, code = find_event_slow(obj, type, sub, &def);
        c->obj1 = obj + 1; c->type = type; c->sub = sub; c->code = code; c->def = def;
    }
    if (c->code >= 0 && definedIn) *definedIn = c->def;
    return c->code;
}
uint32_t *dw_ev_us = NULL, *dw_ev_n = NULL;      // profiler (main.c): inclusive time and number of runs per event code entry, NULL = off
uint64_t (*dw_probe_hard)(void) = NULL, (*dw_probe_soft)(void) = NULL; uint32_t *dw_probe_runs = NULL, *dw_probe_hardn = NULL, *dw_probe_softn = NULL;
int dw_trophy_on = 1;      // trophy.c on (DW_NOTROPHY=1 in the harness turns it off)
extern int dw_trophy_rec_code; void dw_trophy_after_event(Inst *i, int code); void dw_trophy_room_start(void);      // trophy.c (rec_code: the RecordMenu Create entry once trophy.c has looked everything up, else -1)
void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {
    if (dw_dry && dw_dryskip_code && dw_dryskip_code[code] && type == 8) return;      // a Draw event that only draws and keeps its own animation state: not run on a picture nobody sees (fast.c)
    uint32_t t0 = dw_ev_us ? dw_clock_us() : 0;
    uint64_t ph = 0, ps = 0; const int probe = dw_probe_hard && type == 8;
    if (probe) { ph = dw_probe_hard(); ps = dw_probe_soft(); }
    if (dw_fast && dw_fast[code] && dw_fast[code](i)) {}      // native fast path (fast.c): same effect as the GML, or declines
    else {
        int so = cur_ev_obj, st = cur_ev_type, ss = cur_ev_sub;
        cur_ev_obj = def; cur_ev_type = type; cur_ev_sub = sub;
        vm_run(code, i, other, 0, NULL);
        cur_ev_obj = so; cur_ev_type = st; cur_ev_sub = ss;
    }
    if (code == dw_trophy_rec_code) dw_trophy_after_event(i, code);      // trophy.c: the achievement banner after the GUI draw, the TROPHIES entry in the Records menu
    if (dw_ev_us) { dw_ev_us[code] += dw_clock_us() - t0; dw_ev_n[code]++; }
    if (probe) { dw_probe_runs[code]++; if (dw_probe_hard() != ph) dw_probe_hardn[code]++; if (dw_probe_soft() != ps) dw_probe_softn[code]++; }
}
void run_event(Inst *i, int type, int sub, Inst *other) {
    int def = -1;
    int code = find_event(i->obj, type, sub, &def);
    if (code >= 0) run_event_code(i, code, def, type, sub, other);
}

static Inst *inst_alloc(int obj, real x, real y) {
    Inst *i = (Inst *)calloc(1, sizeof(Inst));
    i->id = W.nextId++;
    i->obj = obj;
    i->x = i->xprev = i->xstart = x; i->y = i->yprev = i->ystart = y;
    i->image_speed = 1; i->image_xscale = i->image_yscale = 1; i->image_alpha = 1; i->image_blend = 0xFFFFFF;
    i->gravity_dir = 270;
    for (int k = 0; k < 12; k++) i->alarm[k] = -1;
    i->sprite = i->mask = -1; i->visible = 1;
    if (obj >= 0 && (uint32_t)obj < G.nobj) {
        const ObjDef *o = &G.obj[obj];
        i->sprite = o->sprite; i->mask = o->mask; i->visible = o->visible; i->solid = o->solid; i->persistent = o->persistent; i->depth = o->depth;
    }
    return i;
}
static void world_add(Inst *i) {
    geom_dirty(i);
    if (W.ninst == W.capinst) { W.capinst = W.capinst ? W.capinst * 2 : 256; W.inst = (Inst **)realloc(W.inst, W.capinst * sizeof(Inst *)); }
    W.inst[W.ninst++] = i;
}
Inst *inst_create(int obj, real x, real y, real depth, int useDepth) {
    Inst *i = inst_alloc(obj, x, y);
    if (useDepth) i->depth = depth;
    world_add(i);
    run_event(i, 0, 0, i);             // Create: GameMaker runs it with other = the new instance itself (11 objects wrap their whole Create in with (other))
    i->created = 1;
    return i;
}
Inst *inst_by_id(int id) {
    for (int k = 0; k < W.ninst; k++) if (W.inst[k]->id == id && !W.inst[k]->dead) return W.inst[k];
    return NULL;
}
Inst *inst_first_of(int obj) {
    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead && obj_is_a(W.inst[k]->obj, obj)) return W.inst[k];
    return NULL;
}
void inst_destroy(Inst *i) {
    if (i->dead) return;
    run_event(i, 1, 0, NULL);          // Destroy
    i->dead = 1;
    geom_dirty(i);
    if (ngrave == capgrave) { capgrave = capgrave ? capgrave * 2 : 64; graveyard = (Inst **)realloc(graveyard, capgrave * sizeof(Inst *)); }
    graveyard[ngrave++] = i;
}
// Deactivation (culling). The caller may be in the middle of a loop over W.inst, so an instance is only marked here; cleanup_dead() moves it to W.park.
extern unsigned dw_dbg;
void inst_park(Inst *i) {
    if (i->dead || (dw_dbg & 8)) return;                 // dbg.cfg bit 8: culling off (A/B comparisons)
    i->dead = 2; geom_dirty(i); W.parkPending++; W.parkedTotal++;
}
// instance_activate_*: wakes every deactivated instance for which pred() is true, in a stable order; returns how many. Instances deactivated earlier in
// this same frame are still in W.inst (pending): they just become alive again.
int inst_activate_where(InstPred pred, const void *ctx) {
    int n = 0, w = 0;
    if (W.parkPending) for (int k = 0; k < W.ninst; k++) { Inst *i = W.inst[k]; if (i->dead == 2 && pred(i, ctx)) { i->dead = 0; geom_dirty(i); n++; } }
    for (int k = 0; k < W.npark; k++) {
        Inst *i = W.park[k];
        if (pred(i, ctx)) { i->dead = 0; world_add(i); n++; } else W.park[w++] = i;
    }
    W.npark = w; W.wokenTotal += n;
    return n;
}
static void park_add(Inst *i) {
    if (W.npark == W.cappark) { W.cappark = W.cappark ? W.cappark * 2 : 256; W.park = (Inst **)realloc(W.park, W.cappark * sizeof(Inst *)); }
    W.park[W.npark++] = i;
}
void world_cleanup(void);
static void cleanup_dead(void) {
    if (!ngrave && !W.parkPending) return;
    int w = 0;
    for (int k = 0; k < W.ninst; k++) {
        Inst *i = W.inst[k];
        if (i->dead == 2) park_add(i);                          // deactivated this frame: leaves the live list
        else if (!i->dead || i->dead == 3) W.inst[w++] = i;     // dead==3: frozen by instance_deactivate_all, kept
    }
    W.ninst = w; W.parkPending = 0;
    for (int k = 0; k < ngrave; k++) { vm_clear(&graveyard[k]->vars); free(graveyard[k]); }
    ngrave = 0;
}

// ---------------------------------------------------------------- rooms
void world_init(void) {
    memset(&W, 0, sizeof W);
    W.nextId = 100001; W.room = -1; W.nextRoom = -1;
    globalInst = inst_alloc(-1, 0, 0);
    globalInst->id = -5;
    builtins_init();
    vm_init_tables();
    fast_init();
}

void room_goto_now(int room) {
    if (room < 0 || (uint32_t)room >= G.nroom) { vm_error("room_goto to bad room %d", room); return; }
    for (int k = 0; k < W.ninst; k++) if (W.inst[k]->dead == 3) W.inst[k]->dead = 0;     // a frozen (paused) world is thawed before the room ends
    dw_idx_reset();                                // every class index points into the room that is ending
    // end of previous room: destroy non-persistent instances
    for (int k = 0; k < W.ninst; k++) {
        Inst *i = W.inst[k];
        if (i->dead) continue;
        run_event(i, 7, 5, NULL);                 // Room End
        if (!i->persistent) { i->dead = 1; if (ngrave == capgrave) { capgrave = capgrave ? capgrave * 2 : 64; graveyard = (Inst **)realloc(graveyard, capgrave * sizeof(Inst *)); } graveyard[ngrave++] = i; }
    }
    cleanup_dead();                                // also moves this frame's pending deactivations into W.park
    for (int k = 0; k < W.npark; k++) {            // deactivated instances end with the room too (no events: they were inactive); persistent ones carry over awake
        Inst *i = W.park[k];
        if (i->persistent) { i->dead = 0; world_add(i); continue; }
        i->dead = 1; if (ngrave == capgrave) { capgrave = capgrave ? capgrave * 2 : 64; graveyard = (Inst **)realloc(graveyard, capgrave * sizeof(Inst *)); } graveyard[ngrave++] = i;
    }
    W.npark = 0;
    cleanup_dead();
    dw_idx_reset();
    const RoomDef *r = &G.room[room];
    W.room = room; W.nextRoom = -1;
    W.roomW = r->w; W.roomH = r->h; W.roomSpeed = r->speed ? r->speed : 60;
    W.bgcolor = r->bgcolor; W.drawbg = r->drawbg;
    draw_room_start();
    // phase 1: allocate every placed instance
    Inst **made = (Inst **)malloc((r->ninst + 1) * sizeof(Inst *));
    int nm = 0;
    for (uint32_t k = 0; k < r->ninst; k++) {
        const RoomInst *ri = &r->inst[k];
        if (ri->obj < 0) { made[nm++] = NULL; continue; }
        Inst *i = inst_alloc(ri->obj, ri->x, ri->y);
        i->id = ri->id;
        if (ri->id >= W.nextId) W.nextId = ri->id + 1;
        i->image_xscale = ri->sx; i->image_yscale = ri->sy; i->image_angle = ri->rot; i->image_blend = ri->color & 0xFFFFFF;
        i->image_alpha = ((ri->color >> 24) & 0xFF) / 255.0;
        if (ri->imgspeed != 0 || 1) i->image_speed = ri->imgspeed;
        i->image_index = ri->imgindex;
        if (ri->depth != INT_MIN) i->depth = ri->depth;
        world_add(i);
        made[nm++] = i;
    }
    // phase 2: pre-create code, Create event, creation code
    for (uint32_t k = 0; k < r->ninst; k++) {
        Inst *i = made[k]; if (!i || i->dead) continue;
        const RoomInst *ri = &r->inst[k];
        if (ri->precreate >= 0) vm_run(ri->precreate, i, NULL, 0, NULL);
        run_event(i, 0, 0, i);          // other = the instance itself, as in inst_create
        i->created = 1;
        if (ri->creation >= 0) vm_run(ri->creation, i, NULL, 0, NULL);
    }
    free(made);
    if (r->creation >= 0) vm_run(r->creation, globalInst, NULL, 0, NULL);
    draw_cam_update();
    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) run_event(W.inst[k], 7, 4, NULL);   // Room Start
    if (dw_trophy_on) dw_trophy_room_start();      // trophy.c: saved trophies loaded the first time, the objTrophy instance kept alive
}

void game_start(void) {
    for (uint32_t k = 0; k < G.nglobalInit; k++) if (G.globalInit[k] >= 0) vm_run(G.globalInit[k], globalInst, NULL, 0, NULL);
    room_goto_now(G.roomOrder[0]);
    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) run_event(W.inst[k], 7, 2, NULL);   // Game Start
}

// ---------------------------------------------------------------- frame
extern long vm_ops;
long dw_ops_draw = 0;
void sprite_animate(Inst *i) {
    real step = i->image_speed; int n = 0;
    if (i->sprite >= 0 && (uint32_t)i->sprite < G.nspr) {
        const SpriteDef *s = &G.spr[i->sprite]; n = s->frames;
        step *= s->animSpeed;
        if (s->animType == 0) step /= (W.roomSpeed > 0 ? W.roomSpeed : 60);
    }
    if (step == 0) return;
    i->image_index += step;
    if (n > 0 && (i->image_index >= n || i->image_index < 0)) {
        i->image_index = fmod(i->image_index, n); if (i->image_index < 0) i->image_index += n;
        if (!i->dead) run_event(i, 7, 7, NULL);        // Animation End
    }
}
extern long gfx_draw_calls;

uint32_t (*dw_clock_us)(void) = NULL;
uint32_t dw_phase_us[8];
#define TICK(slot) do { if (dw_clock_us) { uint32_t t_ = dw_clock_us(); dw_phase_us[slot] += t_ - tp_; tp_ = t_; } } while (0)

// The game's splash (objInitRm, global.showSplash): 1 black, 2 Devolver logo, 3 credits, 4 controls picture (240 frames), 5 controls fading out, 6 fade, 7 leave. The boot screens (main.c) already showed the
// controls, so states 4 and 5 jump to 6 with a short alarm.
static void splash_skip_controls(void) {
    static int kvar = -2, oinit = -2;
    if (kvar == -2) { kvar = -1; for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), "showSplash")) { kvar = G.vars[i].name; break; } oinit = find_obj("objInitRm"); }
    if (kvar < 0 || oinit < 0) return;
    Value *p = vm_find(&W.globals, kvar);
    if (!p || p->t != T_REAL || (p->u.r != 4 && p->u.r != 5)) return;
    Inst *r = inst_first_of(oinit);
    if (!r) return;
    p->u.r = 6; r->alarm[0] = 8;
}

void world_frame(int draw) {
    W.frame++;
    int n0 = W.ninst;
    uint32_t tp_ = dw_clock_us ? dw_clock_us() : 0;
    // Begin Step
    for (int k = 0; k < n0; k++) { Inst *i = W.inst[k]; if (!i->dead) run_event(i, 3, 1, NULL); }
    TICK(0);
    // Alarms
    for (int k = 0; k < n0; k++) {
        Inst *i = W.inst[k];
        for (int a = 0; a < 12 && !i->dead; a++)
            if (i->alarm[a] > 0 && --i->alarm[a] == 0) { i->alarm[a] = -1; run_event(i, 2, a, NULL); }
    }
    if (dw_ctl_hide) splash_skip_controls();
    TICK(1);
    // Step
    for (int k = 0; k < n0; k++) { Inst *i = W.inst[k]; if (!i->dead) run_event(i, 3, 0, NULL); }
    TICK(2);
    // Movement
    for (int k = 0; k < W.ninst; k++) {
        Inst *i = W.inst[k]; if (i->dead) continue;
        if (i->gravity != 0) {
            real r = i->gravity_dir * 3.14159265358979323846 / 180.0;
            i->hspeed += i->gravity * cos(r); i->vspeed -= i->gravity * sin(r); set_hv(i);
        }
        if (i->friction != 0 && i->speed != 0) {
            real s = i->speed - i->friction; if (s < 0) s = 0; i->speed = s; set_speed_dir(i);
        }
        i->xprev = i->x; i->yprev = i->y;
        if (i->hspeed != 0 || i->vspeed != 0) geom_dirty(i);
        i->x += i->hspeed; i->y += i->vspeed;
        sprite_animate(i);
    }
    TICK(3);
    collide_events(n0);
    TICK(4);
    // End Step
    for (int k = 0; k < n0 && k < W.ninst; k++) { Inst *i = W.inst[k]; if (!i->dead) run_event(i, 3, 2, NULL); }
    draw_cam_update();
    TICK(5);
    long o0 = vm_ops;
    if (draw == 2) { dw_dry = 1; draw_frame(); dw_dry = 0; } else if (draw) draw_frame();
    dw_ops_draw += vm_ops - o0;
    TICK(6);
    cleanup_dead();
    if (W.nextRoom >= 0) room_goto_now(W.nextRoom);
}

void world_cleanup(void) { cleanup_dead(); }      // end-of-frame bookkeeping on its own (used by the self-tests)

// debug aid (PSP dbg.cfg bit 4096): put the player and the camera into the nearest side room (left or right): onto a sideCamLocker no further than maxdy pixels above or below the player.
// The player's real position lives in its variables xx / yy and the camera follows camPointx / camPointy, so those are set too. Returns 1 when it moved.
static void dbg_setvar(Inst *i, const char *name, real v) {
    for (uint32_t k = 0; k < G.nvar; k++) if (!strcmp(str_at(G.vars[k].name), name)) { Value *p = vm_slot(&i->vars, G.vars[k].name); v_free(*p); *p = v_real(v); return; }
}
int dw_debug_side_teleport(real maxdy) {
    int po = find_obj("objPlayer_n"), lo = find_obj("sideCamLocker"), co = find_obj("camMain");
    Inst *pl = po >= 0 ? inst_first_of(po) : NULL, *cm = co >= 0 ? inst_first_of(co) : NULL, *best = NULL;
    if (!pl || !cm || lo < 0) return 0;
    for (int k = 0; k < W.ninst; k++) {
        Inst *q = W.inst[k]; if ((q->dead && q->dead != 2) || q->obj != lo || (q->x >= 160 && q->x <= 320)) continue;      // lockers of the left (x 80) and right (x 400) side rooms
        real dy = q->y - pl->y; if (dy < 0) dy = -dy;
        if (dy <= maxdy && (!best || dy < (best->y > pl->y ? best->y - pl->y : pl->y - best->y))) best = q;
    }
    if (!best) return 0;
    dw_idx_reset();
    pl->x = best->x; pl->y = best->y; dbg_setvar(pl, "xx", best->x); dbg_setvar(pl, "yy", best->y);
    cm->x = best->x; cm->y = best->y; dbg_setvar(cm, "xx", best->x); dbg_setvar(cm, "camPointx", best->x); dbg_setvar(cm, "yy", best->y); dbg_setvar(cm, "camPointy", best->y + 24);
    return 1;
}
