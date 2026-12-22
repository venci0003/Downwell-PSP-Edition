// gfx_psp.c - sceGu backend. Atlas pages are 8bpp (T8 + 256-entry CLUT) textures in RAM; surfaces are 8888 render targets in VRAM.
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspge.h>
#include <malloc.h>
#include <math.h>
#include "dw.h"
#include "gfx.h"

#define SCR_W 480
#define SCR_H 272
#define BUF_W 512
#define FB0 0x0
#define FB1 0x88000
#define VRAM_FREE_START 0x110000
#define VRAM_END 0x200000
#define MAX_SURF 16

static unsigned int __attribute__((aligned(16))) list[262144];

typedef struct { unsigned short u, v; unsigned int color; short x, y, z, pad; } VtxS;      // 16 bytes
typedef struct { unsigned short u, v; unsigned int color; float x, y, z; } VtxF;            // 20 bytes
typedef struct { unsigned int color; short x, y, z, pad; } VtxCS;                            // 12 bytes
typedef struct { unsigned int color; float x, y, z; } VtxCF;                                 // 16 bytes

// empty = 1: the surface is KNOWN to be fully transparent (see gfx_clear / gfx_surface). Contents of new surface VRAM are unknown, so it starts at 0.
typedef struct { int used, w, h, stride, empty; unsigned vram, size; } PSurf;
static PSurf surf[MAX_SURF];
unsigned gfx_vram_top = VRAM_FREE_START;
#define vram_top gfx_vram_top

static int cur_target = 0, draw_fb = FB0, blend_mode = BM_NORMAL;
static int texmode = -1, cur_page = -1, cur_surf = -1;
static int sc_on = 0, sc_x = 0, sc_y = 0, sc_w = SCR_W, sc_h = SCR_H;
// The GE only runs what is between sceGuStart and sceGuFinish. The game's Step events also touch surfaces (it clears all its effect layers there, between two frames), and commands issued then land past the end of the
// finished list and never execute. So outside a frame a surface clear is remembered and done first thing in the next frame, and other draws are dropped.
static int in_frame = 0, in_replay = 0;      // in_replay: gfx_frame_begin is re-issuing the clears queued between frames (not new requests from the game)
static struct { int valid; uint32_t rgb; real alpha; } pclear[MAX_SURF];
static const uint32_t *cur_pal = NULL; static unsigned cur_gen = 0;      // palette the GE will use for the next textured draw

static int pow2(int v) { int p = 8; while (p < v) p <<= 1; return p; }

// Sideways play. The player holds the console turned so its left side is down; the engine then draws on a portrait screen (SCR_H wide, SCR_W tall) and every draw on the screen target is mapped to the real
// framebuffer here: virtual (x, y) -> real (SCR_W - y, x). Surfaces are never rotated (they are only ever read back as textures), so only the screen target changes.
static int g_rot = 0;
void gfx_set_rotation(int on) { g_rot = on ? 1 : 0; }
#define ROT_ON() (g_rot && cur_target == 0)

int gfx_init(int w, int h) {
    (void)w; (void)h;
    memset(surf, 0, sizeof surf);
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)FB0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)FB1, BUF_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_BLEND);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    return 0;
}

