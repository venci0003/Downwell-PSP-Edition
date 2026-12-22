// gfx_soft.c - headless software renderer used for Linux-side verification of the engine (not shipped on PSP).
#include "dw.h"
#include "gfx.h"

typedef struct { int w, h; uint8_t *px; } Surf;     // RGBA8
#define MAXS 64
static Surf S[MAXS];
static int cur = 0, blend = BM_NORMAL;
static int sc_on = 0, sc_x0, sc_y0, sc_x1, sc_y1;
// Empty-surface tracking (same rules as gfx_psp.c, where it saves GPU time): S_empty[i] = 1 means surface i is KNOWN to be fully transparent. A draw into a surface clears the flag, a transparent clear sets it,
// and blitting an empty surface (any blend but MAX) changes nothing, so it is skipped. DW_NOSKIP=1 turns the skipping off (A/B image comparison), DW_CHKSKIP=1 checks every skip against the real pixels.
static uint8_t S_empty[64];
static int sk_off = -1, sk_chk = 0;
static unsigned long st_blit = 0, st_blit_skip = 0, st_clear = 0, st_clear_skip = 0, st_chk_bad = 0;
static void sk_report(void) { fprintf(stderr, "skipstats: surface blits %lu (skippable %lu = %.1f%%), surface clears %lu (redundant %lu = %.1f%%), flag/pixel mismatches %lu\n", st_blit, st_blit_skip, st_blit ? 100.0 * st_blit_skip / st_blit : 0.0, st_clear, st_clear_skip, st_clear ? 100.0 * st_clear_skip / st_clear : 0.0, st_chk_bad); }

int gfx_init(int w, int h) {
    memset(S, 0, sizeof S);
    S[0].w = w; S[0].h = h; S[0].px = (uint8_t *)calloc((size_t)w * h, 4);
    memset(S_empty, 0, sizeof S_empty);
    sk_off = getenv("DW_NOSKIP") != NULL; sk_chk = getenv("DW_CHKSKIP") != NULL; atexit(sk_report);
    return S[0].px ? 0 : -1;
}
static int lg_frame = 0, lg_want = -1, lg_on = 0;
#define LG(...) do { if (lg_on) fprintf(stderr, __VA_ARGS__); } while (0)
void gfx_frame_begin(void) { if (lg_want < 0) lg_want = getenv("DW_GFXLOG") ? atoi(getenv("DW_GFXLOG")) : -2; lg_frame++; lg_on = lg_frame == lg_want; LG("== gfx frame %d\n", lg_frame); }
void gfx_frame_end(void) {}
void gfx_flush(void) {}
void gfx_set_rotation(int on) { (void)on; }      // the harness draws the portrait screen as it is

int gfx_surf_create(int w, int h) {
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
    for (int i = 1; i < MAXS; i++) if (!S[i].px) {
        S[i].w = w; S[i].h = h; S[i].px = (uint8_t *)calloc((size_t)w * h, 4);
        S_empty[i] = 0;                                          // like fresh VRAM on the PSP: contents unknown until the first clear
        return S[i].px ? i : 0;
    }
    return 0;
}
void gfx_surf_free(int id) { if (id > 0 && id < MAXS && S[id].px) { free(S[id].px); S[id].px = NULL; if (cur == id) cur = 0; } }
int gfx_surf_exists(int id) { return id >= 0 && id < MAXS && S[id].px != NULL; }
int gfx_surf_w(int id) { return gfx_surf_exists(id) ? S[id].w : 0; }
int gfx_surf_h(int id) { return gfx_surf_exists(id) ? S[id].h : 0; }
void gfx_target(int id) { LG("target %d\n", id); if (gfx_surf_exists(id)) cur = id; }
void gfx_scissor(int x, int y, int w, int h) { LG("scissor %d %d %d %d\n", x, y, w, h); if (w <= 0 || h <= 0) { sc_on = 0; return; } sc_on = 1; sc_x0 = x; sc_y0 = y; sc_x1 = x + w; sc_y1 = y + h; }
void gfx_blend(int mode) { LG("blend %d\n", mode); blend = mode; }

