// gfx_null.c - do-nothing rendering backend for profiling the engine on its own (gprof builds): same interface as gfx_soft.c / gfx_psp.c, no pixel work.
#include "dw.h"
#include "gfx.h"
static int sw, sh, rot, nsurf = 1, ssw[64], ssh[64];
unsigned long gfx_null_tex, gfx_null_other;
int gfx_init(int w, int h) { sw = w; sh = h; return 0; }
void gfx_set_rotation(int on) { rot = on; }
void gfx_frame_begin(void) {}
void gfx_frame_end(void) {}
void gfx_flush(void) {}
int gfx_surf_create(int w, int h) { if (nsurf >= 64) return 0; ssw[nsurf] = w; ssh[nsurf] = h; return nsurf++; }
void gfx_surf_free(int id) { (void)id; }
int gfx_surf_exists(int id) { return id >= 0 && id < nsurf; }
int gfx_surf_w(int id) { return id == 0 ? sw : (id < nsurf ? ssw[id] : 0); }
int gfx_surf_h(int id) { return id == 0 ? sh : (id < nsurf ? ssh[id] : 0); }
void gfx_target(int id) { (void)id; }
void gfx_scissor(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void gfx_blend(int mode) { (void)mode; }
void gfx_clear(uint32_t rgb, real alpha) { (void)rgb; (void)alpha; gfx_null_other++; }
void gfx_palette(const uint32_t *pal, unsigned gen) { (void)pal; (void)gen; }
void gfx_tex(int page, int u, int v, int w, int h, const real *m, uint32_t rgb, real alpha) { (void)page; (void)u; (void)v; (void)w; (void)h; (void)m; (void)rgb; (void)alpha; gfx_null_tex++; }
void gfx_tex_span(int page, int u, int v, int w, int h, real xa, real ya, real xb, real yb, uint32_t rgb, real alpha) { (void)page; (void)u; (void)v; (void)w; (void)h; (void)xa; (void)ya; (void)xb; (void)yb; (void)rgb; (void)alpha; gfx_null_tex++; }
void gfx_surface(int id, const real *m, uint32_t rgb, real alpha) { (void)id; (void)m; (void)rgb; (void)alpha; gfx_null_other++; }
void gfx_rect(real x1, real y1, real x2, real y2, uint32_t rgb, real alpha, int outline) { (void)x1; (void)y1; (void)x2; (void)y2; (void)rgb; (void)alpha; (void)outline; gfx_null_other++; }
void gfx_line(real x1, real y1, real x2, real y2, uint32_t rgb, real alpha) { (void)x1; (void)y1; (void)x2; (void)y2; (void)rgb; (void)alpha; gfx_null_other++; }
void gfx_circle(real cx, real cy, real r, uint32_t rgb, real alpha, int outline) { (void)cx; (void)cy; (void)r; (void)rgb; (void)alpha; (void)outline; gfx_null_other++; }
int gfx_save_png(int id, const char *path) { (void)id; (void)path; return 0; }