static int sa_key = -1;                                    // destination-alpha state last sent for the current surface target (-1 = unknown)
static void apply_blend(void) {
    sa_key = -1;                                           // the alpha rule depends on the blend mode
    switch (blend_mode) {
    case BM_ADD: sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0xFFFFFFFF); break;
    case BM_SUBTRACT: sceGuBlendFunc(GU_REVERSE_SUBTRACT, GU_SRC_ALPHA, GU_FIX, 0, 0xFFFFFFFF); break;
    case BM_MAX: sceGuBlendFunc(GU_MAX, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0); break;
    default: sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0); break;
    }
}
// Destination alpha. The alpha channel of an 8888 target is the PSP's stencil buffer: it is written only while the stencil test is enabled (measured on PPSSPP: with the test off every draw and clear leaves alpha at 0,
// so any surface read back as a texture with alpha, like the gem / halo / dissipate layers, came out fully transparent). GameMaker also applies the blend equation to alpha, which the PSP cannot do. Draws into a
// surface therefore run with the stencil test on and an alpha test (transparent texels must not write anything):
//   normal / add / max : alpha = source alpha          stencil ALWAYS ref=source alpha, REPLACE (an overlapping draw must still paint, so no max())
//   subtract           : alpha = 0 under every visible texel  (GM subtracts the alpha too, which cuts holes into the layer below)
// The screen has the stencil and alpha tests off.
static void surf_alpha(unsigned a8) {
    int key = blend_mode == BM_SUBTRACT ? 256 : (int)a8;
    if (key == sa_key) return;
    sa_key = key;
    if (blend_mode == BM_SUBTRACT) { sceGuStencilFunc(GU_ALWAYS, 0, 0xFF); sceGuStencilOp(GU_KEEP, GU_KEEP, GU_ZERO); }
    else { sceGuStencilFunc(GU_ALWAYS, (int)a8, 0xFF); sceGuStencilOp(GU_KEEP, GU_KEEP, GU_REPLACE); }
}
static void apply_target(void) {
    if (!in_frame) return;
    sa_key = -1;
    if (cur_target == 0) {
        sceGuDisable(GU_STENCIL_TEST); sceGuDisable(GU_ALPHA_TEST);
        sceGuDrawBufferList(GU_PSM_8888, (void *)draw_fb, BUF_W);
        sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
        sceGuViewport(2048, 2048, SCR_W, SCR_H);
        if (sc_on) {                                        // sceGuScissor takes unsigned coordinates: clamp to the screen (a view taller than the screen has a negative y)
            int rx = sc_x, ry = sc_y, rw = sc_w, rh = sc_h;
            if (g_rot) { rx = SCR_W - (sc_y + sc_h); ry = sc_x; rw = sc_h; rh = sc_w; }       // the scissor is kept in engine (portrait) coordinates
            int x0 = rx < 0 ? 0 : rx, y0 = ry < 0 ? 0 : ry, x1 = rx + rw > SCR_W ? SCR_W : rx + rw, y1 = ry + rh > SCR_H ? SCR_H : ry + rh;
            if (x1 <= x0 || y1 <= y0) { x0 = y0 = 0; x1 = y1 = 1; }
            sceGuScissor(x0, y0, x1 - x0, y1 - y0);          // sceGuScissor(x, y, WIDTH, HEIGHT), not corners: passing corners left everything right of the game strip unclipped
        } else sceGuScissor(0, 0, SCR_W, SCR_H);
    } else {
        PSurf *s = &surf[cur_target];
        sceGuEnable(GU_STENCIL_TEST); sceGuEnable(GU_ALPHA_TEST); sceGuAlphaFunc(GU_GREATER, 0, 0xFF);
        sceGuDrawBufferList(GU_PSM_8888, (void *)s->vram, s->stride);
        sceGuOffset(2048 - (s->w / 2), 2048 - (s->h / 2));
        sceGuViewport(2048, 2048, s->w, s->h);
        sceGuScissor(0, 0, s->w, s->h);
    }
}

