// dw.h - portable core of the GameMaker-bytecode runtime. Builds on Linux (headless tests) and PSP.
#ifndef DW_H
#define DW_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "real.h"

// ---------------------------------------------------------------- values
typedef struct Value Value;
typedef struct DwStr { int32_t rc, len; char s[1]; } DwStr;
typedef struct DwArr { int32_t rc, len, cap; Value *v; } DwArr;
enum { T_UNDEF = 0, T_REAL, T_STR, T_ARR, T_ARRW /* borrowed, writable */, T_FUNC };
struct Value {
    uint8_t t;
    union { real r; DwStr *s; DwArr *a; struct { int32_t fn, inst; } f; } u;
};

Value v_strn(const char *p, int len);
Value v_cstr(const char *p);
DwStr *v_tostr(Value v);              // returns a new reference (caller frees with str_release)
int v_equal(Value a, Value b);
int v_compare(Value a, Value b);      // <0, 0, >0 (strings by strcmp, otherwise numeric)
DwArr *arr_new(int n);
void arr_release(DwArr *a);
DwArr *arr_clone(DwArr *a);
Value *arr_slot(DwArr *a, int i);     // grows
int fmt_real(real d, char *buf);

// hot value helpers are inline: they sit on every VM instruction (function calls + 12-byte struct returns are expensive on MIPS)
static inline Value v_undef(void) { Value v; v.t = T_UNDEF; v.u.s = NULL; return v; }
static inline Value v_real(real d) { Value v; v.t = T_REAL; v.u.r = d; return v; }
static inline void str_release(DwStr *s) { if (--s->rc == 0) free(s); }
static inline Value v_copy(Value v) { if (v.t == T_STR) v.u.s->rc++; else if (v.t == T_ARR) v.u.a->rc++; return v; }
static inline void v_free(Value v) { if (v.t == T_STR) str_release(v.u.s); else if (v.t == T_ARR) arr_release(v.u.a); }
static inline int v_truthy(Value v) { return v.t == T_REAL && v.u.r >= 0.5f; }
static inline real v_num(Value v) { return v.t == T_REAL ? v.u.r : (v.t == T_FUNC ? (real)v.u.f.fn : (real)0); }

// ---------------------------------------------------------------- pack data (see tools/PackCode.csx, PackGfx.csx)
typedef struct Ins { uint8_t op, t1, t2, x; int16_t inst; uint16_t ref; int32_t a, b; } Ins;
typedef struct CodeEnt { int32_t name, root, start, first, count; uint16_t args, locals; } CodeEnt;
typedef struct VarRec { int32_t name, itype, vid; } VarRec;
typedef struct EvRec { uint8_t type, pad; uint16_t pad2; int32_t sub, code; } EvRec;
typedef struct ObjDef { int32_t name, sprite, mask, parent, depth; uint8_t visible, solid, persistent, pad; int32_t nev; EvRec *ev; } ObjDef;
typedef struct ViewDef { int32_t enabled, vx, vy, vw, vh, px, py, pw, ph, bx, by, sx, sy, follow; } ViewDef;
typedef struct RoomInst { int32_t obj, x, y, id, creation; float sx, sy; uint32_t color; float rot, imgspeed; int32_t imgindex, precreate, depth; } RoomInst;
typedef struct RoomLayer { int32_t name; uint32_t id; int32_t type, depth; float xoff, yoff, hspeed, vspeed; int32_t visible; int32_t spr, tileh, tilev, stretch; uint32_t color; int32_t fg; } RoomLayer;
typedef struct RoomDef {
    int32_t name; uint32_t w, h, speed; int32_t persistent; uint32_t bgcolor; int32_t drawbg, creation;
    ViewDef view[8];
    uint32_t ninst; RoomInst *inst;
    uint32_t nlayer; RoomLayer *layer;
} RoomDef;

typedef struct ItemDef { uint32_t first; uint16_t count; int16_t tx, ty; uint16_t tw, th, bw, bh, sw, sh; } ItemDef;
typedef struct TileDef { uint8_t page; uint16_t u, v, w, h, dx, dy; } TileDef;
typedef struct Glyph { uint16_t ch; int16_t sx, sy, sw, sh, shift, off; } Glyph;
typedef struct FontDef { int32_t name, item; float em; int32_t lineh; int nglyph; Glyph *g; const Glyph **lut; } FontDef;      // lut: glyph by character code for codes below 256 (built on first use)
// GameMaker shader reduced to a colour function (tools/PackShaders.csx, shade.c). kind: 0 none | 1 classifier (texel -> L/M/D/S) | 2 white silhouette | 3 red stripes. col[] are numerators over 256.
typedef struct ShaderDef { uint8_t kind, flags, period; uint16_t gthr, step; uint16_t col[4][3]; } ShaderDef;