static void clip(int *x0, int *y0, int *x1, int *y1) {
    Surf *s = &S[cur];
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > s->w) *x1 = s->w;
    if (*y1 > s->h) *y1 = s->h;
    if (cur == 0 && sc_on) {
        if (*x0 < sc_x0) *x0 = sc_x0;
        if (*y0 < sc_y0) *y0 = sc_y0;
        if (*x1 > sc_x1) *x1 = sc_x1;
        if (*y1 > sc_y1) *y1 = sc_y1;
    }
}
static inline uint8_t cl8(double v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)(v + 0.5)); }

// sa = final source alpha (0..1), src = r,g,b (0..255)
static inline void plot(uint8_t *d, double r, double g, double b, double sa) {
    if (sa <= 0) return;
    switch (blend) {
    case BM_ADD:
        d[0] = cl8(d[0] + r * sa); d[1] = cl8(d[1] + g * sa); d[2] = cl8(d[2] + b * sa); d[3] = cl8(d[3] + 255.0 * sa * sa); break;
    case BM_SUBTRACT:
        d[0] = cl8(d[0] - r * sa); d[1] = cl8(d[1] - g * sa); d[2] = cl8(d[2] - b * sa); d[3] = cl8(d[3] - 255.0 * sa * sa); break;
    case BM_MAX: {
        double nr = r * sa, ng = g * sa, nb = b * sa;
        d[0] = cl8(nr > d[0] * (1 - sa) ? nr : d[0] * (1 - sa)); d[1] = cl8(ng > d[1] * (1 - sa) ? ng : d[1] * (1 - sa)); d[2] = cl8(nb > d[2] * (1 - sa) ? nb : d[2] * (1 - sa));
        d[3] = cl8(d[3] + 255.0 * sa * sa * (1 - d[3] / 255.0)); break; }
    default:
        d[0] = cl8(r * sa + d[0] * (1 - sa)); d[1] = cl8(g * sa + d[1] * (1 - sa)); d[2] = cl8(b * sa + d[2] * (1 - sa));
        d[3] = cl8(255.0 * sa * sa + d[3] * (1 - sa)); break;
    }
}

void gfx_clear(uint32_t rgb, double alpha) {
    LG("clear %06x a=%.2f cur=%d\n", rgb, alpha, cur);
    Surf *s = &S[cur];
    uint8_t r = rgb & 255, g = (rgb >> 8) & 255, b = (rgb >> 16) & 255, a = cl8(alpha * 255);
    if (cur) {
        st_clear++;
        if (a == 0 && S_empty[cur]) {                            // already fully transparent: nothing to do
            st_clear_skip++;
            if (sk_chk) for (int i = 0; i < s->w * s->h; i++) if (s->px[i * 4 + 3]) { st_chk_bad++; break; }
            if (!sk_off) return;
        }
        S_empty[cur] = a == 0;
    }
    for (int i = 0; i < s->w * s->h; i++) { s->px[i * 4] = r; s->px[i * 4 + 1] = g; s->px[i * 4 + 2] = b; s->px[i * 4 + 3] = a; }
}

typedef struct { double a, b, c, d, e, f, det; } Inv;
static int make_inv(const real *m, Inv *iv) {
    double det = m[0] * m[3] - m[1] * m[2];
    if (fabs(det) < 1e-12) return 0;
    iv->a = m[0]; iv->b = m[1]; iv->c = m[2]; iv->d = m[3]; iv->e = m[4]; iv->f = m[5]; iv->det = det;
    return 1;
}
static void bounds(const real *m, int w, int h, int *x0, int *y0, int *x1, int *y1) {
    double xs[4] = { 0, (double)w, 0, (double)w }, ys[4] = { 0, 0, (double)h, (double)h };
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (int k = 0; k < 4; k++) {
        double X = m[0] * xs[k] + m[2] * ys[k] + m[4], Y = m[1] * xs[k] + m[3] * ys[k] + m[5];
        if (X < minx) minx = X; if (X > maxx) maxx = X; if (Y < miny) miny = Y; if (Y > maxy) maxy = Y;
    }
    *x0 = (int)floor(minx); *y0 = (int)floor(miny); *x1 = (int)ceil(maxx) + 1; *y1 = (int)ceil(maxy) + 1;
}

