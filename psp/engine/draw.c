// draw.c - GameMaker drawing layer: draw state, sprites, text, surfaces, cameras/views and the per-frame render driver.
// Talks to a gfx backend (gfx.h); everything here is portable between the Linux test build and the PSP build.
#include "dw.h"
#include "gfx.h"
#include <limits.h>
extern int dw_trophy_on; void dw_trophy_draw(void);      // trophy.c

#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define A(i) ((i) < argc ? v_num(a[i]) : 0.0)
#define UNUSED (void)f; (void)argc; (void)a

// ---------------------------------------------------------------- state
typedef struct { real x, y, w, h; } Cam;
static Cam cams[8];
static struct {
    int scrW, scrH; real scale;        // scale = screen pixels per game pixel (may be fractional, e.g. 1.5 on the PSP)
    uint32_t color; real alpha; int font, halign, valign, blend;
    int target;                       // 0 = screen/application surface, else surface id
    real sx, sy, tx, ty;            // current room -> target mapping (scale + translate)
    real vsx, vsy, vtx, vty;        // mapping of the active phase (view or GUI), restored by surface_reset_target
    int guiW, guiH;
    int inGui;
} D = { 480, 272, 1, 0xFFFFFF, 1.0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 160, 284, 0 };

uint64_t dw_draw_state_hash(void) { uint64_t h = 1469598103934665603ULL; uint64_t v[] = { D.color, (uint64_t)(uint32_t)D.font, (uint64_t)(uint32_t)D.halign, (uint64_t)(uint32_t)D.valign, (uint64_t)(uint32_t)D.blend, (uint64_t)(uint32_t)D.target, (uint64_t)(D.alpha * 1000) }; for (int k = 0; k < 7; k++) { h ^= v[k]; h *= 1099511628211ULL; } return h; }
void draw_configure(int w, int h, real scale) { D.scrW = w; D.scrH = h; D.scale = scale < 1 ? 1 : scale; }

static void set_map(real sx, real sy, real tx, real ty) { D.sx = sx; D.sy = sy; D.tx = tx; D.ty = ty; }
static void set_phase_map(real sx, real sy, real tx, real ty) { D.vsx = sx; D.vsy = sy; D.vtx = tx; D.vty = ty; if (D.target == 0) set_map(sx, sy, tx, ty); }

// ---------------------------------------------------------------- matrices (x' = a x + c y + e, y' = b x + d y + f)
static void mmul(const real *A_, const real *B, real *o) {
    real r[6];
    r[0] = A_[0] * B[0] + A_[2] * B[1]; r[1] = A_[1] * B[0] + A_[3] * B[1];
    r[2] = A_[0] * B[2] + A_[2] * B[3]; r[3] = A_[1] * B[2] + A_[3] * B[3];
    r[4] = A_[0] * B[4] + A_[2] * B[5] + A_[4]; r[5] = A_[1] * B[4] + A_[3] * B[5] + A_[5];
    memcpy(o, r, sizeof r);
}
// room-space placement: translate(x,y) * rotate(ccw deg) * scale(xs,ys), then the room->target mapping
static void place(real x, real y, real xs, real ys, real rot, real *m) {
    if (rot == 0) {      // every draw that is not rotated (nearly all of them): the three products below with R = identity reduce to exactly this
        m[0] = D.sx * xs; m[1] = 0; m[2] = 0; m[3] = D.sy * ys; m[4] = D.sx * x + D.tx; m[5] = D.sy * y + D.ty;
        return;
    }
    real P[6] = { D.sx, 0, 0, D.sy, D.tx, D.ty };
    real T[6] = { 1, 0, 0, 1, x, y };
    real c = 1, s = 0;
    if (rot != 0) { real r = rot * 3.14159265358979323846 / 180.0; c = cos(r); s = sin(r); }
    real R[6] = { c, -s, s, c, 0, 0 };
    real S_[6] = { xs, 0, 0, ys, 0, 0 };
    mmul(P, T, m); mmul(m, R, m); mmul(m, S_, m);
}

// ---------------------------------------------------------------- items / sprites
// Textured draw through the active shader state (shade.c): palette (theme / inner shader / tint) first, then the quad. The afterimage shader keeps only some
// world columns, so an unscaled draw is cut into one-pixel columns.
static void tex_out(int page, int u, int v, int w, int h, const real *m, uint32_t col, real alpha) {
    unsigned gen; const uint32_t *pal = shade_pal(&col, &alpha, &gen);
    gfx_palette(pal, gen);
    int period, stp;
    if (shade_stripe(&period, &stp) && fabs(m[1]) < 1e-9 && fabs(m[2]) < 1e-9 && fabs(fabs(m[0]) - 1) < 1e-6) {
        int x0 = (int)floor((m[0] > 0 ? m[4] : m[4] + m[0] * w) + 0.5) - (int)floor(D.tx + 0.5);     // room column of the leftmost destination pixel
        for (int c = 0; c < w; c++) {
            int n = x0 + (m[0] > 0 ? c : w - 1 - c);
            int k = ((n % period) + period) % period;                    // floor(mod(x, period)) at the pixel centre
            if ((float)k < (float)stp * 0.001f) continue;
            real mm[6] = { m[0], m[1], m[2], m[3], m[4] + m[0] * c, m[5] };
            gfx_tex(page, u + c, v, 1, h, mm, col, alpha);
        }
        return;
    }
    gfx_tex(page, u, v, w, h, m, col, alpha);
}