typedef struct Game {
    uint8_t *strBlob; uint32_t nstr; const uint32_t *strOff;
    DwStr **strCache;
    uint32_t nvar; const VarRec *vars; int16_t *vbi;          // vbi: builtin id per variable or -1
    uint32_t nfunc; const int32_t *funcName;
    struct FuncMeta *func;
    uint32_t ncode; uint32_t ninstr; const CodeEnt *code; const Ins *ins;
    uint32_t nobj; ObjDef *obj;
    uint32_t nroom; RoomDef *room;
    uint32_t nspr; struct SpriteDef *spr;
    uint32_t nsound; int32_t *soundName;
    int32_t *roomOrder; uint32_t nroomOrder;
    int32_t *globalInit; uint32_t nglobalInit;
    uint8_t *pages; uint32_t npages; uint32_t pal[256];
    uint32_t nitem; ItemDef *item; uint32_t ntile; TileDef *tile;
    uint32_t nfont; FontDef *font;
    uint32_t nshader; ShaderDef *shader;      // pack/shaders.bin (optional)
    int winW, winH;
    int ctlPage, ctlW, ctlH;          // optional PSP controls picture (pack/controls.bin), an extra atlas page; ctlW == 0 when absent
    int introPage, introW, introH;    // optional second boot picture (dw_intro_file, NULL = none: the old "turn your PSP sideways" page is not used), another extra atlas page; introW == 0 when absent
} Game;
extern Game G;

typedef struct SpriteDef { const uint8_t *rec; const char *nameStr; int nameLen; int w, h, ox, oy, ml, mr, mt, mb, frames; const uint8_t *frameItems; int bbmode; int nmask, maskw, maskh; const uint8_t **mask; float animSpeed; int animType; int sepmask; } SpriteDef;

extern const char *dw_controls_file;                  // name of the optional controls picture inside the pack (default "controls.bin"; sideways play uses "controls_side.bin")
extern const char *dw_intro_file;                     // name of the optional boot-screen picture inside the pack ("intro.bin")
extern int dw_ctl_hide;                                        // main.c sets it once its boot screens showed the controls: the game's own controls screen is skipped
int pack_load(const char *dir);
const char *str_at(int idx);          // constant string (NUL-terminated)
DwStr *str_const(int idx);            // cached immortal DwStr
int find_code(const char *name);
int find_func(const char *name);
int find_obj(const char *name);
int find_sprite(const char *name);
int find_room(const char *name);

// ---------------------------------------------------------------- instances / world
typedef struct VarSlot { int32_t key; Value v; } VarSlot;
typedef struct VarMap { VarSlot *s; int cap, n; int inl; } VarMap;      // inl: s points at caller-owned inline storage, not the heap
Value *vm_find(VarMap *m, int key);
Value *vm_slot(VarMap *m, int key);   // creates
void vm_clear(VarMap *m);

typedef struct Inst {
    int32_t id, obj;
    uint8_t dead, persistent, visible, solid, created, pad;
    real x, y, xprev, yprev, xstart, ystart;
    real hspeed, vspeed, speed, direction, friction, gravity, gravity_dir;
    int32_t sprite, mask;
    real image_index, image_speed, image_xscale, image_yscale, image_angle, image_alpha;
    uint32_t image_blend;
    real depth;
    int32_t alarm[12];
    VarMap vars;
} Inst;

// Inst.dead: 0 alive | 1 destroyed (freed at end of frame) | 2 deactivated by instance_deactivate_object/_region (moved to W.park at end of frame;
// no events, collision, counting or drawing until instance_activate_* wakes it) | 3 frozen by instance_deactivate_all (pause: not stepped, still drawn)
typedef struct World {
    Inst **inst; int ninst, capinst;
    Inst **park; int npark, cappark, parkPending; long parkedTotal, wokenTotal;     // deactivated (culled) instances, kept out of every per-frame loop
    int nextId;
    int room, nextRoom;
    VarMap globals;
    int viewCam[8];
    real roomW, roomH, roomSpeed;
    int frame;
    real bgcolor; int drawbg;
} World;
extern World W;
// collide.c class index for collision queries: every index lives in a slot (0..7) with its own epoch and stays valid while that epoch is unchanged. dw_idx_mask[obj] has bit s set when objects
// of that type belong to the class indexed in slot s; every change that can add, remove or move an instance calls geom_dirty (or dw_idx_reset for everything at once).
extern uint8_t *dw_idx_mask; extern unsigned dw_idx_slot_epoch[8]; extern int dw_idx_off, dw_idx_check; extern unsigned dw_idx_builds, dw_idx_served, dw_idx_bad;
void dw_idx_reset(void);
static inline void geom_dirty(const Inst *i) { if (dw_idx_mask && (uint32_t)i->obj < G.nobj) { unsigned m = dw_idx_mask[i->obj]; for (int b = 0; m; b++, m >>= 1) if (m & 1) dw_idx_slot_epoch[b]++; } }