char gfx_shot_path[128] = "";
int png_write_rgba(const char *path, int w, int h, const uint8_t *rgba, int stride, int opaque);
unsigned gfx_t_begin = 0, gfx_us_draw = 0, gfx_us_gpu = 0, gfx_us_vs = 0, gfx_n_tex = 0, gfx_n_bind = 0, gfx_skip_draw = 0;
unsigned gfx_n_blit = 0, gfx_n_blit_skip = 0, gfx_n_clear = 0, gfx_n_clear_skip = 0;      // surface blits / clears asked for, and how many were skipped because the surface was empty
// Pipelining. The GE runs a finished display list by itself, so the CPU need not wait for it: gfx_frame_end only submits (sceGuFinish) and the game logic of the next frame runs while the GPU draws this one. The wait for the
// GE, the vertical-blank sync and the buffer swap ("present") happen at the start of the next frame, before its list is built (one list buffer is enough because of that wait). gfx_pipeline = 0 (dbg.cfg bit 8192) waits at
// the end of every frame instead. On a real PSP, measured: CPU and GPU were taking turns (logic ~15 ms + draw ~17 ms + GPU ~15 ms per gameplay frame).
int gfx_pipeline = 1;
static int pending = 0; static unsigned pend_draw_us = 0, t_list0 = 0, last_swap_vc = 0;
static void present(void) {
    unsigned c0 = sceKernelGetSystemTimeLow();
    sceGuSync(0, 0);                                  // the GE has finished the last list
    unsigned c = sceKernelGetSystemTimeLow();
    if (gfx_shot_path[0]) {
        const uint8_t *fb = (const uint8_t *)(((unsigned)sceGeEdramGetAddr() | 0x40000000u) + draw_fb);   /* uncached mirror */
        png_write_rgba(gfx_shot_path, SCR_W, SCR_H, fb, BUF_W * 4, 1);
        gfx_shot_path[0] = 0;
    }
    // The wait for the vertical blank is only there to hold the game to 60 pictures a second. When a blank has already gone by since the last swap (a pass that took more than 16.7 ms: every busy room) it is pure
    // waste, on average half a blank per picture, so the swap is made at once (sceGuSwapBuffers only queues the flip for the next blank; it does not block).
    if (sceDisplayGetVcount() == last_swap_vc) sceDisplayWaitVblankStart();
    unsigned d = sceKernelGetSystemTimeLow();
    gfx_us_draw += pend_draw_us; gfx_us_gpu += c - c0; gfx_us_vs += d - c;      // gpu = time spent WAITING for the GE (0 when it was already done)
    sceGuSwapBuffers();
    last_swap_vc = sceDisplayGetVcount();
    draw_fb = (draw_fb == FB0) ? FB1 : FB0;
    pending = 0;
}
void gfx_flush(void) { if (pending) present(); }
void gfx_frame_begin(void) {
    gfx_t_begin = sceKernelGetSystemTimeLow();
    if (pending) present();
    t_list0 = sceKernelGetSystemTimeLow();
    sceGuStart(GU_DIRECT, list);
    in_frame = 1;
    cur_target = 0; texmode = -1; cur_page = -1; cur_surf = -1; blend_mode = BM_NORMAL;
    sceGuDisable(GU_TEXTURE_2D);                      // texmode -1 means untextured: make the GE agree (the last frame ended with texturing on, so the first flat-colour draw sampled a stale texture)
    apply_target();
    sceGuEnable(GU_BLEND);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuClutMode(GU_PSM_8888, 0, 0xff, 0);
    cur_pal = NULL;                                   // the first textured draw loads its palette (gfx_palette)
    apply_blend();
    in_replay = 1;
    for (int i = 1; i < MAX_SURF; i++) if (pclear[i].valid) {      // clears the game asked for between frames
        pclear[i].valid = 0;
        if (!surf[i].used) continue;
        cur_target = i; apply_target();
        gfx_clear(pclear[i].rgb, pclear[i].alpha);
    }
    in_replay = 0;
    if (cur_target) { cur_target = 0; apply_target(); }
}
void gfx_frame_end(void) {
    in_frame = 0;
    unsigned a = sceKernelGetSystemTimeLow();
    sceGuFinish();                                    // the GE starts on the list now
    pend_draw_us = a - t_list0; pending = 1;
    if (!gfx_pipeline) present();
}

unsigned gfx_surf_fail = 0;
int gfx_surf_create(int w, int h) {
    if (w <= 0 || h <= 0 || w > 512 || h > 512) { gfx_surf_fail++; return 0; }
    int stride = (w + 31) & ~31;                       // tight stride: VRAM is only 960 KB free, five 160x284 surfaces must fit
    unsigned size = ((unsigned)stride * h * 4 + 0x3F) & ~0x3Fu;
    for (int i = 1; i < MAX_SURF; i++) if (!surf[i].used && surf[i].vram && surf[i].w == w && surf[i].h == h) { surf[i].used = 1; surf[i].empty = 0; return i; }   // reuse freed slot of the same size (old contents)
    for (int i = 1; i < MAX_SURF; i++) if (!surf[i].used && !surf[i].vram) {
        if (vram_top + size > VRAM_END) { gfx_surf_fail++; return 0; }
        surf[i].used = 1; surf[i].empty = 0; surf[i].w = w; surf[i].h = h; surf[i].stride = stride; surf[i].vram = vram_top; surf[i].size = size;
        vram_top += size;
        return i;
    }
    return 0;
}
void gfx_surf_free(int id) { if (id > 0 && id < MAX_SURF) { surf[id].used = 0; if (cur_target == id) { cur_target = 0; apply_target(); } } }
void gfx_surfaces_reset(void) { memset(surf, 0, sizeof surf); memset(pclear, 0, sizeof pclear); vram_top = VRAM_FREE_START; cur_target = 0; cur_surf = -1; }      // debug aid (dbg.cfg bit 256): forget every surface and release all surface VRAM
int gfx_surf_exists(int id) { return id == 0 || (id > 0 && id < MAX_SURF && surf[id].used); }
int gfx_surf_w(int id) { return id == 0 ? (g_rot ? SCR_H : SCR_W) : (gfx_surf_exists(id) ? surf[id].w : 0); }
int gfx_surf_h(int id) { return id == 0 ? (g_rot ? SCR_W : SCR_H) : (gfx_surf_exists(id) ? surf[id].h : 0); }