// Draw part (rx,ry,rw,rh) of the item's source image so that source pixel (rx,ry) lands at local (lx0,ly0); `base` maps local -> target.
static void item_part(int item, int rx, int ry, int rw, int rh, real lx0, real ly0, const real *base, uint32_t col, real alpha) {
    if (item < 0 || (uint32_t)item >= G.nitem) return;
    const ItemDef *it = &G.item[item];
    for (int k = 0; k < it->count; k++) {
        const TileDef *t = &G.tile[it->first + k];
        int x0 = t->dx > rx ? t->dx : rx, y0 = t->dy > ry ? t->dy : ry;
        int x1 = t->dx + t->w < rx + rw ? t->dx + t->w : rx + rw, y1 = t->dy + t->h < ry + rh ? t->dy + t->h : ry + rh;
        if (x1 <= x0 || y1 <= y0) continue;
        real lx = lx0 + (x0 - rx), ly = ly0 + (y0 - ry);
        real m[6] = { base[0], base[1], base[2], base[3], base[4] + base[0] * lx + base[2] * ly, base[5] + base[1] * lx + base[3] * ly };
        tex_out(t->page, t->u + (x0 - t->dx), t->v + (y0 - t->dy), x1 - x0, y1 - y0, m, col, alpha);
    }
}
static int sprite_item(int spr, real sub) {
    if (spr < 0 || (uint32_t)spr >= G.nspr) return -1;
    const SpriteDef *s = &G.spr[spr];
    if (s->frames <= 0) return -1;
    int f = 0;
    if (s->frames > 1) { f = (sub >= 0 && sub < 1e9f ? (int)sub : (int)floor(sub)) % s->frames; if (f < 0) f += s->frames; }      // (int)sub is floor(sub) for sub >= 0; a one-frame sprite needs no modulo
    uint32_t it = (uint32_t)(s->frameItems[f * 4] | (s->frameItems[f * 4 + 1] << 8) | (s->frameItems[f * 4 + 2] << 16) | ((uint32_t)s->frameItems[f * 4 + 3] << 24));
    return it == 0xFFFFFFFFu ? -1 : (int)it;
}
// full sprite draw with GameMaker semantics. useOrigin=0 anchors the sprite's top-left at (x,y).
int dw_skip_level = 0;     // profiling aid: 2 = sprite draws return immediately
int dw_dry = 0;            // 1 while world_frame runs a frame whose picture is never shown (main.c catches up several game steps in one display frame): the Draw events still run, because a few of them change
                           // game state, but every draw primitive returns at once and no GPU list is opened
static int ctl_spr = -2;                 // sprControls: the game's gamepad/keyboard splash, replaced by the PSP controls picture
int dw_ctl_hide = 0;                   // 1: the boot screens already showed the controls, so the game's own controls screen (showSplash 4-5) is not drawn and world.c skips it
static int gauge_spr = -2, gauge_crop = 0;   // sprNewHudGauge (the charge meter frame, 160 px wide): when gauge_crop > 0 only that many left columns are drawn

// Compact HUD for the PSP: the charge meter is 123 one-pixel-wide columns, each drawn by its own VM loop iteration + draw_sprite (about a third of all VM work).
// With the meter length patched to 0 the loops never run, and the gauge frame is cropped to its left square, so only the ammo number in the red box remains.
void dw_hud_numbers_only(void) {
    int n = vm_patch_pushi("gml_GlobalScript_scrDrawHud", 123, 0);
    gauge_crop = 32;                                       // the square including its right edge line (the bar starts at x = 33)
    if (n != 1) vm_error("compact HUD: expected 1 meter-length literal in scrDrawHud, patched %d", n);
}
static void draw_spr(int spr, real sub, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha, int useOrigin) {
    if (dw_skip_level >= 2 || dw_dry) return;
    if (ctl_spr == -2) ctl_spr = find_sprite("sprControls");
    if (ctl_spr >= 0 && spr == ctl_spr && D.target == 0) {
        if (dw_ctl_hide) return;
        if (G.ctlW > 0) {      // full-screen, centred, native pixels (the picture is made for 480x272)
            real m[6] = { 1, 0, 0, 1, (real)((D.scrW - G.ctlW) / 2), (real)((D.scrH - G.ctlH) / 2) };
            tex_out(G.ctlPage, 0, 0, G.ctlW, G.ctlH, m, col, alpha);
            return;
        }
    }
    int item = sprite_item(spr, sub);
    if (item < 0) return;
    const SpriteDef *s = &G.spr[spr]; const ItemDef *it = &G.item[item];
    real m[6]; place(x, y, xs, ys, rot, m);
    real ox = useOrigin ? s->ox : 0, oy = useOrigin ? s->oy : 0;
    int w = it->sw;
    if (gauge_crop > 0) { if (gauge_spr == -2) gauge_spr = find_sprite("sprNewHudGauge"); if (spr == gauge_spr && w > gauge_crop) w = gauge_crop; }
    item_part(item, 0, 0, w, it->sh, it->tx - ox, it->ty - oy, m, col, alpha);
}
static void draw_self_inst(Inst *i) {
    draw_spr(i->sprite, i->image_index, i->x, i->y, i->image_xscale, i->image_yscale, i->image_angle, i->image_blend & 0xFFFFFF, i->image_alpha, 1);
}
void dw_draw_self(Inst *i) { draw_self_inst(i); }      // for fast.c
// The HUD's gem streak bar draws one 4-pixel-wide sprite at x + i and at x - i for i = 0 .. cnt-1 (up to 120 draws of the same picture). The picture is opaque and identical in every pixel column, the draws overlap
// and the union of their boxes runs from the left edge of the leftmost draw to the right edge of the rightmost one, so one stretched quad gives the same pixels. The corners are computed with the very float
// operations the separate draws use (place, item_part, quad), so the rounded edges agree. Returns 0, having drawn nothing, whenever it cannot be sure (blend mode, alpha, target, shader, picture layout); the caller
// then runs the original loop.
int dw_draw_sprite_span(int spr, real sub, real xc, real y, int cnt) {
    if (cnt <= 0 || dw_skip_level >= 2 || dw_dry) return 1;                                       // nothing would be drawn
    if (D.target != 0 || D.blend != 0 || D.alpha != 1.0f) return 0;
    int period, stp; if (shade_stripe(&period, &stp)) return 0;
    if (gauge_crop > 0) { if (gauge_spr == -2) gauge_spr = find_sprite("sprNewHudGauge"); if (spr == gauge_spr) return 0; }
    int item = sprite_item(spr, sub);
    if (item < 0) return 1;                                                              // an empty frame draws nothing
    const SpriteDef *s = &G.spr[spr]; const ItemDef *it = &G.item[item];
    if (it->count != 1) return 0;
    const TileDef *t = &G.tile[it->first];
    if (t->dx != 0 || t->dy != 0 || t->w != it->sw || t->h != it->sh || t->w < 1 || t->h < 1) return 0;      // the whole picture is one tile
    uint32_t col = 0xFFFFFF; real alpha = D.alpha; unsigned gen;
    const uint32_t *pal = shade_pal(&col, &alpha, &gen);
    if (alpha != 1.0f) return 0;
    const uint8_t *pg = G.pages + (size_t)t->page * 512 * 512;
    for (int r = 0; r < t->h; r++) {                                                      // every texel opaque (or transparent), every row the same all the way across
        const uint8_t *row = pg + (size_t)(t->v + r) * 512 + t->u;
        for (int c = 0; c < t->w; c++) { if (row[c] != row[0]) return 0; if (row[c] && (pal[row[c]] >> 24) != 255) return 0; }
    }
    real xl = xc - (real)(cnt - 1), xr = xc + (real)(cnt - 1);                            // the leftmost and the rightmost draw
    real ml[6], mr[6]; place(xl, y, 1, 1, 0, ml); place(xr, y, 1, 1, 0, mr);
    if (!(ml[0] > 0 && ml[3] > 0)) return 0;
    real lx = it->tx - (real)s->ox, ly = it->ty - (real)s->oy;
    real xa = ml[4] + ml[0] * lx + ml[2] * ly, ya = ml[5] + ml[1] * lx + ml[3] * ly;
    real xr4 = mr[4] + mr[0] * lx + mr[2] * ly;
    real xb = xr4 + mr[0] * t->w, yb = ya + ml[3] * t->h;
    gfx_palette(pal, gen);
    gfx_tex_span(t->page, t->u, t->v, t->w, t->h, xa, ya, xb, yb, col, alpha);
    return 1;
}
void dw_draw_sprite(int spr, real sub, real x, real y) { draw_spr(spr, sub, x, y, 1, 1, 0, 0xFFFFFF, D.alpha, 1); }      // draw_sprite(spr, sub, x, y)

