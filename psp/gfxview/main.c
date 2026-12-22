// gfxview - loads the converted graphics pack (made from the user's own data.win by tools/PackGfx.csx)
// and draws either a raw atlas page or all frames of a sprite. Used to validate the pack format and
// the 8bpp-CLUT draw path on PSP before the runtime is built on top of it.
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

PSP_MODULE_INFO("gfxview", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);  // all free memory except 1 MB

#define BUF_W 512
#define SCR_W 480
#define SCR_H 272
#define PAGE 512

static unsigned int __attribute__((aligned(16))) list[262144];

static int exit_cb(int a, int b, void *c) { sceKernelExitGame(); return 0; }
static int cb_thread(SceSize args, void *argp) {
    int cb = sceKernelCreateCallback("exit", exit_cb, NULL);
    sceKernelRegisterExitCallback(cb);
    sceKernelSleepThreadCB();
    return 0;
}

static unsigned rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static int rds16(const unsigned char *p) { return (short)(p[0] | (p[1] << 8)); }
static unsigned rd32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

static unsigned char *load_file(const char *path, long *outsz) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *p = memalign(16, (sz + 15) & ~15L);
    if (!p) { fclose(f); return NULL; }
    if (fread(p, 1, sz, f) != (size_t)sz) { free(p); fclose(f); return NULL; }
    fclose(f);
    if (outsz) *outsz = sz;
    return p;
}

static void fail(const char *msg, const char *arg) {
    pspDebugScreenInit();
    pspDebugScreenPrintf("gfxview error: %s %s\n", msg, arg ? arg : "");
    sceKernelSleepThread();
}

typedef struct { unsigned short u, v; short x, y, z; } Vtx;

// ---- pack data ----
static unsigned char *pages, *palette, *itemsBin, *tilesBin, *spritesBin;
static unsigned numPages, numItems, numTiles, numSprites;
static const unsigned char **spriteRec;  // pointer to each sprite record

static int curPage = -1;
static void bind_page(int p) {
    if (p == curPage) return;
    sceGuTexImage(0, PAGE, PAGE, PAGE, pages + (size_t)p * PAGE * PAGE);
    curPage = p;
}

static void draw_tile(int page, int u, int v, int w, int h, int x, int y, int scale) {
    bind_page(page);
    Vtx *vt = sceGuGetMemory(2 * sizeof(Vtx));
    vt[0].u = u;      vt[0].v = v;      vt[0].x = x;             vt[0].y = y;             vt[0].z = 0;
    vt[1].u = u + w;  vt[1].v = v + h;  vt[1].x = x + w * scale; vt[1].y = y + h * scale; vt[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, vt);
}

// Draw one texture page item (whose placement inside the sprite box is TargetX/Y) with its box origin at (cx, cy).
static void draw_item(unsigned item, int cx, int cy, int scale) {
    if (item >= numItems) return;
    const unsigned char *it = itemsBin + 4 + (size_t)item * 22;
    unsigned first = rd32(it), count = rd16(it + 4);
    int tx = rds16(it + 6), ty = rds16(it + 8);
    for (unsigned i = 0; i < count; i++) {
        const unsigned char *t = tilesBin + 4 + (size_t)(first + i) * 14;
        draw_tile(t[0], rd16(t + 2), rd16(t + 4), rd16(t + 6), rd16(t + 8),
                  cx + (tx + (int)rd16(t + 10)) * scale, cy + (ty + (int)rd16(t + 12)) * scale, scale);
    }
}

static int find_sprite(const char *name, const unsigned char **rec) {
    for (unsigned i = 0; i < numSprites; i++) {
        const unsigned char *r = spriteRec[i];
        unsigned nl = rd16(r);
        if (nl == strlen(name) && memcmp(r + 2, name, nl) == 0) { *rec = r; return (int)i; }
    }
    return -1;
}