void gfx_target(int id) {
    if (!gfx_surf_exists(id) || id == cur_target) return;
    cur_target = id;
    if (!in_frame) return;                              // between frames only the bookkeeping follows the game (queued clears need to know the target)
    apply_target();
    if (id != 0) { /* make sure later reads of this surface see fresh data */ }
    else { sceGuTexFlush(); sceGuDisable(GU_TEXTURE_2D); cur_surf = -1; cur_page = -1; texmode = -1; }       // back on the screen: texturing really off, like texmode says
}
void gfx_scissor(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) { sc_on = 0; } else { sc_on = 1; sc_x = x; sc_y = y; sc_w = w; sc_h = h; }
    if (cur_target == 0) apply_target();
}
void gfx_blend(int mode) { blend_mode = mode; if (in_frame) apply_blend(); }

// Loads a 256-entry colour table. The copy goes into the display list itself (like vertices), so the GE reads it in order and the caller may rebuild its table afterwards.
void gfx_palette(const uint32_t *pal, unsigned gen) {
    if (!in_frame) return;
    if (pal == cur_pal && gen == cur_gen) return;
    cur_pal = pal; cur_gen = gen;
    unsigned *p = (unsigned *)(((unsigned)sceGuGetMemory(256 * 4 + 16) + 15) & ~15u);     // CLUT base must be 16-byte aligned
    memcpy(p, pal, 256 * 4);
    sceGuClutLoad(32, p);
}

static unsigned color_of(uint32_t rgb, real alpha) {
    int a = (int)(alpha * 255.0 + 0.5); if (a < 0) a = 0; if (a > 255) a = 255;
    return (rgb & 0xFFFFFF) | ((unsigned)a << 24);
}
static void use_untextured(void) { if (texmode != -1) { sceGuDisable(GU_TEXTURE_2D); texmode = -1; } }
static void use_page(int page) {
    if (texmode != 0) { sceGuEnable(GU_TEXTURE_2D); sceGuTexMode(GU_PSM_T8, 0, 0, 0); texmode = 0; cur_page = -1; }
    if (cur_page != page) { gfx_n_bind++; sceGuTexImage(0, 512, 512, 512, G.pages + (size_t)page * 512 * 512); cur_page = page; }
}
static void use_surface(int id) {
    PSurf *s = &surf[id];
    if (texmode != 1) { sceGuEnable(GU_TEXTURE_2D); sceGuTexMode(GU_PSM_8888, 0, 0, 0); texmode = 1; cur_surf = -1; }
    if (cur_surf != id) {
        sceGuTexFlush();
        sceGuTexImage(0, pow2(s->w), pow2(s->h), s->stride, (void *)((unsigned char *)sceGeEdramGetAddr() + s->vram));
        cur_surf = id; cur_page = -1;
    }
}

