// builtins.c - GameMaker built-in variables and functions (first pass: logic-affecting ones implemented,
// everything else is a counted stub; builtins_report() lists what the game actually called)
#include "dw.h"
#include <time.h>

long gfx_draw_calls = 0;
extern Frame *vm_frame(void);

// ---------------------------------------------------------------- builtin variables
enum {
    B_X, B_Y, B_XPREV, B_YPREV, B_XSTART, B_YSTART, B_HSPEED, B_VSPEED, B_SPEED, B_DIRECTION, B_FRICTION, B_GRAVITY, B_GRAVDIR,
    B_SPRITE, B_IMGINDEX, B_IMGSPEED, B_XSCALE, B_YSCALE, B_ANGLE, B_ALPHA, B_BLEND, B_MASK, B_DEPTH, B_VISIBLE, B_SOLID, B_PERSISTENT,
    B_ID, B_OBJECT, B_ALARM, B_SPRW, B_SPRH, B_SPRXO, B_SPRYO, B_IMGNUM, B_BBL, B_BBR, B_BBT, B_BBB,
    B_FIRST_GLOBAL,
    B_ROOM = B_FIRST_GLOBAL, B_ROOMW, B_ROOMH, B_ROOMSPEED, B_VIEWCAM, B_VIEWENABLED, B_CURTIME, B_FPS, B_DELTA, B_MOUSEX, B_MOUSEY,
    B_SCORE, B_LIVES, B_HEALTH, B_ARGC, B_ARGUMENT, B_OSTYPE, B_APPSURF, B_KEYLAST, B_COUNT
};
static const char *bnames[B_COUNT] = {
    "x", "y", "xprevious", "yprevious", "xstart", "ystart", "hspeed", "vspeed", "speed", "direction", "friction", "gravity", "gravity_direction",
    "sprite_index", "image_index", "image_speed", "image_xscale", "image_yscale", "image_angle", "image_alpha", "image_blend", "mask_index", "depth", "visible", "solid", "persistent",
    "id", "object_index", "alarm", "sprite_width", "sprite_height", "sprite_xoffset", "sprite_yoffset", "image_number", "bbox_left", "bbox_right", "bbox_top", "bbox_bottom",
    "room", "room_width", "room_height", "room_speed", "view_camera", "view_enabled", "current_time", "fps", "delta_time", "mouse_x", "mouse_y",
    "score", "lives", "health", "argument_count", "argument", "os_type", "application_surface", "keyboard_lastkey"
};
static real gscore = 0, glives = 3, ghealth = 100;
static int gviewcam[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
static int gviewenabled = 1;
static real gAppSurface = 1000;
static long start_clock;

int bi_lookup(const char *name) {
    for (int i = 0; i < B_COUNT; i++) if (!strcmp(bnames[i], name)) return i;
    return -1;
}
int bi_is_global(int id) { return id >= B_FIRST_GLOBAL; }

static SpriteDef *spr_of(Inst *i) { return (i->sprite >= 0 && (uint32_t)i->sprite < G.nspr) ? &G.spr[i->sprite] : NULL; }

Value bi_get(int id, Inst *i, int idx) {
    SpriteDef *s;
    switch (id) {
    case B_X: return v_real(i->x); case B_Y: return v_real(i->y);
    case B_XPREV: return v_real(i->xprev); case B_YPREV: return v_real(i->yprev);
    case B_XSTART: return v_real(i->xstart); case B_YSTART: return v_real(i->ystart);
    case B_HSPEED: return v_real(i->hspeed); case B_VSPEED: return v_real(i->vspeed);
    case B_SPEED: return v_real(i->speed); case B_DIRECTION: return v_real(i->direction);
    case B_FRICTION: return v_real(i->friction); case B_GRAVITY: return v_real(i->gravity); case B_GRAVDIR: return v_real(i->gravity_dir);
    case B_SPRITE: return v_real(i->sprite); case B_IMGINDEX: return v_real(i->image_index); case B_IMGSPEED: return v_real(i->image_speed);
    case B_XSCALE: return v_real(i->image_xscale); case B_YSCALE: return v_real(i->image_yscale);
    case B_ANGLE: return v_real(i->image_angle); case B_ALPHA: return v_real(i->image_alpha); case B_BLEND: return v_real(i->image_blend);
    case B_MASK: return v_real(i->mask); case B_DEPTH: return v_real(i->depth);
    case B_VISIBLE: return v_real(i->visible); case B_SOLID: return v_real(i->solid); case B_PERSISTENT: return v_real(i->persistent);
    case B_ID: return v_real(i->id); case B_OBJECT: return v_real(i->obj);
    case B_ALARM: return v_real(idx >= 0 && idx < 12 ? i->alarm[idx] : -1);
    case B_SPRW: s = spr_of(i); return v_real(s ? s->w * i->image_xscale : 0);
    case B_SPRH: s = spr_of(i); return v_real(s ? s->h * i->image_yscale : 0);
    case B_SPRXO: s = spr_of(i); return v_real(s ? s->ox : 0);
    case B_SPRYO: s = spr_of(i); return v_real(s ? s->oy : 0);
    case B_IMGNUM: s = spr_of(i); return v_real(s ? s->frames : 0);
    case B_BBL: s = spr_of(i); return v_real(s ? i->x + (s->ml - s->ox) * i->image_xscale : i->x);
    case B_BBR: s = spr_of(i); return v_real(s ? i->x + (s->mr + 1 - s->ox) * i->image_xscale : i->x);
    case B_BBT: s = spr_of(i); return v_real(s ? i->y + (s->mt - s->oy) * i->image_yscale : i->y);
    case B_BBB: s = spr_of(i); return v_real(s ? i->y + (s->mb + 1 - s->oy) * i->image_yscale : i->y);
    case B_ROOM: return v_real(W.room); case B_ROOMW: return v_real(W.roomW); case B_ROOMH: return v_real(W.roomH);
    case B_ROOMSPEED: return v_real(W.roomSpeed);
    case B_VIEWCAM: return v_real(idx >= 0 && idx < 8 ? gviewcam[idx] : 0);
    case B_VIEWENABLED: return v_real(gviewenabled);
    case B_CURTIME: return v_real((real)(W.frame * 1000 / 60));       /* frame-derived clock: deterministic, identical on PC test build and PSP */
    case B_FPS: return v_real(60); case B_DELTA: return v_real(16667);
    case B_MOUSEX: case B_MOUSEY: return v_real(0);
    case B_SCORE: return v_real(gscore); case B_LIVES: return v_real(glives); case B_HEALTH: return v_real(ghealth);
    case B_ARGC: { Frame *f = vm_frame(); return v_real(f ? f->argc : 0); }
    case B_ARGUMENT: { Frame *f = vm_frame(); return (f && idx >= 0 && idx < f->argc) ? v_copy(f->argv[idx]) : v_undef(); }
    case B_OSTYPE: return v_real(0);
    case B_APPSURF: return v_real(gAppSurface);
    case B_KEYLAST: return v_real(0);
    }
    return v_undef();
}

void bi_set(int id, Inst *i, int idx, Value v) {
    real d = v_num(v);
    v_free(v);
    switch (id) {
    case B_X: if (i->x != d) geom_dirty(i); i->x = d; break; case B_Y: if (i->y != d) geom_dirty(i); i->y = d; break;
    case B_XPREV: i->xprev = d; break; case B_YPREV: i->yprev = d; break;
    case B_XSTART: i->xstart = d; break; case B_YSTART: i->ystart = d; break;
    case B_HSPEED: i->hspeed = d; set_hv(i); break;
    case B_VSPEED: i->vspeed = d; set_hv(i); break;
    case B_SPEED: i->speed = d; set_speed_dir(i); break;
    case B_DIRECTION: i->direction = d; set_speed_dir(i); break;
    case B_FRICTION: i->friction = d; break; case B_GRAVITY: i->gravity = d; break; case B_GRAVDIR: i->gravity_dir = d; break;
    case B_SPRITE: if (i->sprite != (int)d) geom_dirty(i); i->sprite = (int)d; break; case B_IMGINDEX: i->image_index = d; break; case B_IMGSPEED: i->image_speed = d; break;
    case B_XSCALE: if (i->image_xscale != d) geom_dirty(i); i->image_xscale = d; break; case B_YSCALE: if (i->image_yscale != d) geom_dirty(i); i->image_yscale = d; break;
    case B_ANGLE: if (i->image_angle != d) geom_dirty(i); i->image_angle = d; break; case B_ALPHA: i->image_alpha = d; break; case B_BLEND: i->image_blend = (uint32_t)d; break;
    case B_MASK: if (i->mask != (int)d) geom_dirty(i); i->mask = (int)d; break; case B_DEPTH: i->depth = d; break;
    case B_VISIBLE: i->visible = d >= 0.5; break; case B_SOLID: i->solid = d >= 0.5; break; case B_PERSISTENT: i->persistent = d >= 0.5; break;
    case B_ALARM: if (idx >= 0 && idx < 12) i->alarm[idx] = (int)d; break;
    case B_ROOM: W.nextRoom = (int)d; break;
    case B_VIEWCAM: if (idx >= 0 && idx < 8) gviewcam[idx] = (int)d; break;
    case B_VIEWENABLED: gviewenabled = d >= 0.5; break;
    case B_SCORE: gscore = d; break; case B_LIVES: glives = d; break; case B_HEALTH: ghealth = d; break;
    default: break;                                    // read-only / ignored
    }
}

// ---------------------------------------------------------------- functions
#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define A(i) ((i) < argc ? v_num(a[i]) : 0.0)
#define UNUSED (void)f; (void)argc; (void)a
static const real PI_ = 3.14159265358979323846;

static uint32_t rngs = 123456789u;
uint32_t dw_rng_state(void) { return rngs; }
static uint32_t rnd32(void) { rngs ^= rngs << 13; rngs ^= rngs >> 17; rngs ^= rngs << 5; return rngs; }
static real rnd01(void) { return (rnd32() >> 8) / 16777216.0; }

NF(zero) { UNUSED; return v_real(0); }
NF(undef) { UNUSED; return v_undef(); }
NF(one) { UNUSED; return v_real(1); }
NF(floor) { UNUSED; return v_real(floor(A(0))); }
NF(ceil) { UNUSED; return v_real(ceil(A(0))); }
NF(round) { UNUSED; real x = A(0); return v_real(x < 0 ? -floor(-x + 0.5) : floor(x + 0.5)); }
NF(abs) { UNUSED; return v_real(fabs(A(0))); }
NF(sign) { UNUSED; real x = A(0); return v_real(x > 0 ? 1 : (x < 0 ? -1 : 0)); }
NF(sqrt) { UNUSED; return v_real(sqrt(A(0))); }
NF(sin) { UNUSED; return v_real(sin(A(0))); }
NF(cos) { UNUSED; return v_real(cos(A(0))); }
NF(power) { UNUSED; return v_real(pow(A(0), A(1))); }
NF(min) { UNUSED; real m = A(0); for (int i = 1; i < argc; i++) if (A(i) < m) m = A(i); return v_real(m); }
NF(max) { UNUSED; real m = A(0); for (int i = 1; i < argc; i++) if (A(i) > m) m = A(i); return v_real(m); }
// the arithmetic of these GML functions is shared with the native gem step (collide.c), so both give the same bits
real dw_lengthdir_x(real len, real dir) { return len * cos(dir * PI_ / 180.0); }
real dw_lengthdir_y(real len, real dir) { return -len * sin(dir * PI_ / 180.0); }
real dw_point_direction(real x1, real y1, real x2, real y2) {
    real d = atan2(y1 - y2, x2 - x1) * 180.0 / PI_;
    if (d < 0) d += 360.0; return d;
}
NF(lengthdir_x) { UNUSED; return v_real(dw_lengthdir_x(A(0), A(1))); }
NF(lengthdir_y) { UNUSED; return v_real(dw_lengthdir_y(A(0), A(1))); }
NF(point_direction) { UNUSED; return v_real(dw_point_direction(A(0), A(1), A(2), A(3))); }
NF(point_distance) { UNUSED; real dx = A(2) - A(0), dy = A(3) - A(1); return v_real(sqrt(dx * dx + dy * dy)); }
NF(point_in_rectangle) { UNUSED; return v_real(A(0) >= A(2) && A(0) <= A(4) && A(1) >= A(3) && A(1) <= A(5)); }
NF(random) { UNUSED; return v_real(rnd01() * A(0)); }
NF(random_range) { UNUSED; return v_real(A(0) + rnd01() * (A(1) - A(0))); }
NF(irandom) { UNUSED; return v_real(floor(rnd01() * (floor(A(0)) + 1))); }
real dw_random_range(real a, real b) { return a + rnd01() * (b - a); }          // random_range(a, b)
int dw_rnd_index(int n) { return (int)(rnd01() * n); }                           // the pick of choose() among n arguments
real dw_irandom_range(real a, real b) { real lo = floor(a), hi = floor(b); return lo + floor(rnd01() * (hi - lo + 1)); }
NF(irandom_range) { UNUSED; return v_real(dw_irandom_range(A(0), A(1))); }
NF(choose) { UNUSED; if (argc <= 0) return v_undef(); return v_copy(a[(int)(rnd01() * argc)]); }
uint32_t dw_fixed_seed = 0;      // non-zero: randomize() uses this seed (reproducible automated runs)
NF(randomize) { UNUSED; rngs = dw_fixed_seed ? dw_fixed_seed : ((uint32_t)clock() * 2654435761u | 1); return v_undef(); }
NF(is_undefined) { UNUSED; return v_real(argc > 0 && a[0].t == T_UNDEF); }
NF(string) { UNUSED; if (argc <= 0) return v_cstr(""); DwStr *s = v_tostr(a[0]); Value v; v.t = T_STR; v.u.s = s; return v; }
NF(real) {
    UNUSED; if (argc <= 0) return v_real(0);
    if (a[0].t == T_STR) return v_real((real)strtod(a[0].u.s->s, NULL));
    return v_real(v_num(a[0]));
}
NF(string_length) { UNUSED; return v_real(argc > 0 && a[0].t == T_STR ? a[0].u.s->len : 0); }
NF(string_char_at) {
    UNUSED; if (argc < 2 || a[0].t != T_STR) return v_cstr("");
    int n = (int)A(1); if (n < 1 || n > a[0].u.s->len) return v_cstr("");
    return v_strn(a[0].u.s->s + n - 1, 1);
}
NF(string_delete) {
    UNUSED; if (argc < 3 || a[0].t != T_STR) return v_cstr("");
    DwStr *s = a[0].u.s; int pos = (int)A(1), cnt = (int)A(2);
    if (pos < 1 || pos > s->len || cnt <= 0) return v_copy(a[0]);
    if (pos - 1 + cnt > s->len) cnt = s->len - (pos - 1);
    char *t = (char *)malloc(s->len + 1);
    memcpy(t, s->s, pos - 1); memcpy(t + pos - 1, s->s + pos - 1 + cnt, s->len - (pos - 1 + cnt));
    Value r = v_strn(t, s->len - cnt); free(t); return r;
}
NF(string_replace_all) {
    UNUSED; if (argc < 3 || a[0].t != T_STR || a[1].t != T_STR || a[2].t != T_STR) return argc > 0 ? v_copy(a[0]) : v_undef();
    DwStr *s = a[0].u.s, *from = a[1].u.s, *to = a[2].u.s;
    if (from->len == 0) return v_copy(a[0]);
    size_t cap = (size_t)s->len * (to->len > from->len ? to->len : 1) + 16; char *out = (char *)malloc(cap + 1); size_t n = 0;
    for (int i = 0; i < s->len;) {
        if (i + from->len <= s->len && !memcmp(s->s + i, from->s, from->len)) {
            if (n + to->len > cap) { cap = (cap + to->len) * 2; out = (char *)realloc(out, cap + 1); }
            memcpy(out + n, to->s, to->len); n += to->len; i += from->len;
        } else { if (n + 1 > cap) { cap *= 2; out = (char *)realloc(out, cap + 1); } out[n++] = s->s[i++]; }
    }
    Value r = v_strn(out, (int)n); free(out); return r;
}
NF(string_hash_to_newline) {
    UNUSED; if (argc < 1 || a[0].t != T_STR) return argc > 0 ? v_copy(a[0]) : v_cstr("");
    DwStr *s = a[0].u.s; char *t = (char *)malloc(s->len + 1); int n = 0;
    for (int i = 0; i < s->len; i++) {
        if (s->s[i] == '\\' && i + 1 < s->len && s->s[i + 1] == '#') { t[n++] = '#'; i++; }
        else t[n++] = s->s[i] == '#' ? '\n' : s->s[i];
    }
    Value r = v_strn(t, n); free(t); return r;
}
NF(array_length_1d) { UNUSED; return v_real(argc > 0 && (a[0].t == T_ARR || a[0].t == T_ARRW) ? a[0].u.a->len : 0); }
NF(newarray) {
    UNUSED; DwArr *arr = arr_new(argc);
    for (int i = 0; i < argc; i++) arr->v[i] = v_copy(a[i]);
    Value v; memset(&v, 0, sizeof v); v.t = T_ARR; v.u.a = arr; return v;
}
NF(this_) { UNUSED; return v_real(f->self ? f->self->id : -4); }
NF(other_) { UNUSED; return v_real(f->other ? f->other->id : -4); }
NF(method) {
    UNUSED; Value v; memset(&v, 0, sizeof v); v.t = T_FUNC;
    v.u.f.fn = (int)A(1); v.u.f.inst = (int)A(0); return v;
}
NF(show_debug_message) { UNUSED; if (argc > 0) { DwStr *s = v_tostr(a[0]); printf("[gml] %s\n", s->s); str_release(s); } return v_undef(); }
NF(get_timer) { UNUSED; return v_real((real)W.frame * (1000000.0f / 60.0f)); }
NF(room_goto) { UNUSED; W.nextRoom = (int)A(0); return v_undef(); }
NF(ini_read_default) { UNUSED; return argc > 2 ? v_copy(a[2]) : v_undef(); }
NF(display_w) { UNUSED; return v_real(1280); }
NF(display_h) { UNUSED; return v_real(720); }
NF(os_get_language) { UNUSED; return v_cstr("en"); }
NF(noone) { UNUSED; return v_real(-4); }

// sleep(ms): the game's own script busy-waits on get_timer() (hit-stop freeze frames, 23-46 ms). get_timer() only advances once per frame here, so the
// script would spin forever; this native replaces it and calls the platform's delay (PSP: sceKernelDelayThread; Linux harness: none).
void (*dw_sleep_hook)(int ms) = NULL;
NF(sleep) { UNUSED; int ms = (int)A(0); if (ms > 0 && dw_sleep_hook) dw_sleep_hook(ms > 100 ? 100 : ms); return v_undef(); }
// game_end(): the pause menu's QUIT. Only raises a flag; the platform loop finishes the frame, then leaves (PSP: sceKernelExitGame, the Linux harness stops).
// Everything the game wants kept is already on disk: it writes save.ini on every ini_close.
int dw_quit = 0;
NF(game_end) { UNUSED; dw_quit = 1; return v_undef(); }
// natives that replace a GML script of the same name (checked before the script's own code)
NativeFn script_override(const char *name) {
    if (!strcmp(name, "sleep")) return nf_sleep;
    if (!strcmp(name, "__view_get")) return draw_native_lookup("__view_get_native");
    if (!dw_fast_off && !strcmp(name, "scrCheckCollisionWith")) return collide_native_lookup("scrCheckCollisionWith_native");      // native versions of two hot scripts (collide.c); off with DW_NOFAST
    if (!dw_fast_off && !strcmp(name, "TimeStopBound")) return collide_native_lookup("TimeStopBound_native");
    if (!strcmp(name, "steamAchGet")) return trophy_native_lookup("steamAchGet_native");      // achievements: trophy.c
    if (!strcmp(name, "scrInView")) return draw_native_lookup("scrInView_native");
    if (!strcmp(name, "scrOutofview")) return draw_native_lookup("scrOutofview_native");
    if (!strcmp(name, "tile_add")) return draw_native_lookup("tile_add_native");
    if (!strcmp(name, "tile_layer_find")) return draw_native_lookup("tile_layer_find_native");
    return NULL;
}

// ---- objects / instances
NF(object_get_name) { UNUSED; int o = (int)A(0); return (o >= 0 && (uint32_t)o < G.nobj) ? v_cstr(str_at(G.obj[o].name)) : v_cstr("<undefined>"); }
NF(object_get_parent) { UNUSED; int o = (int)A(0); return v_real((o >= 0 && (uint32_t)o < G.nobj) ? G.obj[o].parent : -1); }
NF(object_get_mask) { UNUSED; int o = (int)A(0); return v_real((o >= 0 && (uint32_t)o < G.nobj) ? G.obj[o].mask : -1); }
NF(sprite_get_number) { UNUSED; int s = (int)A(0); return v_real((s >= 0 && (uint32_t)s < G.nspr) ? G.spr[s].frames : 0); }
NF(instance_create_depth) {
    UNUSED; Inst *i = inst_create((int)A(3), A(0), A(1), A(2), 1);
    return v_real(i->id);
}
// instance_deactivate_all: the game uses it to pause. Frozen instances (dead==3) skip every event and collision but are still drawn, which stands in for
// the original's frozen application surface behind the pause menu.
NF(instance_deactivate_all) {
    UNUSED; int notme = argc > 0 && A(0) != 0;
    for (int k = 0; k < W.ninst; k++) { Inst *i = W.inst[k]; if (i->dead || (notme && i == f->self)) continue; i->dead = 3; } dw_idx_reset();
    return v_undef();
}
// NOTE: unlike GameMaker, instance_activate_all() only thaws what instance_deactivate_all() froze. Instances culled by instance_deactivate_object/_region
// stay asleep until the game's own instance_activate_region() reaches them; waking the whole level on every unpause would throw the culling away.
NF(instance_activate_all) {
    UNUSED;
    for (int k = 0; k < W.ninst; k++) if (W.inst[k]->dead == 3) W.inst[k]->dead = 0;
    dw_idx_reset();
    return v_undef();
}

// ---- culling: instance_deactivate_object / instance_activate_object / ..._region
// spec: -1 the calling instance, -2 the other instance, -3 everything, >= 100000 one instance id, otherwise an object (and its children)
static int pred_spec(const Inst *i, const void *c) {
    int s = *(const int *)c;
    return s == -3 || (s >= 100000 ? i->id == s : (s >= 0 && obj_is_a(i->obj, s)));
}
NF(instance_deactivate_object) {
    UNUSED; int s = argc > 0 ? (int)A(0) : -1;
    if (s == -1) { if (f->self) inst_park(f->self); }
    else if (s == -2) { if (f->other) inst_park(f->other); }
    else for (int k = 0; k < W.ninst; k++) { Inst *i = W.inst[k]; if (!i->dead && pred_spec(i, &s)) inst_park(i); }
    return v_undef();
}
NF(instance_activate_object) {
    UNUSED; int s = argc > 0 ? (int)A(0) : -3;
    if (s == -1) s = f->self ? f->self->id : -4;          // a parked instance is never "self"; harmless
    inst_activate_where(pred_spec, &s);
    return v_undef();
}
typedef struct { int l, t, r, b, inside; } Region;
static int pred_region(const Inst *i, const void *c) {
    const Region *g = (const Region *)c; int l, t, r, b, hit;
    if (inst_bounds(i, &l, &t, &r, &b)) hit = l < g->r && g->l < r && t < g->b && g->t < b;      // its collision box touches the region
    else hit = i->x >= g->l && i->x < g->r && i->y >= g->t && i->y < g->b;
    return hit == g->inside;
}
static Region region_args(int argc, Value *a) {      // (left, top, width, height, inside, ...)
    Region g; real x = argc > 0 ? v_num(a[0]) : 0, y = argc > 1 ? v_num(a[1]) : 0, w = argc > 2 ? v_num(a[2]) : 0, h = argc > 3 ? v_num(a[3]) : 0;
    g.l = (int)floor(x); g.t = (int)floor(y); g.r = (int)ceil(x + w); g.b = (int)ceil(y + h); g.inside = argc > 4 ? v_num(a[4]) >= 0.5f : 1;
    return g;
}
NF(instance_activate_region) {
    UNUSED; Region g = region_args(argc, a);
    inst_activate_where(pred_region, &g);
    return v_undef();
}
NF(instance_deactivate_region) {
    UNUSED; Region g = region_args(argc, a); int notme = argc > 5 && v_num(a[5]) >= 0.5f;
    for (int k = 0; k < W.ninst; k++) { Inst *i = W.inst[k]; if (!i->dead && !(notme && i == f->self) && pred_region(i, &g)) inst_park(i); }
    return v_undef();
}
NF(instance_destroy) {
    UNUSED; Inst *t = f->self;
    if (argc > 0) { int id = (int)A(0); t = id >= 100000 ? inst_by_id(id) : inst_first_of(id); }
    if (t) inst_destroy(t);
    return v_undef();
}
NF(instance_number) {
    UNUSED; int o = (int)A(0), n = 0;
    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead && obj_is_a(W.inst[k]->obj, o)) n++;
    return v_real(n);
}
NF(instance_find) {
    UNUSED; int o = (int)A(0), want = (int)A(1), n = 0;
    for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead && obj_is_a(W.inst[k]->obj, o)) { if (n++ == want) return v_real(W.inst[k]->id); }
    return v_real(-4);
}
NF(event_inherited) {
    UNUSED;
    if (cur_ev_obj < 0 || !f->self) return v_undef();
    int parent = G.obj[cur_ev_obj].parent, def = -1;
    int code = find_event(parent, cur_ev_type, cur_ev_sub, &def);
    if (code < 0) return v_undef();
    int so = cur_ev_obj; cur_ev_obj = def;
    vm_run(code, f->self, f->other, 0, NULL);
    cur_ev_obj = so;
    return v_undef();
}
NF(asset_get_index) {
    UNUSED; if (argc < 1 || a[0].t != T_STR) return v_real(-1);
    const char *n = a[0].u.s->s; int r;
    if ((r = find_obj(n)) >= 0) return v_real(r);
    if ((r = find_sprite(n)) >= 0) return v_real(r);
    if ((r = find_room(n)) >= 0) return v_real(r);
    return v_real(-1);
}
NF(view_get_camera) { UNUSED; return v_real(A(0)); }