int main(void) {
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);

    long sz;
    palette = load_file("pack/gfx_palette.bin", &sz);   if (!palette) fail("cannot open", "pack/gfx_palette.bin");
    pages = load_file("pack/gfx_pages.bin", &sz);       if (!pages) fail("cannot open", "pack/gfx_pages.bin");
    numPages = sz / (PAGE * PAGE);
    itemsBin = load_file("pack/gfx_items.bin", &sz);    if (!itemsBin) fail("cannot open", "pack/gfx_items.bin");
    tilesBin = load_file("pack/gfx_tiles.bin", &sz);    if (!tilesBin) fail("cannot open", "pack/gfx_tiles.bin");
    spritesBin = load_file("pack/sprites.bin", &sz);    if (!spritesBin) fail("cannot open", "pack/sprites.bin");
    numItems = rd32(itemsBin);
    numTiles = rd32(tilesBin);
    numSprites = rd32(spritesBin);
    spriteRec = malloc(numSprites * sizeof(*spriteRec));
    {
        const unsigned char *p = spritesBin + 4;
        for (unsigned i = 0; i < numSprites; i++) {
            spriteRec[i] = p;
            unsigned nl = rd16(p);
            unsigned frames = rd16(p + 2 + nl + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 1 + 1);
            p += 2 + nl + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 1 + 1 + 2 + frames * 4;
        }
    }

    // optional view.cfg: "page N sx sy"  or  "sprite NAME scale"
    char mode[16] = "page", name[64] = "";
    int cfgPage = 0, sx = 0, sy = 0, scale = 3;
    FILE *cf = fopen("view.cfg", "r");
    if (cf) {
        if (fscanf(cf, "%15s", mode) == 1) {
            if (!strcmp(mode, "page")) fscanf(cf, "%d %d %d", &cfgPage, &sx, &sy);
            else if (!strcmp(mode, "sprite")) fscanf(cf, "%63s %d", name, &scale);
        }
        fclose(cf);
    }
    const unsigned char *spr = NULL;
    if (!strcmp(mode, "sprite") && find_sprite(name, &spr) < 0) fail("sprite not found:", name);

    // ---- GU init ----
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)0x88000, BUF_W);
    sceGuDepthBuffer((void *)0x110000, BUF_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    sceKernelDcacheWritebackAll();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    SceCtrlData pad, last;
    memset(&last, 0, sizeof(last));

    for (;;) {
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned pressed = pad.Buttons & ~last.Buttons;
        last = pad;
        if (!strcmp(mode, "page")) {
            if (pressed & PSP_CTRL_RTRIGGER) cfgPage = (cfgPage + 1) % numPages;
            if (pressed & PSP_CTRL_LTRIGGER) cfgPage = (cfgPage + numPages - 1) % numPages;
            if (pad.Buttons & PSP_CTRL_LEFT)  sx -= 4;
            if (pad.Buttons & PSP_CTRL_RIGHT) sx += 4;
            if (pad.Buttons & PSP_CTRL_UP)    sy -= 4;
            if (pad.Buttons & PSP_CTRL_DOWN)  sy += 4;
        }

        sceGuStart(GU_DIRECT, list);
        sceGuClearColor(0xff404040);
        sceGuClear(GU_COLOR_BUFFER_BIT);
        sceGuClutMode(GU_PSM_8888, 0, 0xff, 0);
        sceGuClutLoad(32, palette);
        sceGuTexMode(GU_PSM_T8, 0, 0, 0);
        curPage = -1;

        if (!strcmp(mode, "page")) {
            draw_tile(cfgPage, 0, 0, PAGE, PAGE, -sx, -sy, 1);
        } else {
            unsigned nl = rd16(spr);
            const unsigned char *q = spr + 2 + nl;
            int w = rd16(q), h = rd16(q + 2);
            unsigned frames = rd16(q + 4 + 2 + 2 + 2 + 2 + 2 + 2 + 1 + 1);
            const unsigned char *fr = q + 4 + 2 + 2 + 2 + 2 + 2 + 2 + 1 + 1 + 2;
            int cw = w * scale + 8, ch = h * scale + 8;
            int cols = SCR_W / cw; if (cols < 1) cols = 1;
            for (unsigned f = 0; f < frames; f++) {
                int cx = 4 + (f % cols) * cw, cy = 4 + (f / cols) * ch;
                draw_item(rd32(fr + f * 4), cx, cy, scale);
            }
        }
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
    return 0;
}