// ---------------------------------------------------------------- static room tiles (tile_add / tile_layer_find)
// The game's only use of room tiles: a wall block completely surrounded by other walls turns itself into a fixed 16x16 interior tile and destroys itself (objWall_n Step_2:
// tile_add(739, 48, 48, 16, 16, x - 8, y - 8, 100)), and tile_layer_find(100, x, y) asks whether such a tile covers a point (no gems or enemies inside solid rock). Side rooms are
// carved out of a rock mass made of these tiles, so without them a side room is a black void with no cave walls. The layer_* API behind the two scripts is not implemented;
// both scripts are replaced natively (script_override) by this list, which lives until the room (re)starts. Every tile is drawn at the layer depth 100 the game uses.
typedef struct { int spr, left, top, w, h, depth; real x, y; } Tile;
static Tile *tiles; static int ntile, captile;
int draw_tile_count(void) { return ntile; }
NF(tile_add_native) {
    UNUSED;
    if (argc < 8) return v_real(-1);
    if (ntile == captile) { captile = captile ? captile * 2 : 2048; tiles = (Tile *)realloc(tiles, (size_t)captile * sizeof(Tile)); if (!tiles) { ntile = captile = 0; return v_real(-1); } }
    Tile *t = &tiles[ntile++];
    t->spr = (int)A(0); t->left = (int)A(1); t->top = (int)A(2); t->w = (int)A(3); t->h = (int)A(4); t->x = A(5); t->y = A(6); t->depth = (int)A(7);
    return v_real(ntile);                                  // element id: 1.. (the game only tests it for truth)
}
NF(tile_layer_find_native) {
    UNUSED;
    if (argc < 3) return v_real(-1);
    int depth = (int)A(0); real x = A(1), y = A(2);
    for (int k = 0; k < ntile; k++) { const Tile *t = &tiles[k]; if (t->depth == depth && x >= t->x && x < t->x + t->w && y >= t->y && y < t->y + t->h) return v_real(k + 1); }
    return v_real(-1);
}
static void draw_tiles(const Cam *c) {
#ifdef DW_PROFILE
    int so_ = cur_ev_obj; cur_ev_obj = -1;
#endif
    for (int k = 0; k < ntile; k++) {
        const Tile *t = &tiles[k];
        if (t->x + t->w <= c->x || t->x >= c->x + c->w || t->y + t->h <= c->y || t->y >= c->y + c->h) continue;      // outside the view
        int item = sprite_item(t->spr, 0); if (item < 0) continue;
        const ItemDef *it = &G.item[item];
        real m[6]; place(t->x, t->y, 1, 1, 0, m);
        item_part(item, t->left - it->tx, t->top - it->ty, t->w, t->h, 0, 0, m, 0xFFFFFF, 1.0);
    }
#ifdef DW_PROFILE
    cur_ev_obj = so_;
#endif
}

