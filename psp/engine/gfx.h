// gfx.h - rendering backend interface. Implemented by gfx_soft.c (headless software renderer, Linux, writes PNGs)
// and gfx_psp.c (sceGu). Colours are GameMaker colour ints (0x00BBGGRR). All coordinates are in target pixels;
// the engine (draw.c) does the room -> target mapping itself.
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include "real.h"

enum { BM_NORMAL = 0, BM_ADD = 1, BM_MAX = 2, BM_SUBTRACT = 3 };

int  gfx_init(int screenW, int screenH);
// PSP: show the screen turned 90 degrees (the console is held sideways, left side down). The engine then draws on a screenH x screenW portrait screen; the backend maps it
// to the real one (X = screenW - y, Y = x) for the screen target only. Other backends ignore it (the Linux harness simply draws the portrait screen).
void gfx_set_rotation(int on);
void gfx_frame_begin(void);
void gfx_frame_end(void);
void gfx_flush(void);                      // finish the frame that is still pending on the GPU and show it (test aid: freeze.cfg)

int  gfx_surf_create(int w, int h);          // id > 0, or 0 on failure
void gfx_surf_free(int id);
int  gfx_surf_exists(int id);
int  gfx_surf_w(int id);
int  gfx_surf_h(int id);

void gfx_target(int id);                     // 0 = screen
void gfx_scissor(int x, int y, int w, int h);   // w <= 0 disables
void gfx_blend(int mode);
void gfx_clear(uint32_t rgb, real alpha);

// Colour table (256 ABGR entries; entry 0 is transparent) used by the next gfx_tex calls. `gen` changes whenever the table contents change.
// The table must stay valid until the end of the frame. NULL is not allowed: pass G.pal for the unmodified palette.
void gfx_palette(const uint32_t *pal, unsigned gen);

// Texture rectangle (u,v,w,h) of atlas page `page`. The local rectangle (0,0,w,h) is mapped to the target with
//   x' = m[0]*lx + m[2]*ly + m[4],  y' = m[1]*lx + m[3]*ly + m[5]
// The texel is picked at the target pixel centre (same coverage rule as the GPU).
void gfx_tex(int page, int u, int v, int w, int h, const real *m, uint32_t rgb, real alpha);
// The texture rectangle (u,v,w,h) stretched over the axis-aligned target rectangle (xa,ya)-(xb,yb): what gfx_tex gives for m = [(xb-xa)/w 0 0 (yb-ya)/h xa ya], with the corners handed over exactly
// (the engine uses it to draw a run of overlapping opaque sprites as one quad, and needs the same rounded edges the separate draws had).
void gfx_tex_span(int page, int u, int v, int w, int h, real xa, real ya, real xb, real yb, uint32_t rgb, real alpha);
void gfx_surface(int id, const real *m, uint32_t rgb, real alpha);
void gfx_rect(real x1, real y1, real x2, real y2, uint32_t rgb, real alpha, int outline);   // x2/y2 exclusive
void gfx_line(real x1, real y1, real x2, real y2, uint32_t rgb, real alpha);
void gfx_circle(real cx, real cy, real r, uint32_t rgb, real alpha, int outline);

int  gfx_save_png(int id, const char *path);   // headless backend only (returns 0 elsewhere)
#endif