static const uint32_t *cur_pal = NULL;
void gfx_palette(const uint32_t *pal, unsigned gen) { (void)gen; cur_pal = pal; }
#ifdef DW_PROFILE
extern int cur_ev_obj; long dw_ptex[8192];      // profile build: texture draws per object whose event (or script) asked for them; [8191] = none (room tiles)
#endif
void gfx_tex(int page, int u, int v, int w, int h, const real *m, uint32_t rgb, double alpha) {
#ifdef DW_PROFILE
    dw_ptex[cur_ev_obj >= 0 && cur_ev_obj < 8191 ? cur_ev_obj : 8191]++;
#endif
    LG("tex pg%d %d,%d %dx%d m=[%.1f %.1f %.1f %.1f %.1f %.1f] rgb=%06x a=%.2f cur=%d\n", page, u, v, w, h, (double)m[0], (double)m[1], (double)m[2], (double)m[3], (double)m[4], (double)m[5], rgb, alpha, cur);
    if (!G.pages || page < 0 || (uint32_t)page >= G.npages) return;
    if (cur) S_empty[cur] = 0;
    Inv iv; if (!make_inv(m, &iv)) return;
    int x0, y0, x1, y1; bounds(m, w, h, &x0, &y0, &x1, &y1); clip(&x0, &y0, &x1, &y1);
    const uint8_t *pg = G.pages + (size_t)page * 512 * 512;
    double tr = (rgb & 255) / 255.0, tg = ((rgb >> 8) & 255) / 255.0, tb = ((rgb >> 16) & 255) / 255.0;
    Surf *s = &S[cur];
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        double dx = x + 0.5 - iv.e, dy = y + 0.5 - iv.f;
        double lx = (iv.d * dx - iv.c * dy) / iv.det, ly = (-iv.b * dx + iv.a * dy) / iv.det;
        if (lx < 0 || ly < 0 || lx >= w || ly >= h) continue;
        uint8_t idx = pg[(size_t)(v + (int)ly) * 512 + (u + (int)lx)];
        if (!idx) continue;
        uint32_t c = (cur_pal ? cur_pal : G.pal)[idx];
        double sa = ((c >> 24) & 255) / 255.0 * alpha;
        plot(&s->px[((size_t)y * s->w + x) * 4], (c & 255) * tr, ((c >> 8) & 255) * tg, ((c >> 16) & 255) * tb, sa);
    }
}

void gfx_tex_span(int page, int u, int v, int w, int h, real xa, real ya, real xb, real yb, uint32_t rgb, real alpha) {
    real m[6] = { (xb - xa) / w, 0, 0, (yb - ya) / h, xa, ya };
    gfx_tex(page, u, v, w, h, m, rgb, alpha);
}

void gfx_surface(int id, const real *m, uint32_t rgb, double alpha) {
    LG("surface %d a=%.2f cur=%d\n", id, alpha, cur);
    if (!gfx_surf_exists(id) || id == cur) return;
    st_blit++;
    if (id > 0 && S_empty[id] && blend != BM_MAX) {            // a fully transparent source changes nothing under normal / add / subtract blending
        st_blit_skip++;
        if (sk_chk) { const Surf *q = &S[id]; for (int i = 0; i < q->w * q->h; i++) if (q->px[i * 4 + 3]) { st_chk_bad++; break; } }
        if (!sk_off) return;
    }
    if (cur) S_empty[cur] = 0;
    Inv iv; if (!make_inv(m, &iv)) return;
    Surf *src = &S[id], *s = &S[cur];
    int x0, y0, x1, y1; bounds(m, src->w, src->h, &x0, &y0, &x1, &y1); clip(&x0, &y0, &x1, &y1);
    double tr = (rgb & 255) / 255.0, tg = ((rgb >> 8) & 255) / 255.0, tb = ((rgb >> 16) & 255) / 255.0;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        double dx = x + 0.5 - iv.e, dy = y + 0.5 - iv.f;
        double lx = (iv.d * dx - iv.c * dy) / iv.det, ly = (-iv.b * dx + iv.a * dy) / iv.det;
        if (lx < 0 || ly < 0 || lx >= src->w || ly >= src->h) continue;
        const uint8_t *p = &src->px[((size_t)(int)ly * src->w + (int)lx) * 4];
        plot(&s->px[((size_t)y * s->w + x) * 4], p[0] * tr, p[1] * tg, p[2] * tb, p[3] / 255.0 * alpha);
    }
}