// Empty-surface tracking. The game clears its five effect layers every frame and blits them all to the screen, though most frames little or nothing was drawn into most of them, and each pass is a full 160 x 284 fill on
// the GPU (15-19 ms per frame measured on a real PSP, even on the near-empty logo screen). `empty` = the surface is known to be fully transparent: a draw into it clears the flag, a clear to alpha 0 sets it. A clear of an empty
// surface to alpha 0 changes nothing and is dropped, and so is blitting an empty surface (every texel has alpha 0, so normal / add / subtract blending leaves the target as it is; MAX is left alone because it ignores the factors).
// The Linux harness runs the same rule (gfx_soft.c) and checked it against the real pixels: 9 screenshots over 8,200 frames identical with and without it, 0 flag/pixel mismatches.
void gfx_clear(uint32_t rgb, real alpha) {
    int transparent = cur_target > 0 && cur_target < MAX_SURF && (color_of(rgb, alpha) >> 24) == 0;
    if (!in_frame) {
        if (cur_target > 0 && cur_target < MAX_SURF) {
            gfx_n_clear++;
            if (transparent && surf[cur_target].empty) { pclear[cur_target].valid = 0; gfx_n_clear_skip++; }      // it is empty already: also cancels a clear to a colour that was queued earlier
            else { pclear[cur_target].valid = 1; pclear[cur_target].rgb = rgb; pclear[cur_target].alpha = alpha; }
        }
        return;
    }
    if (cur_target > 0 && cur_target < MAX_SURF) {
        if (!in_replay) gfx_n_clear++;
        if (transparent && surf[cur_target].empty) { if (!in_replay) gfx_n_clear_skip++; return; }
        surf[cur_target].empty = transparent;
    }
    if (cur_target == 0 && !sc_on) {
        sceGuClearColor(color_of(rgb, alpha)); sceGuClear(GU_COLOR_BUFFER_BIT);
        return;
    }
    use_untextured();
    int w = cur_target ? surf[cur_target].w : SCR_W, h = cur_target ? surf[cur_target].h : SCR_H;      // real (unrotated) size of the target
    sceGuDisable(GU_BLEND);
    if (cur_target) { sceGuDisable(GU_ALPHA_TEST); sceGuStencilFunc(GU_ALWAYS, (int)(color_of(rgb, alpha) >> 24), 0xFF); sceGuStencilOp(GU_REPLACE, GU_REPLACE, GU_REPLACE); sa_key = -1; }      // a clear writes its alpha too (a transparent clear must really give alpha 0)
    VtxCS *v = (VtxCS *)sceGuGetMemory(2 * sizeof(VtxCS));
    v[0].color = v[1].color = color_of(rgb, alpha);
    v[0].x = 0; v[0].y = 0; v[0].z = 0; v[1].x = w; v[1].y = h; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
    if (cur_target) sceGuEnable(GU_ALPHA_TEST);
    sceGuEnable(GU_BLEND);
}

static inline int ipx(real v) { real w = v + 0.5f; int t = (int)w; return t - ((real)t > w); }      // floor(v + 0.5) without a libm call (this runs four times per sprite)
#define PACK16(lo, hi) ((uint32_t)(uint16_t)(lo) | ((uint32_t)(uint16_t)(hi) << 16))      // two 16-bit vertex fields in one word (little endian: lo is the first field)