Inst *inst_create(int obj, real x, real y, real depth, int useDepth);
void inst_destroy(Inst *i);
Inst *inst_by_id(int id);
Inst *inst_first_of(int obj);          // first live instance of obj (or any child object)
int obj_is_a(int obj, int ancestor);
const uint8_t *obj_desc_row(int ancestor);   // bitset over objects: bit o set when o is `ancestor` or one of its children (NULL if ancestor is not an object)
int find_event(int obj, int type, int sub, int *definedIn);
void run_event(Inst *i, int type, int sub, Inst *other);
extern uint64_t (*dw_probe_hard)(void), (*dw_probe_soft)(void);   // harness only (DW_DRAWPROBE): per Draw event, did the game state / the draw state change?
extern uint32_t *dw_probe_runs, *dw_probe_hardn, *dw_probe_softn;
uint32_t dw_rng_state(void);
uint64_t dw_draw_state_hash(void);
extern uint32_t *dw_ev_us, *dw_ev_n;     // world.c profiler: per event code entry
void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other);      // run_event once the event is known (find_event)
typedef int (*EvFast)(Inst *self);
real dw_lengthdir_x(real len, real dir); real dw_lengthdir_y(real len, real dir);                  // builtins.c: the GML functions as plain C (used by native events)
real dw_point_direction(real x1, real y1, real x2, real y2); real dw_irandom_range(real a, real b);
int vm_global_real(int key, real *out);                                                             // vm.c: a global as the game reads it (port overrides included), if it is a number
int dw_gem_init(void); int dw_gem_step(Inst *self);                                                // collide.c: native objCurrency Step_0 (the gems)
extern unsigned dw_gem_hit, dw_gem_miss;
real dw_random_range(real a, real b); int dw_rnd_index(int n);
int dw_torch_init(void); int dw_torch_step(Inst *self); int dw_torch_draw(Inst *self); extern unsigned dw_tf_hit[2], dw_tf_miss[2];        // collide.c: native TorchFire events
int dw_misc_init(void); int dw_chain_step(Inst *self); int dw_chain_draw(Inst *self); int dw_spike_step(Inst *self); extern unsigned dw_ms_hit[3], dw_ms_miss[3];     // collide.c: native Chain / spikeTrap events
void dw_draw_self(Inst *i);                                                                                      // draw.c
void dw_draw_sprite(int spr, real sub, real x, real y);                                                           // draw.c
extern EvFast *dw_fast;                // fast.c: native fast paths per code entry (NULL = none)
extern int dw_fast_off;
extern int dw_dryskip_off;                // 1: every Draw event and drawing script also runs on dry frames (A/B checks)
extern uint8_t *dw_dryskip_code, *dw_dryskip_fn;      // per code entry / function: skipped while dw_dry (fast.c dw_dryskip_init)
void fast_init(void);
void fast_report(void);
void world_init(void);
void game_start(void);
void room_goto_now(int room);
void world_frame(int draw);             // draw: 0 = logic only, 1 = logic and a drawn frame, 2 = logic and the Draw events without drawing anything (dw_dry)
extern int dw_dry;                     // draw.c: set by world_frame(2) while the Draw events run
void world_cleanup(void);              // end-of-frame cleanup only (self-tests)
extern uint32_t (*dw_clock_us)(void);       // optional microsecond clock; when set, world_frame and native calls are timed (dbg.cfg bit 16 on PSP)
extern uint32_t dw_phase_us[8];          // time per frame phase: 0 begin step, 1 alarms, 2 step, 3 movement, 4 collisions, 5 end step, 6 draw
void inst_park(Inst *i);               // instance_deactivate_*: marks i deactivated (moved out of W.inst at end of frame)
typedef int (*InstPred)(const Inst *i, const void *ctx);
int inst_activate_where(InstPred pred, const void *ctx);   // instance_activate_*: wakes every deactivated instance for which pred is true; returns the count
int inst_bounds(const Inst *i, int *l, int *t, int *r, int *b);   // collision box at the current position (r,b exclusive); 0 if it has no mask
void set_speed_dir(Inst *i);           // recompute hspeed/vspeed from speed/direction
void set_hv(Inst *i);                  // recompute speed/direction from hspeed/vspeed
void sprite_animate(Inst *i);           // advance image_index one step (wraps, raises Animation End)