static void put(int x, int y, uint32_t rgb, double alpha) {
    Surf *s = &S[cur];
    int x0 = x, y0 = y, x1 = x + 1, y1 = y + 1; clip(&x0, &y0, &x1, &y1);
    if (x0 >= x1 || y0 >= y1) return;
    plot(&s->px[((size_t)y * s->w + x) * 4], rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255, alpha);
}
static int ipx(double v) { return (int)floor(v + 0.5); }

void gfx_rect(double fx1, double fy1, double fx2, double fy2, uint32_t rgb, double alpha, int outline) {
    LG("rect %.1f %.1f %.1f %.1f rgb=%06x a=%.2f o=%d cur=%d\n", fx1, fy1, fx2, fy2, rgb, alpha, outline, cur);
    if (cur) S_empty[cur] = 0;
    int x1 = ipx(fx1), y1 = ipx(fy1), x2 = ipx(fx2), y2 = ipx(fy2);      // [x1,x2) x [y1,y2)
    if (x2 <= x1) x2 = x1 + 1;
    if (y2 <= y1) y2 = y1 + 1;
    if (!outline) {
        int cx0 = x1, cy0 = y1, cx1 = x2, cy1 = y2; clip(&cx0, &cy0, &cx1, &cy1);
        Surf *s = &S[cur];
        for (int y = cy0; y < cy1; y++) for (int x = cx0; x < cx1; x++) plot(&s->px[((size_t)y * s->w + x) * 4], rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255, alpha);
    } else {
        for (int x = x1; x < x2; x++) { put(x, y1, rgb, alpha); put(x, y2 - 1, rgb, alpha); }
        for (int y = y1 + 1; y < y2 - 1; y++) { put(x1, y, rgb, alpha); put(x2 - 1, y, rgb, alpha); }
    }
}

void gfx_line(double x1, double y1, double x2, double y2, uint32_t rgb, double alpha) {
    if (cur) S_empty[cur] = 0;
    double dx = x2 - x1, dy = y2 - y1;
    int n = (int)ceil(fmax(fabs(dx), fabs(dy))); if (n < 1) n = 1;
    int lx = -1000000, ly = -1000000;
    for (int i = 0; i <= n; i++) {
        int px = (int)floor(x1 + dx * i / n), py = (int)floor(y1 + dy * i / n);
        if (px == lx && py == ly) continue;
        put(px, py, rgb, alpha); lx = px; ly = py;
    }
}

void gfx_circle(double cx, double cy, double r, uint32_t rgb, double alpha, int outline) {
    if (cur) S_empty[cur] = 0;
    int x0 = (int)floor(cx - r) - 1, x1 = (int)ceil(cx + r) + 1, y0 = (int)floor(cy - r) - 1, y1 = (int)ceil(cy + r) + 1;
    int cx0 = x0, cy0 = y0, cx1 = x1, cy1 = y1; clip(&cx0, &cy0, &cx1, &cy1);
    double ri = r - 1.0; if (ri < 0) ri = 0;
    for (int y = cy0; y < cy1; y++) for (int x = cx0; x < cx1; x++) {
        double dx = x + 0.5 - cx, dy = y + 0.5 - cy, d2 = dx * dx + dy * dy;
        if (d2 > r * r) continue;
        if (outline && d2 < ri * ri) continue;
        put(x, y, rgb, alpha);
    }
}

int png_write_rgba(const char *path, int w, int h, const uint8_t *rgba, int stride, int opaque);
int gfx_save_png(int id, const char *path) {
    if (!gfx_surf_exists(id)) return 0;
    return png_write_rgba(path, S[id].w, S[id].h, S[id].px, S[id].w * 4, id == 0);
}