// An axis-aligned sprite: texture rectangle (u0,v0)-(u1,v1) onto the target pixel box [x0,x1) x [y0,y1) (engine coordinates; u/v may be swapped to flip).
static void emit_box(int u0, int v0, int u1, int v1, int x0, int y0, int x1, int y1, unsigned col) {
        if (ROT_ON()) {
            // Rounded in engine coordinates first (so every kind of draw agrees on which pixels an edge falls on), then turned: engine x runs along the real y axis, engine y along the real x axis reversed. A sprite
            // cannot swap its texture axes, so this is a two-triangle strip with transposed texture coordinates. Corners: (real x, real y, u, v).
            int X0 = SCR_W - y1, X1 = SCR_W - y0, Y0 = x0, Y1 = x1;
            uint32_t *tv = (uint32_t *)sceGuGetMemory(4 * sizeof(VtxS));      // the list memory is uncached: four 32-bit stores per vertex (u,v | colour | x,y | z) instead of six narrow ones
            tv[0] = PACK16(u0, v1); tv[1] = col; tv[2] = PACK16(X0, Y0); tv[3] = 0;
            tv[4] = PACK16(u1, v1); tv[5] = col; tv[6] = PACK16(X0, Y1); tv[7] = 0;
            tv[8] = PACK16(u0, v0); tv[9] = col; tv[10] = PACK16(X1, Y0); tv[11] = 0;
            tv[12] = PACK16(u1, v0); tv[13] = col; tv[14] = PACK16(X1, Y1); tv[15] = 0;
            sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, 0, tv);
            return;
        }
        uint32_t *vt = (uint32_t *)sceGuGetMemory(2 * sizeof(VtxS));
        vt[0] = PACK16(u0, v0); vt[1] = col; vt[2] = PACK16(x0, y0); vt[3] = 0;
        vt[4] = PACK16(u1, v1); vt[5] = col; vt[6] = PACK16(x1, y1); vt[7] = 0;
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, vt);
}
// draws the local rect (0,0,w,h) of a texture region (u,v,w,h) through matrix m
static void quad(const real *m, int u, int v, int w, int h, unsigned col) {
    if (cur_target) { surf[cur_target].empty = 0; surf_alpha(col >> 24); }
    if (fabs(m[1]) < 1e-9 && fabs(m[2]) < 1e-9) {
        real xa = m[4], xb = m[4] + m[0] * w, ya = m[5], yb = m[5] + m[3] * h;
        int u0 = u, u1 = u + w, v0 = v, v1 = v + h;
        if (xb < xa) { real t = xa; xa = xb; xb = t; u0 = u + w; u1 = u; }
        if (yb < ya) { real t = ya; ya = yb; yb = t; v0 = v + h; v1 = v; }
        int x0 = ipx(xa), x1 = ipx(xb), y0 = ipx(ya), y1 = ipx(yb);
        if (x1 <= x0 || y1 <= y0) return;
        emit_box(u0, v0, u1, v1, x0, y0, x1, y1, col);
    } else {
        VtxF *vt = (VtxF *)sceGuGetMemory(6 * sizeof(VtxF));
        real px[4] = { 0, (real)w, 0, (real)w }, py[4] = { 0, 0, (real)h, (real)h };
        unsigned short tu[4] = { (unsigned short)u, (unsigned short)(u + w), (unsigned short)u, (unsigned short)(u + w) };
        unsigned short tv[4] = { (unsigned short)v, (unsigned short)v, (unsigned short)(v + h), (unsigned short)(v + h) };
        static const int idx[6] = { 0, 1, 2, 1, 3, 2 };
        for (int k = 0; k < 6; k++) {
            int i = idx[k];
            vt[k].u = tu[i]; vt[k].v = tv[i]; vt[k].color = col;
            real X = m[0] * px[i] + m[2] * py[i] + m[4], Y = m[1] * px[i] + m[3] * py[i] + m[5];
            if (ROT_ON()) { vt[k].x = (float)(SCR_W - Y); vt[k].y = (float)X; }
            else { vt[k].x = (float)X; vt[k].y = (float)Y; }
            vt[k].z = 0;
        }
        sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 6, 0, vt);
    }
}

void gfx_tex(int page, int u, int v, int w, int h, const real *m, uint32_t rgb, real alpha) {
    if (!in_frame) return;
    if (!G.pages || page < 0 || (uint32_t)page >= G.npages) return;
    gfx_n_tex++; if (gfx_skip_draw) return;
    use_page(page);
    quad(m, u, v, w, h, color_of(rgb, alpha));
}
void gfx_tex_span(int page, int u, int v, int w, int h, real xa, real ya, real xb, real yb, uint32_t rgb, real alpha) {
    if (!in_frame) return;
    if (!G.pages || page < 0 || (uint32_t)page >= G.npages) return;
    gfx_n_tex++; if (gfx_skip_draw) return;
    use_page(page);
    unsigned col = color_of(rgb, alpha);
    if (cur_target) { surf[cur_target].empty = 0; surf_alpha(col >> 24); }
    int x0 = ipx(xa), x1 = ipx(xb), y0 = ipx(ya), y1 = ipx(yb);      // the same rounding quad() gives the corners of a separate draw
    if (x1 <= x0 || y1 <= y0) return;
    emit_box(u, v, u + w, v + h, x0, y0, x1, y1, col);
}
void gfx_surface(int id, const real *m, uint32_t rgb, real alpha) {
    if (!in_frame) return;
    if (id <= 0 || !gfx_surf_exists(id) || id == cur_target) return;
    gfx_n_blit++;
    if (surf[id].empty && blend_mode != BM_MAX) { gfx_n_blit_skip++; return; }      // nothing in it: see gfx_clear
    use_surface(id);
    quad(m, 0, 0, surf[id].w, surf[id].h, color_of(rgb, alpha));
}