// ---------------------------------------------------------------- vm
typedef struct Frame {
    Inst *self, *other;
    VarMap loc;
    int argc; const Value *argv;
    int code;
} Frame;
typedef Value (*NativeFn)(Frame *f, int argc, Value *argv);
typedef struct FuncMeta { NativeFn native; int32_t code; int32_t calls; uint32_t us; } FuncMeta;       // us: time spent in the native (profiler only)

typedef int (*VmHook)(Frame *f, const Ins *in);       // native stand-in for a patched stretch of bytecode (opcode 0xF0, fast.c): returns 1 when it did the work and the code continues at in->b
extern VmHook dw_vm_hook[8];
Value vm_run(int code, Inst *self, Inst *other, int argc, const Value *argv);
Value vm_call_func(int fn, Inst *self, Inst *other, int argc, const Value *argv);
void vm_error(const char *fmt, ...);
int vm_patch_pushi(const char *codeName, int from, int to);   // patch an integer literal in the loaded game code; returns the count changed
void dw_hud_numbers_only(void);        // PSP compact HUD: charge meter drawn as just the red square with the number (see draw.c)
extern int vm_errors;
extern int vm_budget_hit;

// drawing (draw.c)
void draw_configure(int screenW, int screenH, real scale);   // screen size in pixels; scale = screen pixels per game pixel
void draw_room_start(void);
int draw_tile_count(void);
int dw_debug_side_teleport(real maxdy);   // debug aid: move the player and camera into the nearest left side room (1 = done)
void draw_frame(void);                 // background, Draw events, Draw GUI events, present
void draw_cam_update(void);            // apply view follow-object rules
NativeFn draw_native_lookup(const char *name);
NativeFn collide_native_lookup(const char *name);
NativeFn trophy_native_lookup(const char *name);        // trophy.c
NativeFn input_native_lookup(const char *name);
NativeFn save_native_lookup(const char *name);
NativeFn audio_native_lookup(const char *name);
NativeFn ds_native_lookup(const char *name);       // ds_list_* and ds_map_* (ds.c)
void audio_init(const char *dir);                  // loads pack/audio.bin (silent if it is missing)
int audio_mix(int16_t *out, int frames);           // stereo interleaved, 44.1 kHz; thread-safe
void audio_psp_start(void);                        // PSP only: starts the mixer thread (audio_psp.c)
void input_set(uint32_t mask, real lh, real lv, real rh, real rv);   // call once per frame before world_frame
void collide_events(int n0);
real draw_cam_get(int cam, int what);

// builtin variables / functions (builtins.c)
void builtins_init(void);
Value bi_get(int id, Inst *i, int idx);
void bi_set(int id, Inst *i, int idx, Value v);
int bi_lookup(const char *name);       // -1 if not a builtin variable
int bi_is_global(int id);
NativeFn native_lookup(const char *name);
NativeFn script_override(const char *name);        // native replacing the GML script "gml_Script_<name>" (or NULL)
extern int dw_quit;                                  // set by game_end(): the platform loop should leave after the current frame
extern void (*dw_sleep_hook)(int ms);               // platform delay for sleep(); NULL = ignore
void builtins_report(void);
extern int cur_ev_obj, cur_ev_type, cur_ev_sub;   // for event_inherited


// shaders as palette remaps (shade.c)
void shade_frame_begin(void);                          // per frame: picks the colour theme the game has selected (global.shaderType)
void shade_set(int shader);                            // shader_set
void shade_reset(void);                                // shader_reset
const uint32_t *shade_pal(uint32_t *rgb, real *alpha, unsigned *gen);   // palette for a textured draw; may replace the tint and alpha (a shader ignores them)
uint32_t shade_rgb(uint32_t rgb);                      // a flat colour (rectangle, line, clear) through the active theme
int shade_stripe(int *period, int *step1000);          // column filter of the active shader (afterimage), 0 if none
uint32_t shade_eval(int shader, uint32_t abgr, int keepAlpha);        // one palette entry through a shader (self-tests)
extern unsigned shade_rebuilds, shade_sets[8];


#endif