typedef struct { const char *name; NativeFn fn; } NTab;
static const NTab ntab[] = {
    {"floor", nf_floor}, {"ceil", nf_ceil}, {"round", nf_round}, {"abs", nf_abs}, {"sign", nf_sign}, {"sqrt", nf_sqrt}, {"sin", nf_sin}, {"cos", nf_cos},
    {"power", nf_power}, {"min", nf_min}, {"max", nf_max}, {"lengthdir_x", nf_lengthdir_x}, {"lengthdir_y", nf_lengthdir_y},
    {"point_direction", nf_point_direction}, {"point_distance", nf_point_distance}, {"point_in_rectangle", nf_point_in_rectangle},
    {"random", nf_random}, {"random_range", nf_random_range}, {"irandom", nf_irandom}, {"irandom_range", nf_irandom_range}, {"choose", nf_choose},
    {"randomize", nf_randomize}, {"is_undefined", nf_is_undefined}, {"string", nf_string}, {"real", nf_real},
    {"string_length", nf_string_length}, {"string_char_at", nf_string_char_at}, {"string_delete", nf_string_delete},
    {"string_replace_all", nf_string_replace_all}, {"string_hash_to_newline", nf_string_hash_to_newline},
    {"array_length_1d", nf_array_length_1d}, {"@@NewGMLArray@@", nf_newarray}, {"@@This@@", nf_this_}, {"@@Other@@", nf_other_}, {"method", nf_method},
    {"show_debug_message", nf_show_debug_message}, {"get_timer", nf_get_timer}, {"room_goto", nf_room_goto},
    {"display_get_width", nf_display_w}, {"display_get_height", nf_display_h}, {"os_get_language", nf_os_get_language},
    {"object_get_name", nf_object_get_name}, {"object_get_parent", nf_object_get_parent}, {"object_get_mask", nf_object_get_mask},
    {"sprite_get_number", nf_sprite_get_number}, {"instance_create_depth", nf_instance_create_depth}, {"instance_destroy", nf_instance_destroy},
    {"instance_number", nf_instance_number}, {"instance_find", nf_instance_find}, {"event_inherited", nf_event_inherited}, {"asset_get_index", nf_asset_get_index},
    {"view_get_camera", nf_view_get_camera}, {"game_end", nf_game_end},
    {"instance_deactivate_all", nf_instance_deactivate_all}, {"instance_activate_all", nf_instance_activate_all},
    {"instance_deactivate_object", nf_instance_deactivate_object}, {"instance_activate_object", nf_instance_activate_object},
    {"instance_deactivate_region", nf_instance_deactivate_region}, {"instance_activate_region", nf_instance_activate_region},

    {NULL, NULL}
};
static const char *stubPrefix[] = {
    "steam_", "achievement_", "audio_", "draw_", "gamepad_", "window_", "display_", "device_", "os_", "layer_", "camera_", "view_", "surface_", "shader_",
    "gpu_", "buffer_", "file_", "ini_", "font_", "sprite_", "keyboard_", "mouse_", "json_", "ds_", "show_", "get_integer", "screen_", "instance_activate",
    "instance_deactivate", "move_", "application_", "place_meeting", "position_meeting", "game_end", "game_restart", NULL
};
NativeFn native_lookup(const char *name) {
    NativeFn dn = draw_native_lookup(name);
    if (dn) return dn;
    dn = collide_native_lookup(name);
    if (dn) return dn;
    dn = input_native_lookup(name);
    if (dn) return dn;
    dn = save_native_lookup(name);
    if (dn) return dn;
    dn = audio_native_lookup(name);
    if (dn) return dn;
    dn = ds_native_lookup(name);
    if (dn) return dn;
    for (int i = 0; ntab[i].name; i++) if (!strcmp(ntab[i].name, name)) return ntab[i].fn;
    for (int i = 0; stubPrefix[i]; i++) if (!strncmp(name, stubPrefix[i], strlen(stubPrefix[i]))) return nf_zero;
    return NULL;
}
void builtins_init(void) { start_clock = clock(); }

void builtins_report(void) {
    int nm = 0, ns = 0;
    printf("---- builtin functions called by the game but NOT implemented (missing) ----\n");
    for (uint32_t i = 0; i < G.nfunc; i++)
        if (G.func[i].calls > 0 && G.func[i].code < 0 && !G.func[i].native) { printf("  %-40s %d calls\n", str_at(G.funcName[i]), G.func[i].calls); nm++; }
    printf("---- stubbed (return 0): ----\n");
    for (uint32_t i = 0; i < G.nfunc; i++)
        if (G.func[i].calls > 0 && G.func[i].native == nf_zero) { printf("  %-40s %d calls\n", str_at(G.funcName[i]), G.func[i].calls); ns++; }
    printf("(%d missing, %d stubbed)\n", nm, ns);
}