void gfx_rect(real x1, real y1, real x2, real y2, uint32_t rgb, real alpha, int outline) {
    if (!in_frame) return;
    int ax = ipx(x1), ay = ipx(y1), bx = ipx(x2), by = ipx(y2);
    if (bx <= ax) bx = ax + 1;
    if (by <= ay) by = ay + 1;
    if (ROT_ON()) { int nax = SCR_W - by, nbx = SCR_W - ay, nay = ax, nby = bx; ax = nax; bx = nbx; ay = nay; by = nby; }      // the same pixels, in real coordinates (a one-pixel frame stays a one-pixel frame)
    use_untextured();
    unsigned col = color_of(rgb, alpha);
    int n = outline ? 4 : 1;
    if (cur_target) { surf[cur_target].empty = 0; surf_alpha(col >> 24); }
    VtxCS *v = (VtxCS *)sceGuGetMemory(2 * n * sizeof(VtxCS));
    if (!outline) {
        v[0].x = ax; v[0].y = ay; v[1].x = bx; v[1].y = by;
    } else {
        v[0].x = ax; v[0].y = ay; v[1].x = bx; v[1].y = ay + 1;          // top
        v[2].x = ax; v[2].y = by - 1; v[3].x = bx; v[3].y = by;          // bottom
        v[4].x = ax; v[4].y = ay + 1; v[5].x = ax + 1; v[5].y = by - 1;  // left
        v[6].x = bx - 1; v[6].y = ay + 1; v[7].x = bx; v[7].y = by - 1;  // right
    }
    for (int k = 0; k < 2 * n; k++) { v[k].color = col; v[k].z = 0; }
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2 * n, 0, v);
}
void gfx_line(real x1, real y1, real x2, real y2, uint32_t rgb, real alpha) {
    if (!in_frame) return;
    use_untextured();
    VtxCF *v = (VtxCF *)sceGuGetMemory(2 * sizeof(VtxCF));
    if (cur_target) { surf[cur_target].empty = 0; surf_alpha(color_of(rgb, alpha) >> 24); }
    v[0].color = v[1].color = color_of(rgb, alpha);
    if (ROT_ON()) {                                      // pixel (px, py) of the engine screen is real pixel (SCR_W - 1 - py, px)
        v[0].x = (float)(SCR_W - 1 - floor(y1)) + 0.5f; v[0].y = (float)floor(x1) + 0.5f; v[1].x = (float)(SCR_W - 1 - floor(y2)) + 0.5f; v[1].y = (float)floor(x2) + 0.5f;
    } else { v[0].x = (float)floor(x1) + 0.5f; v[0].y = (float)floor(y1) + 0.5f; v[1].x = (float)floor(x2) + 0.5f; v[1].y = (float)floor(y2) + 0.5f; }
    v[0].z = v[1].z = 0;
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}
void gfx_circle(real cx, real cy, real r, uint32_t rgb, real alpha, int outline) {
    if (!in_frame) return;
    use_untextured();
    int seg = (int)(r * 2.5); if (seg < 10) seg = 10; if (seg > 48) seg = 48;
    unsigned col = color_of(rgb, alpha);
    if (cur_target) { surf[cur_target].empty = 0; surf_alpha(col >> 24); }
    VtxCF *v = (VtxCF *)sceGuGetMemory((seg + 2) * sizeof(VtxCF));
    int n = 0;
    if (ROT_ON()) { real ncx = SCR_W - cy; cy = cx; cx = ncx; }      // a circle is its own turned image: only the centre moves
    if (!outline) { v[n].color = col; v[n].x = (float)cx; v[n].y = (float)cy; v[n].z = 0; n++; }
    for (int k = 0; k <= seg; k++) {
        real a = 6.283185307179586 * k / seg;
        v[n].color = col; v[n].x = (float)(cx + cos(a) * r); v[n].y = (float)(cy + sin(a) * r); v[n].z = 0; n++;
    }
    sceGuDrawArray(outline ? GU_LINE_STRIP : GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, n, 0, v);
}
int gfx_save_png(int id, const char *path) { (void)id; (void)path; return 0; }