// ---------------------------------------------------------------- fonts / text
static FontDef *cur_font(void) {
    if (G.nfont == 0) return NULL;
    if (D.font >= 0 && (uint32_t)D.font < G.nfont) return &G.font[D.font];
    return &G.font[0];
}
static const Glyph **font_lut(FontDef *f) {
    const Glyph **lut = (const Glyph **)calloc(256, sizeof(Glyph *));
    if (!lut) return NULL;
    for (int k = 0; k < f->nglyph; k++) if (f->g[k].ch < 256) lut[f->g[k].ch] = &f->g[k];
    f->lut = lut;
    return lut;
}
static const Glyph *find_glyph(const FontDef *f, int ch) {
    if ((unsigned)ch < 256) {                       // one table lookup instead of a binary search
        const Glyph **lut = f->lut ? f->lut : font_lut((FontDef *)f);
        if (lut) return lut[ch];
    }
    int lo = 0, hi = f->nglyph - 1;
    while (lo <= hi) { int mid = (lo + hi) / 2; int c = f->g[mid].ch; if (c == ch) return &f->g[mid]; if (c < ch) lo = mid + 1; else hi = mid - 1; }
    return NULL;
}
static int next_cp(const unsigned char **p) {
    const unsigned char *s = *p; int c = *s;
    if (c < 0x80) { *p = s + 1; return c; }
    if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { *p = s + 2; return ((c & 0x1F) << 6) | (s[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) { *p = s + 3; return ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); }
    *p = s + 1; return c;
}
static int line_height(const FontDef *f) {
    if (f->lineh > 0) return f->lineh;
    int h = 0; for (int k = 0; k < f->nglyph; k++) if (f->g[k].sh > h) h = f->g[k].sh;
    return h ? h : 8;
}
static real line_width(const FontDef *f, const unsigned char *s, const unsigned char *e) {
    real w = 0;
    while (s < e) { int c = next_cp(&s); const Glyph *g = find_glyph(f, c); if (g) w += g->shift; }
    return w;
}
// split `str` into lines (optionally word-wrapped to maxw when > 0); calls cb for each line
typedef void (*LineFn)(const unsigned char *s, const unsigned char *e, int idx, void *ud);
static int each_line(const FontDef *f, const char *str, real maxw, LineFn cb, void *ud) {
    const unsigned char *p = (const unsigned char *)str, *ls = p; int n = 0;
    const unsigned char *lastSpace = NULL; real w = 0;
    for (;;) {
        const unsigned char *q = p; int c = *p;
        if (c == 0 || c == '\n' || c == '\r') {
            cb(ls, p, n++, ud);
            if (c == 0) break;
            if (c == '\r' && p[1] == '\n') p++;
            p++; ls = p; lastSpace = NULL; w = 0; continue;
        }
        int cp = next_cp(&p);
        const Glyph *g = find_glyph(f, cp);
        real adv = g ? g->shift : 0;
        if (maxw > 0 && w + adv > maxw && q > ls) {
            const unsigned char *brk = lastSpace ? lastSpace : q;
            cb(ls, brk, n++, ud);
            p = lastSpace ? lastSpace + 1 : q; ls = p; lastSpace = NULL; w = 0; continue;
        }
        if (cp == ' ') lastSpace = q;
        w += adv;
    }
    return n;
}
typedef struct { const FontDef *f; real x, y; real sep; real scale_x, scale_y; real total; uint32_t col; real alpha; int lines; } TextCtx;
static void count_cb(const unsigned char *s, const unsigned char *e, int idx, void *ud) { (void)s; (void)e; (void)idx; ((TextCtx *)ud)->lines++; }
static void draw_line_cb(const unsigned char *s, const unsigned char *e, int idx, void *ud) {
    TextCtx *t = (TextCtx *)ud; const FontDef *f = t->f;
    real w = D.halign ? line_width(f, s, e) : 0;        // the width only matters for centred / right-aligned text
    real px = t->x, py = t->y + idx * t->sep;
    if (D.halign == 1) px -= w / 2; else if (D.halign == 2) px -= w;
    if (D.valign == 1) py -= t->total / 2; else if (D.valign == 2) py -= t->total;
    real m[6]; place(px, py, 1, 1, 0, m);
    real pen = 0;
    while (s < e) {
        int c = next_cp(&s); const Glyph *g = find_glyph(f, c);
        if (!g) continue;
        if (g->sw > 0 && g->sh > 0) item_part(f->item, g->sx, g->sy, g->sw, g->sh, pen + g->off, 0, m, t->col, t->alpha);
        pen += g->shift;
    }
}
int dw_trace_text = 0;
static void draw_text_at(real x, real y, const char *str, real sep, real maxw) {
    if (dw_dry) return;
    const FontDef *f = cur_font(); if (!f) return;
    if (dw_trace_text) printf("[text] font=%d \"%s\" at %.0f,%.0f col=%06x a=%.2f h=%d v=%d\n", D.font, str, x, y, D.color, D.alpha, D.halign, D.valign);
    TextCtx t = { f, x, y, sep > 0 ? sep : line_height(f), 1, 1, 0, D.color, D.alpha, 0 };
    if (D.valign) { each_line(f, str, maxw, count_cb, &t); t.total = t.lines * t.sep; }      // the block height only matters for vertically centred / bottom-aligned text
    each_line(f, str, maxw, draw_line_cb, &t);
}
static const char *arg_cstr(Value *a, int i, int argc, DwStr **hold) {
    *hold = NULL;
    if (i >= argc) return "";
    if (a[i].t == T_STR) return a[i].u.s->s;
    *hold = v_tostr(a[i]); return (*hold)->s;
}
typedef struct { real w; } WCtx;
static void width_cb(const unsigned char *s, const unsigned char *e, int idx, void *ud) { (void)idx; real w = line_width(((TextCtx *)ud)->f, s, e); if (w > ((TextCtx *)ud)->total) ((TextCtx *)ud)->total = w; }

// ---------------------------------------------------------------- draw_* natives
NF(draw_set_color) { UNUSED; D.color = (uint32_t)(long long)A(0) & 0xFFFFFF; return v_undef(); }
NF(draw_set_alpha) { UNUSED; D.alpha = A(0); return v_undef(); }
NF(draw_get_alpha) { UNUSED; return v_real(D.alpha); }
NF(draw_get_color) { UNUSED; return v_real(D.color); }
NF(draw_set_font) { UNUSED; D.font = (int)A(0); return v_undef(); }
NF(draw_set_halign) { UNUSED; D.halign = (int)A(0); return v_undef(); }
NF(draw_set_valign) { UNUSED; D.valign = (int)A(0); return v_undef(); }
NF(set_blend) { UNUSED; D.blend = (int)A(0); gfx_blend(D.blend); return v_undef(); }
NF(draw_sprite) { UNUSED; draw_spr((int)A(0), A(1), A(2), A(3), 1, 1, 0, 0xFFFFFF, D.alpha, 1); return v_undef(); }
NF(draw_sprite_ext) { UNUSED; draw_spr((int)A(0), A(1), A(2), A(3), A(4), A(5), A(6), (uint32_t)(long long)A(7) & 0xFFFFFF, A(8), 1); return v_undef(); }
NF(draw_sprite_stretched) {
    UNUSED; int spr = (int)A(0);
    if (spr < 0 || (uint32_t)spr >= G.nspr || G.spr[spr].w <= 0 || G.spr[spr].h <= 0) return v_undef();
    draw_spr(spr, A(1), A(2), A(3), A(4) / G.spr[spr].w, A(5) / G.spr[spr].h, 0, 0xFFFFFF, D.alpha, 0);
    return v_undef();
}
NF(draw_sprite_tiled) {
    UNUSED; if (dw_dry) return v_undef(); int spr = (int)A(0);
    if (spr < 0 || (uint32_t)spr >= G.nspr || G.spr[spr].w <= 0 || G.spr[spr].h <= 0) return v_undef();
    real w = G.spr[spr].w, h = G.spr[spr].h;
    real tw = (D.target ? gfx_surf_w(D.target) : D.scrW) / D.sx, th = (D.target ? gfx_surf_h(D.target) : D.scrH) / D.sy;   // visible room extent
    real left = -D.tx / D.sx, top = -D.ty / D.sy;
    real x0 = A(2) - ceil((A(2) - left) / w) * w, y0 = A(3) - ceil((A(3) - top) / h) * h;
    for (real y = y0; y < top + th; y += h) for (real x = x0; x < left + tw; x += w) draw_spr(spr, A(1), x, y, 1, 1, 0, 0xFFFFFF, D.alpha, 1);
    return v_undef();
}
NF(draw_self) { UNUSED; if (f->self) draw_self_inst(f->self); return v_undef(); }
NF(draw_rectangle) {
    UNUSED; if (dw_dry) return v_undef(); real x1 = A(0), y1 = A(1), x2 = A(2), y2 = A(3);
    if (x2 < x1) { real t = x1; x1 = x2; x2 = t; } if (y2 < y1) { real t = y1; y1 = y2; y2 = t; }
    gfx_rect(x1 * D.sx + D.tx, y1 * D.sy + D.ty, (x2 + 1) * D.sx + D.tx, (y2 + 1) * D.sy + D.ty, shade_rgb(D.color), D.alpha, A(4) >= 0.5);
    return v_undef();
}
NF(draw_circle) { UNUSED; if (dw_dry) return v_undef(); gfx_circle(A(0) * D.sx + D.tx, A(1) * D.sy + D.ty, A(2) * D.sx, shade_rgb(D.color), D.alpha, A(3) >= 0.5); return v_undef(); }
NF(draw_line) { UNUSED; if (dw_dry) return v_undef(); gfx_line(A(0) * D.sx + D.tx, A(1) * D.sy + D.ty, A(2) * D.sx + D.tx, A(3) * D.sy + D.ty, shade_rgb(D.color), D.alpha); return v_undef(); }
NF(draw_line_colour) { UNUSED; if (dw_dry) return v_undef(); gfx_line(A(0) * D.sx + D.tx, A(1) * D.sy + D.ty, A(2) * D.sx + D.tx, A(3) * D.sy + D.ty, shade_rgb((uint32_t)(long long)A(4) & 0xFFFFFF), D.alpha); return v_undef(); }
NF(draw_text) { UNUSED; DwStr *h; const char *s = arg_cstr(a, 2, argc, &h); draw_text_at(A(0), A(1), s, 0, 0); if (h) str_release(h); return v_undef(); }
NF(draw_text_ext) { UNUSED; DwStr *h; const char *s = arg_cstr(a, 2, argc, &h); draw_text_at(A(0), A(1), s, A(3), A(4)); if (h) str_release(h); return v_undef(); }
NF(draw_clear_alpha) { UNUSED; gfx_clear(shade_rgb((uint32_t)(long long)A(0) & 0xFFFFFF), A(1)); return v_undef(); }
NF(draw_clear) { UNUSED; gfx_clear(shade_rgb((uint32_t)(long long)A(0) & 0xFFFFFF), 1.0); return v_undef(); }
NF(string_width) {
    UNUSED; const FontDef *fd = cur_font(); if (!fd) return v_real(0);
    DwStr *h; const char *s = arg_cstr(a, 0, argc, &h); TextCtx t = { fd, 0, 0, 0, 1, 1, 0, 0, 0, 0 };
    each_line(fd, s, 0, width_cb, &t); if (h) str_release(h); return v_real(t.total);
}
NF(string_height) {
    UNUSED; const FontDef *fd = cur_font(); if (!fd) return v_real(0);
    DwStr *h; const char *s = arg_cstr(a, 0, argc, &h); TextCtx t = { fd, 0, 0, 0, 1, 1, 0, 0, 0, 0 };
    each_line(fd, s, 0, count_cb, &t); if (h) str_release(h); return v_real(t.lines * line_height(fd));
}
NF(font_get_size) { UNUSED; int i = (int)A(0); return v_real(i >= 0 && (uint32_t)i < G.nfont ? G.font[i].em : 0); }

// ---------------------------------------------------------------- surfaces
#define APP_SURFACE 1000
unsigned dw_dbg = 0;                       // PSP bring-up bitmask from dbg.cfg: 1 = skip surface blits, 2 = skip surface targets, 8 = no culling (instance_deactivate_* ignored)
NF(surface_create) { UNUSED; int id = gfx_surf_create((int)A(0), (int)A(1));
#ifndef __PSP__
    if (getenv("DW_SURF")) fprintf(stderr, "[surface_create %dx%d -> %d]\n", (int)A(0), (int)A(1), id);
#endif
    return v_real(id ? id : -1); }
NF(surface_exists) { UNUSED; int id = (int)A(0); return v_real(id == APP_SURFACE || (id > 0 && gfx_surf_exists(id))); }
NF(surface_free) { UNUSED; int id = (int)A(0); if (id > 0 && id != APP_SURFACE) gfx_surf_free(id); return v_undef(); }
NF(surface_get_width) { UNUSED; int id = (int)A(0); return v_real(id == APP_SURFACE ? cams[0].w : gfx_surf_w(id)); }
NF(surface_get_height) { UNUSED; int id = (int)A(0); return v_real(id == APP_SURFACE ? cams[0].h : gfx_surf_h(id)); }
NF(surface_set_target) {
    UNUSED; int id = (int)A(0);
    if ((dw_dbg & 2) && id != APP_SURFACE) return v_undef();
    if (id == APP_SURFACE || id <= 0) { D.target = 0; gfx_target(0); set_map(D.vsx, D.vsy, D.vtx, D.vty); return v_undef(); }
    if (!gfx_surf_exists(id)) return v_undef();
    D.target = id; gfx_target(id); set_map(1, 1, 0, 0);       // surfaces use their own pixel space
    return v_undef();
}
NF(surface_reset_target) { UNUSED; D.target = 0; gfx_target(0); set_map(D.vsx, D.vsy, D.vtx, D.vty); return v_undef(); }
NF(surface_resize) { UNUSED; return v_undef(); }
static void draw_surf(int id, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha) {
    if ((dw_dbg & 1) || dw_dry) return;
    if (id == APP_SURFACE) return;          // the view is rendered straight to the screen; the game's final application_surface blit is a no-op
    if (!gfx_surf_exists(id) || id == D.target) return;
    real m[6]; place(x, y, xs, ys, rot, m);
    gfx_surface(id, m, col, alpha);
}
NF(draw_surface) { UNUSED; draw_surf((int)A(0), A(1), A(2), 1, 1, 0, 0xFFFFFF, D.alpha); return v_undef(); }
NF(draw_surface_ext) { UNUSED; draw_surf((int)A(0), A(1), A(2), A(3), A(4), A(5), (uint32_t)(long long)A(6) & 0xFFFFFF, A(7)); return v_undef(); }
NF(draw_surface_stretched) {
    UNUSED; int id = (int)A(0); int w = gfx_surf_w(id), h = gfx_surf_h(id);
    if (w > 0 && h > 0) draw_surf(id, A(1), A(2), A(3) / w, A(4) / h, 0, 0xFFFFFF, D.alpha);
    return v_undef();
}
NF(shader_set) { UNUSED; shade_set((int)A(0)); return v_undef(); }
NF(shader_reset) { UNUSED; shade_reset(); return v_undef(); }

// ---------------------------------------------------------------- cameras / views
real draw_cam_get(int c, int what) {
    if (c < 0 || c > 7) return 0;
    switch (what) { case 0: return cams[c].x; case 1: return cams[c].y; case 2: return cams[c].w; case 3: return cams[c].h; }
    return 0;
}
NF(camera_get_view_x) { UNUSED; return v_real(draw_cam_get((int)A(0), 0)); }
NF(camera_get_view_y) { UNUSED; return v_real(draw_cam_get((int)A(0), 1)); }
NF(camera_get_view_width) { UNUSED; return v_real(draw_cam_get((int)A(0), 2)); }
NF(camera_get_view_height) { UNUSED; return v_real(draw_cam_get((int)A(0), 3)); }
NF(camera_set_view_size) { UNUSED; int c = (int)A(0); if (c >= 0 && c < 8) { cams[c].w = A(1); cams[c].h = A(2); } return v_undef(); }
NF(camera_set_view_pos) { UNUSED; int c = (int)A(0); if (c >= 0 && c < 8) { cams[c].x = A(1); cams[c].y = A(2); } return v_undef(); }
NF(camera_get_view_target) { UNUSED; int c = (int)A(0); return v_real(W.room >= 0 && c >= 0 && c < 8 ? G.room[W.room].view[c].follow : -1); }
NF(camera_get_view_border_x) { UNUSED; int c = (int)A(0); return v_real(W.room >= 0 && c >= 0 && c < 8 ? G.room[W.room].view[c].bx : 0); }
NF(camera_get_view_border_y) { UNUSED; int c = (int)A(0); return v_real(W.room >= 0 && c >= 0 && c < 8 ? G.room[W.room].view[c].by : 0); }
NF(view_get_visible) { UNUSED; int c = (int)A(0); return v_real(W.room >= 0 && c >= 0 && c < 8 ? G.room[W.room].view[c].enabled : 0); }
// ports report the room's original view-port numbers (the game derives its GUI size from them), not the PSP screen
static real port_of(int v, int what) {
    if (W.room < 0 || v < 0 || v > 7) return 0;
    const ViewDef *d = &G.room[W.room].view[v];
    return what == 0 ? d->px : what == 1 ? d->py : what == 2 ? d->pw : d->ph;
}
// Native replacement for the game's GML script __view_get(prop, view) (a switch over camera/view properties; it was the single biggest VM cost, about 66 calls a frame).
// prop numbers follow the game's e__VW enum. Angle, speeds and surface id are stubs in this runtime (0), exactly as the script's own natives were.
NF(view_get_native) {
    UNUSED; int p = (int)A(0), v = (int)A(1); int ok = W.room >= 0 && v >= 0 && v < 8;
    switch (p) {
    case 0: case 1: case 2: case 3: return v_real(draw_cam_get(v, p));
    case 4: case 7: case 8: case 16: return v_real(0);
    case 5: return v_real(ok ? G.room[W.room].view[v].bx : 0);
    case 6: return v_real(ok ? G.room[W.room].view[v].by : 0);
    case 9: return v_real(ok ? G.room[W.room].view[v].follow : -1);
    case 10: return v_real(ok ? G.room[W.room].view[v].enabled : 0);
    case 11: case 12: case 13: case 14: return v_real(port_of(v, p - 11));
    case 15: return v_real(v);
    default: return v_real(-1);
    }
}
// Native versions of two hot GML scripts (about 160 calls a frame between them). scrInView(marginx, marginyTop, marginyBottom) tests the calling instance's x / y
// against view 0; the script also stores its arguments in instance variables, but nothing else in the game reads those. scrOutofview() destroys the caller once
// it is above the view or far below it, in rmMain only.
NF(scr_in_view_native) {
    UNUSED; const Inst *i = f->self; if (!i) return v_real(0);
    real vx = draw_cam_get(0, 0), vy = draw_cam_get(0, 1), vw = draw_cam_get(0, 2), vh = draw_cam_get(0, 3);
    real mx = A(0), mt = A(1), mb = A(2);
    return v_real((i->x > vx + mx && i->x < vx + vw - mx && i->y > vy + mt && i->y < vy + vh + mb) ? 1 : 0);
}
NF(scr_outofview_native) {
    UNUSED; Inst *i = f->self; if (!i) return v_undef();
    static int rmMain = -2; if (rmMain == -2) rmMain = find_room("rmMain");
    real vy = draw_cam_get(0, 1);
    if ((i->y < vy - 160 || i->y > vy + 3000) && W.room == rmMain) inst_destroy(i);
    return v_undef();
}
NF(view_get_xport) { UNUSED; return v_real(port_of((int)A(0), 0)); }
NF(view_get_yport) { UNUSED; return v_real(port_of((int)A(0), 1)); }
NF(view_get_wport) { UNUSED; return v_real(port_of((int)A(0), 2)); }
NF(view_get_hport) { UNUSED; return v_real(port_of((int)A(0), 3)); }
NF(display_set_gui_size) { UNUSED; D.guiW = (int)A(0) > 0 ? (int)A(0) : 160; D.guiH = (int)A(1) > 0 ? (int)A(1) : 284; return v_undef(); }
NF(display_get_gui_width) { UNUSED; return v_real(D.guiW); }
NF(display_get_gui_height) { UNUSED; return v_real(D.guiH); }
NF(window_get_width) { UNUSED; return v_real(D.scrW); }
NF(window_get_height) { UNUSED; return v_real(D.scrH); }

void draw_room_start(void) {
    ntile = 0;
    memset(cams, 0, sizeof cams);
    if (W.room < 0) return;
    const RoomDef *r = &G.room[W.room];
    for (int v = 0; v < 8; v++) { cams[v].x = r->view[v].vx; cams[v].y = r->view[v].vy; cams[v].w = r->view[v].vw; cams[v].h = r->view[v].vh; }
}
void draw_cam_update(void) {
    if (W.room < 0) return;
    const RoomDef *r = &G.room[W.room];
    for (int v = 0; v < 8; v++) {
        const ViewDef *vd = &r->view[v]; Cam *c = &cams[v];
        if (!vd->enabled) continue;
        if (vd->follow >= 0) {
            Inst *t = inst_first_of(vd->follow);
            if (t) {
                real hb = vd->bx, vb = vd->by;
                if (hb > c->w / 2) hb = c->w / 2;
                if (vb > c->h / 2) vb = c->h / 2;
                real nx = c->x, ny = c->y;
                if (t->x - hb < nx) nx = t->x - hb;
                if (t->x + hb > nx + c->w) nx = t->x + hb - c->w;
                if (t->y - vb < ny) ny = t->y - vb;
                if (t->y + vb > ny + c->h) ny = t->y + vb - c->h;
                c->x = nx; c->y = ny;
            }
        }
        if (c->x > W.roomW - c->w) c->x = W.roomW - c->w;
        if (c->y > W.roomH - c->h) c->y = W.roomH - c->h;
        if (c->x < 0) c->x = 0;
        if (c->y < 0) c->y = 0;
    }
}

// ---------------------------------------------------------------- frame driver
#define DRAWABLE(i) ((i)->dead == 0 || (i)->dead == 3)      // 3 = frozen by instance_deactivate_all (paused): drawn, but never stepped. 1 and 2 (destroyed / deactivated) are not
// Draw order: larger depth first, then lower id. (depth, id) is a strict total order, so any correct sort gives the order qsort did; this merge sort compares inline (no callback) and keeps its buffers between frames.
static inline int drawn_before(const Inst *x, const Inst *y) { return x->depth != y->depth ? x->depth > y->depth : x->id < y->id; }
static void sort_draw_order(Inst **a, Inst **tmp, int n) {
    if (n <= 12) {
        for (int i = 1; i < n; i++) { Inst *v = a[i]; int j = i - 1; while (j >= 0 && drawn_before(v, a[j])) { a[j + 1] = a[j]; j--; } a[j + 1] = v; }
        return;
    }
    int h = n / 2;
    sort_draw_order(a, tmp, h); sort_draw_order(a + h, tmp, n - h);
    if (!drawn_before(a[h], a[h - 1])) return;                      // the halves are already in order
    memcpy(tmp, a, (size_t)h * sizeof(Inst *));
    int i = 0, j = h, k = 0;
    while (i < h && j < n) a[k++] = drawn_before(a[j], tmp[i]) ? a[j++] : tmp[i++];
    while (i < h) a[k++] = tmp[i++];
}
static Inst **order_buf, **order_tmp; static int order_cap;
typedef struct { const RoomLayer *l; } LRef;
static int layer_cmp(const void *a, const void *b) { int da = ((const LRef *)a)->l->depth, db = ((const LRef *)b)->l->depth; return da < db ? 1 : (da > db ? -1 : 0); }

static void default_state(void) {
    D.color = 0xFFFFFF; D.alpha = 1.0; D.halign = 0; D.valign = 0; D.blend = 0; gfx_blend(0);
}

void draw_frame(void) {
    if (W.room < 0) return;
    const RoomDef *rd = &G.room[W.room];
    const int dry = dw_dry;                                   // a frame that is never shown: the Draw events run, nothing is drawn and no GPU list is opened
    draw_cam_update();
    if (!dry) gfx_frame_begin();
    shade_frame_begin();
    D.target = 0; gfx_target(0); default_state();
    if (!dry) { gfx_scissor(0, 0, 0, 0); gfx_clear(0, 1.0); }

    // port: the view is shown at `scale` pixels per game pixel, centred on the screen
    Cam *c = &cams[0];
    int pw = (int)(c->w * D.scale + 0.01), ph = (int)(c->h * D.scale + 0.01);      // + epsilon: 160 * 1.7 must give 272, not 271
    int px = (D.scrW - pw) / 2, py = ph > D.scrH ? 0 : (D.scrH - ph) / 2;     // a view taller than the screen is top-aligned so the HUD stays whole
    if (!dry) { gfx_scissor(px, py, pw, ph);
    if (shade_rgb(0) != 0) gfx_rect(px, py, px + pw, py + ph, shade_rgb(0), 1.0, 0); }   // the game's surface starts black and the theme turns black into its dark colour (the margins around the view stay black)
    D.inGui = 0;
    set_phase_map(D.scale, D.scale, px - c->x * D.scale, py - c->y * D.scale);

    // instances, back to front
    if (order_cap < W.ninst + 1) {
        order_cap = (W.ninst + 1) * 2;
        free(order_buf); free(order_tmp);
        order_buf = (Inst **)malloc((size_t)order_cap * sizeof(Inst *)); order_tmp = (Inst **)malloc((size_t)order_cap * sizeof(Inst *));
        if (!order_buf || !order_tmp) { order_cap = 0; return; }
    }
    Inst **order = order_buf;
    int n = 0;
    for (int k = 0; k < W.ninst; k++) if (DRAWABLE(W.inst[k]) && W.inst[k]->visible) order[n++] = W.inst[k];
    sort_draw_order(order, order_tmp, n);

    // background layers (solid colour / sprite), drawn first
    LRef lr[32]; int nl = 0;
    for (uint32_t k = 0; k < rd->nlayer && nl < 32 && !dry; k++) if (rd->layer[k].type == 1 && rd->layer[k].visible) lr[nl++].l = &rd->layer[k];
    qsort(lr, nl, sizeof(LRef), layer_cmp);
    for (int k = 0; k < nl; k++) {
        const RoomLayer *l = lr[k].l;
        if (l->spr < 0) {
            uint32_t col = l->color & 0xFFFFFF;
            gfx_rect(px, py, px + pw, py + ph, shade_rgb(col), ((l->color >> 24) & 255) / 255.0, 0);
        } else {
            draw_spr(l->spr, 0, l->xoff, l->yoff, 1, 1, 0, 0xFFFFFF, 1, 0);
        }
    }

    for (int k = 0; k < n; k++) if (DRAWABLE(order[k])) run_event(order[k], 8, 72, NULL);      // Draw Begin
    int tilesDone = 0;
    for (int k = 0; k < n; k++) {
        Inst *i = order[k]; if (!DRAWABLE(i)) continue;
        if (!tilesDone && i->depth < 100) { if (!dry) draw_tiles(c); tilesDone = 1; }      // static tiles sit at depth 100
        int def = -1, code = find_event(i->obj, 8, 0, &def);
        if (code >= 0) run_event_code(i, code, def, 8, 0, NULL); else {
#ifdef DW_PROFILE
            int so_ = cur_ev_obj; cur_ev_obj = i->obj; draw_self_inst(i); cur_ev_obj = so_;
#else
            draw_self_inst(i);
#endif
        }
    }
    if (!tilesDone && !dry) draw_tiles(c);

    for (int k = 0; k < n; k++) if (DRAWABLE(order[k])) run_event(order[k], 8, 73, NULL);      // Draw End

    // GUI layer: same screen rectangle, coordinates in GUI units
    D.inGui = 1; default_state(); D.target = 0; gfx_target(0); if (!dry) gfx_scissor(0, 0, 0, 0);     // GUI may draw outside the game view (side panels)
    set_phase_map((real)pw / D.guiW, (real)ph / D.guiH, px, py);
    for (int k = 0; k < n; k++) if (DRAWABLE(order[k])) run_event(order[k], 8, 64, NULL);
    if (!dry && dw_trophy_on) dw_trophy_draw();      // trophy.c: the achievement banner (GUI coordinates, on top of everything)
    D.target = 0; gfx_target(0);
    if (!dry) { gfx_scissor(0, 0, 0, 0); gfx_frame_end(); }
}

// ---------------------------------------------------------------- lookup
typedef struct { const char *name; NativeFn fn; } DTab;
static const DTab dtab[] = {
    {"draw_set_color", nf_draw_set_color}, {"draw_set_colour", nf_draw_set_color}, {"draw_set_alpha", nf_draw_set_alpha},
    {"draw_get_alpha", nf_draw_get_alpha}, {"draw_get_color", nf_draw_get_color}, {"draw_get_colour", nf_draw_get_color},
    {"draw_set_font", nf_draw_set_font}, {"draw_set_halign", nf_draw_set_halign}, {"draw_set_valign", nf_draw_set_valign},
    {"gpu_set_blendmode", nf_set_blend}, {"draw_sprite", nf_draw_sprite}, {"draw_sprite_ext", nf_draw_sprite_ext},
    {"draw_sprite_stretched", nf_draw_sprite_stretched}, {"draw_sprite_tiled", nf_draw_sprite_tiled}, {"draw_self", nf_draw_self},
    {"draw_rectangle", nf_draw_rectangle}, {"draw_circle", nf_draw_circle}, {"draw_line", nf_draw_line}, {"draw_line_colour", nf_draw_line_colour},
    {"draw_text", nf_draw_text}, {"draw_text_ext", nf_draw_text_ext}, {"draw_clear_alpha", nf_draw_clear_alpha}, {"draw_clear", nf_draw_clear},
    {"string_width", nf_string_width}, {"string_height", nf_string_height}, {"font_get_size", nf_font_get_size},
    {"surface_create", nf_surface_create}, {"surface_exists", nf_surface_exists}, {"surface_free", nf_surface_free},
    {"surface_get_width", nf_surface_get_width}, {"surface_get_height", nf_surface_get_height},
    {"surface_set_target", nf_surface_set_target}, {"surface_reset_target", nf_surface_reset_target}, {"surface_resize", nf_surface_resize},
    {"draw_surface", nf_draw_surface}, {"draw_surface_ext", nf_draw_surface_ext}, {"draw_surface_stretched", nf_draw_surface_stretched},
    {"shader_set", nf_shader_set}, {"shader_reset", nf_shader_reset},
    {"__view_get_native", nf_view_get_native},
    {"scrInView_native", nf_scr_in_view_native}, {"scrOutofview_native", nf_scr_outofview_native},
    {"tile_add_native", nf_tile_add_native}, {"tile_layer_find_native", nf_tile_layer_find_native},
    {"camera_get_view_x", nf_camera_get_view_x}, {"camera_get_view_y", nf_camera_get_view_y},
    {"camera_get_view_width", nf_camera_get_view_width}, {"camera_get_view_height", nf_camera_get_view_height},
    {"camera_set_view_size", nf_camera_set_view_size}, {"camera_set_view_pos", nf_camera_set_view_pos},
    {"camera_get_view_target", nf_camera_get_view_target}, {"camera_get_view_border_x", nf_camera_get_view_border_x},
    {"camera_get_view_border_y", nf_camera_get_view_border_y}, {"view_get_visible", nf_view_get_visible},
    {"view_get_xport", nf_view_get_xport}, {"view_get_yport", nf_view_get_yport}, {"view_get_wport", nf_view_get_wport}, {"view_get_hport", nf_view_get_hport},
    {"display_set_gui_size", nf_display_set_gui_size}, {"display_get_gui_width", nf_display_get_gui_width}, {"display_get_gui_height", nf_display_get_gui_height},
    {"window_get_width", nf_window_get_width}, {"window_get_height", nf_window_get_height},
    {NULL, NULL}
};
NativeFn draw_native_lookup(const char *name) {
    for (int i = 0; dtab[i].name; i++) if (!strcmp(dtab[i].name, name)) return dtab[i].fn;
    return NULL;
}
