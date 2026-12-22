// shade.c - GameMaker shaders as palette remaps.
//
// Every sprite and glyph is an 8-bit texture looked up through one 256-entry colour table, so a shader whose output depends only on the texel colour is
// just a different table. tools/PackShaders.csx reduces the game's GLSL to three families (see ShaderDef in dw.h); this file evaluates them per table
// entry with the same float arithmetic as the GLSL (step(), mix() on 0/1 masks) and caches the resulting tables.
//
// Two layers are active at once:
//   theme  the colour theme the player picked (global.shaderType). The game draws the whole view into the application surface and finally blits that
//          surface through the theme shader, which maps every pixel to one of four theme colours. Here the theme is applied while drawing instead: texel and
//          flat colours go through it from the first draw of the frame until the game's own shader_reset after that blit. Alpha blending therefore happens
//          between themed colours (the original blends first and classifies the result): identical for opaque pixels, slightly different on soft edges.
//   inner  a shader the game sets around single draws (hit flash, low-health flicker, afterimage). It runs first, the theme maps its output.
// A shader ignores the vertex colour and alpha (the original shaders never read v_vColour), so under an inner shader the tint is replaced by white/opaque.
#include "dw.h"

unsigned shade_rebuilds = 0, shade_sets[8];

static int theme = -1;        // classifier applied to everything drawn (-1 none)
static int inner = -1;        // shader set by the game around a draw (-1 none)
static int guiPass = 0;       // the game has set a theme shader: its shader_reset ends the theme for the rest of the frame

// ---------------------------------------------------------------- colour functions
static inline float step_(float edge, float x) { return x >= edge ? 1.0f : 0.0f; }
static inline unsigned to8(float x) { int v = (int)(x * 255.0f + 0.5f); return v < 0 ? 0 : (v > 255 ? 255 : (unsigned)v); }
static inline unsigned num8(unsigned n256) { return to8((float)n256 * (1.0f / 256.0f)); }       // a vec3 component written as n/256.0 in the GLSL

// One palette entry (ABGR bytes) through shader `id`. keepAlpha: the caller applies the shader as a colour theme, which only recolours (alpha stays).
uint32_t shade_eval(int id, uint32_t abgr, int keepAlpha) {
    if (id < 0 || (uint32_t)id >= G.nshader) return abgr;
    const ShaderDef *s = &G.shader[id];
    float r = (float)(abgr & 255) * (1.0f / 255.0f), g = (float)((abgr >> 8) & 255) * (1.0f / 255.0f), b = (float)((abgr >> 16) & 255) * (1.0f / 255.0f);
    float a = (float)(abgr >> 24) * (1.0f / 255.0f);
    unsigned R, Gc, B, Al = abgr >> 24;
    switch (s->kind) {
    case 1: {       // classifier: white / red / black / blue by thresholds, everything else keeps its (stepped) colour
        r = step_(0.5f, r); b = step_(0.5f, b);
        float an = step_(0.5f, a);
        float white = step_(0.8f, g), blue = step_(0.8f, b) - white, red = step_(0.5f, r - g), black = step_(0.5f, 1.0f - r - g - b);
        R = to8(r); Gc = to8(g); B = to8(b);
        const uint16_t *c;
        if (step_(0.5f, black) > 0) { c = s->col[2]; R = num8(c[0]); Gc = num8(c[1]); B = num8(c[2]); }
        if (step_(0.5f, red) > 0)   { c = s->col[1]; R = num8(c[0]); Gc = num8(c[1]); B = num8(c[2]); }
        if (step_(0.5f, blue) > 0)  { c = s->col[3]; R = num8(c[0]); Gc = num8(c[1]); B = num8(c[2]); }
        if (step_(0.5f, white) > 0) { c = s->col[0]; R = num8(c[0]); Gc = num8(c[1]); B = num8(c[2]); }
        if (!keepAlpha) { if ((s->flags & 1) && step_(0.5f, black) > 0) an = 0; Al = to8(an); }
        break;
    }
    case 2:         // white silhouette of everything at least half opaque
        R = (abgr & 255); Gc = (abgr >> 8) & 255; B = (abgr >> 16) & 255;
        if (step_(0.5f, a) > 0) R = Gc = B = 255;
        break;
    case 3:         // stripes: one opaque colour where green is high, nothing elsewhere (the column filter is applied when drawing)
        if (keepAlpha) return abgr;
        if (g >= (float)s->gthr * 0.001f) { R = num8(s->col[0][0]); Gc = num8(s->col[0][1]); B = num8(s->col[0][2]); Al = 255; }
        else { R = Gc = B = 0; Al = 0; }
        break;
    default: return abgr;
    }
    return R | (Gc << 8) | (B << 16) | ((uint32_t)Al << 24);
}

// ---------------------------------------------------------------- palette cache
#define NSLOT 16
typedef struct { int theme, inner; uint32_t tint; unsigned stamp, gen; } Slot;
static Slot slot[NSLOT];
static uint32_t slotPal[NSLOT][256] __attribute__((aligned(64)));
static unsigned useClock = 0, genClock = 0;
static int lastSlot = -1;

static void build(int si, int th, int in, uint32_t tint) {
    uint32_t *p = slotPal[si];
    unsigned tr = tint & 255, tg = (tint >> 8) & 255, tb = (tint >> 16) & 255;
    for (int i = 1; i < 256; i++) {
        uint32_t c = G.pal[i];
        if (in < 0 && tint != 0xFFFFFF) {                       // modulated by the draw colour first, then classified
            unsigned r = ((c & 255) * tr + 127) / 255, g = (((c >> 8) & 255) * tg + 127) / 255, b = (((c >> 16) & 255) * tb + 127) / 255;
            c = r | (g << 8) | (b << 16) | (c & 0xFF000000u);
        }
        if (in >= 0) c = shade_eval(in, c, 0);
        if (th >= 0) c = shade_eval(th, c, 1);
        p[i] = c;
    }
    p[0] = 0;
    shade_rebuilds++;
}

const uint32_t *shade_pal(uint32_t *rgb, real *alpha, unsigned *gen) {
    if (theme < 0 && inner < 0) { *gen = 0; return G.pal; }
    uint32_t tint = *rgb & 0xFFFFFF;
    if (inner >= 0) { tint = 0xFFFFFF; *alpha = 1.0f; }         // the shader output has no vertex colour or alpha in it
    int si = lastSlot;
    if (si < 0 || slot[si].theme != theme || slot[si].inner != inner || slot[si].tint != tint) {
        si = -1;
        for (int k = 0; k < NSLOT; k++) if (slot[k].stamp && slot[k].theme == theme && slot[k].inner == inner && slot[k].tint == tint) { si = k; break; }
        if (si < 0) {
            int old = 0;
            for (int k = 0; k < NSLOT; k++) if (slot[k].stamp < slot[old].stamp) old = k;
            si = old; build(si, theme, inner, tint);
            slot[si].theme = theme; slot[si].inner = inner; slot[si].tint = tint; slot[si].gen = ++genClock;
        }
        lastSlot = si;
    }
    slot[si].stamp = ++useClock;
    *rgb = 0xFFFFFF;
    *gen = slot[si].gen;
    return slotPal[si];
}

uint32_t shade_rgb(uint32_t rgb) {
    if (theme < 0) return rgb;
    uint32_t c = shade_eval(theme, (rgb & 0xFFFFFF) | 0xFF000000u, 1);
    return c & 0xFFFFFF;
}

int shade_stripe(int *period, int *step1000) {
    if (inner < 0 || G.shader[inner].kind != 3 || G.shader[inner].period == 0) return 0;
    *period = G.shader[inner].period; *step1000 = G.shader[inner].step;
    return 1;
}

// ---------------------------------------------------------------- game state
static int key_type = -2, key_max, key_ar;
static int var_key(const char *name) {
    for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), name)) return G.vars[i].name;
    return -1;
}
// theme selected by the game: global.shaderAr[global.shaderType][0] while global.shaderType <= global.shaderArMax, else -1
static int game_theme(void) {
    if (key_type == -2) { key_type = var_key("shaderType"); key_max = var_key("shaderArMax"); key_ar = var_key("shaderAr"); }
    if (key_type < 0 || key_max < 0 || key_ar < 0) return -1;
    Value *t = vm_find(&W.globals, key_type), *mx = vm_find(&W.globals, key_max), *ar = vm_find(&W.globals, key_ar);
    if (!t || !mx || !ar || t->t != T_REAL || mx->t != T_REAL || (ar->t != T_ARR && ar->t != T_ARRW)) return -1;
    int ty = (int)t->u.r;
    if (ty < 0 || ty > (int)mx->u.r || ty >= ar->u.a->len) return -1;
    const Value *row = &ar->u.a->v[ty];
    if ((row->t != T_ARR && row->t != T_ARRW) || row->u.a->len < 1 || row->u.a->v[0].t != T_REAL) return -1;
    int id = (int)row->u.a->v[0].u.r;
    return (id >= 0 && (uint32_t)id < G.nshader && G.shader[id].kind == 1) ? id : -1;
}

void shade_frame_begin(void) {
    inner = -1; guiPass = 0;
    theme = G.nshader ? game_theme() : -1;
#ifndef __PSP__
    { const char *e = getenv("DW_INNER"); if (e && G.nshader) { int id = atoi(e); if (id >= 0 && (uint32_t)id < G.nshader && G.shader[id].kind) inner = id; } }      // harness only: draw the world through one gameplay shader until the game's first shader_reset
#endif
}
void shade_set(int id) {
    if (id < 0 || (uint32_t)id >= G.nshader) { shade_reset(); return; }
    const ShaderDef *s = &G.shader[id];
    shade_sets[(s->kind == 1 && (s->flags & 1)) ? 4 : (s->kind & 7)]++;        // 1 theme, 2 hit, 3 stripes, 4 player-red flicker
    if (s->kind == 1 && !(s->flags & 1)) { theme = id; inner = -1; guiPass = 1; return; }     // a colour theme: the game's final blit of the view
    inner = s->kind ? id : -1;
}
void shade_reset(void) {
    if (inner >= 0) inner = -1;
    else if (guiPass) { guiPass = 0; theme = -1; }       // the view has been drawn through the theme: what follows (splash screens, debug text) is not themed
}
