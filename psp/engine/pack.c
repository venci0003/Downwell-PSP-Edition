// pack.c - loads the converted data pack (made from the user's own data.win by tools/Pack*.csx)
#include "dw.h"
#ifdef __PSP__
#include <malloc.h>
#endif

Game G;

static unsigned char *slurp(const char *dir, const char *name, long *sz) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "pack: cannot open %s\n", path); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
#ifdef __PSP__
    unsigned char *p = (unsigned char *)memalign(16, (n + 15) & ~15L);
#else
    unsigned char *p = (unsigned char *)malloc((n + 15) & ~15L);
#endif
    if (!p || fread(p, 1, n, f) != (size_t)n) { fclose(f); fprintf(stderr, "pack: short read %s\n", path); return NULL; }
    fclose(f);
    if (sz) *sz = n;
    return p;
}
static uint32_t U32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static int32_t I32(const uint8_t *p) { return (int32_t)U32(p); }
static float F32(const uint8_t *p) { uint32_t u = U32(p); float f; memcpy(&f, &u, 4); return f; }
static uint16_t U16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static int16_t I16(const uint8_t *p) { return (int16_t)U16(p); }

const char *str_at(int idx) {
    if (idx < 0 || (uint32_t)idx >= G.nstr) return "";
    return (const char *)G.strBlob + U32((const uint8_t *)&G.strOff[idx]);
}
DwStr *str_const(int idx) {
    if (idx < 0 || (uint32_t)idx >= G.nstr) idx = 0;
    if (!G.strCache[idx]) {
        const char *s = str_at(idx);
        int len = (int)strlen(s);
        DwStr *d = (DwStr *)malloc(sizeof(DwStr) + len);
        d->rc = 1 << 28; d->len = len; memcpy(d->s, s, len + 1);   // immortal
        G.strCache[idx] = d;
    }
    return G.strCache[idx];
}

int find_code(const char *name) {
    for (uint32_t i = 0; i < G.ncode; i++) if (!strcmp(str_at(G.code[i].name), name)) return (int)i;
    return -1;
}
int find_func(const char *name) {
    for (uint32_t i = 0; i < G.nfunc; i++) if (!strcmp(str_at(G.funcName[i]), name)) return (int)i;
    return -1;
}
int find_obj(const char *name) {
    for (uint32_t i = 0; i < G.nobj; i++) if (!strcmp(str_at(G.obj[i].name), name)) return (int)i;
    return -1;
}
int find_sprite(const char *name) {
    size_t n = strlen(name);
    for (uint32_t i = 0; i < G.nspr; i++) if ((size_t)G.spr[i].nameLen == n && !memcmp(G.spr[i].nameStr, name, n)) return (int)i;
    return -1;
}
int find_room(const char *name) {
    for (uint32_t i = 0; i < G.nroom; i++) if (!strcmp(str_at(G.room[i].name), name)) return (int)i;
    return -1;
}

#define NEED(p) do { if (!(p)) return -1; } while (0)

char dw_pack_dir[160] = "pack";           // where the converted data lives; save.c also looks for language.ini here
const char *dw_controls_file = "controls.bin";
const char *dw_intro_file = NULL;           // optional extra boot picture; none by default (the old "turn your PSP sideways" page was dropped)
int pack_load(const char *dir) {
    long sz; uint8_t *b;
    snprintf(dw_pack_dir, sizeof dw_pack_dir, "%s", dir);
    memset(&G, 0, sizeof G);

    NEED(b = slurp(dir, "strings.bin", &sz));
    G.nstr = U32(b); G.strOff = (const uint32_t *)(b + 4);
    G.strBlob = b + 4 + (G.nstr + 1) * 4;
    G.strCache = (DwStr **)calloc(G.nstr + 1, sizeof(DwStr *));

    NEED(b = slurp(dir, "vars.bin", &sz));
    G.nvar = U32(b); G.vars = (const VarRec *)(b + 4);
    G.vbi = (int16_t *)malloc(G.nvar * sizeof(int16_t));

    NEED(b = slurp(dir, "funcs.bin", &sz));
    G.nfunc = U32(b); G.funcName = (const int32_t *)(b + 4);
    G.func = (FuncMeta *)calloc(G.nfunc, sizeof(FuncMeta));

    NEED(b = slurp(dir, "code.bin", &sz));
    G.ncode = U32(b); G.ninstr = U32(b + 4);
    G.code = (const CodeEnt *)(b + 8);
    G.ins = (const Ins *)(b + 8 + G.ncode * sizeof(CodeEnt));
#ifdef __PSP__
    // doubles are emulated on the PSP CPU: pre-convert double push-constants to float once (x=1 marks "a holds float bits")
    for (uint32_t i = 0; i < G.ninstr; i++) {
        Ins *w = (Ins *)&G.ins[i];
        if (w->op >= 0xC0 && w->op <= 0xC3 && w->t1 == 0) {
            int64_t bits = ((int64_t)(uint32_t)w->b << 32) | (uint32_t)w->a; double d; memcpy(&d, &bits, 8);
            float fl = (float)d; memcpy(&w->a, &fl, 4); w->x = 1;
        }
    }
#endif

    // objects
    NEED(b = slurp(dir, "objects.bin", &sz));
    G.nobj = U32(b); G.obj = (ObjDef *)calloc(G.nobj, sizeof(ObjDef));
    {
        const uint8_t *p = b + 4;
        for (uint32_t i = 0; i < G.nobj; i++) {
            ObjDef *o = &G.obj[i];
            o->name = I32(p); o->sprite = I32(p + 4); o->mask = I32(p + 8); o->parent = I32(p + 12); o->depth = I32(p + 16);
            o->visible = p[20]; o->solid = p[21]; o->persistent = p[22];
            o->nev = I32(p + 24);
            p += 28;
            o->ev = (EvRec *)malloc((o->nev + 1) * sizeof(EvRec));
            for (int e = 0; e < o->nev; e++, p += 12) {
                o->ev[e].type = p[0]; o->ev[e].sub = I32(p + 4); o->ev[e].code = I32(p + 8);
            }
        }
    }
    // rooms
    NEED(b = slurp(dir, "rooms.bin", &sz));
    G.nroom = U32(b); G.room = (RoomDef *)calloc(G.nroom, sizeof(RoomDef));
    {
        const uint8_t *p = b + 4;
        for (uint32_t i = 0; i < G.nroom; i++) {
            RoomDef *r = &G.room[i];
            r->name = I32(p); r->w = U32(p + 4); r->h = U32(p + 8); r->speed = U32(p + 12); r->persistent = I32(p + 16);
            r->bgcolor = U32(p + 20); r->drawbg = I32(p + 24); r->creation = I32(p + 28);
            p += 32;
            for (int v = 0; v < 8; v++, p += 56) {
                int32_t *dst = &r->view[v].enabled;
                for (int k = 0; k < 14; k++) dst[k] = I32(p + k * 4);
            }
            r->ninst = U32(p); p += 4;
            r->inst = (RoomInst *)calloc(r->ninst + 1, sizeof(RoomInst));
            for (uint32_t k = 0; k < r->ninst; k++, p += 52) {
                RoomInst *ri = &r->inst[k];
                ri->obj = I32(p); ri->x = I32(p + 4); ri->y = I32(p + 8); ri->id = I32(p + 12); ri->creation = I32(p + 16);
                ri->sx = F32(p + 20); ri->sy = F32(p + 24); ri->color = U32(p + 28); ri->rot = F32(p + 32); ri->imgspeed = F32(p + 36);
                ri->imgindex = I32(p + 40); ri->precreate = I32(p + 44); ri->depth = I32(p + 48);
            }
            r->nlayer = U32(p); p += 4;
            r->layer = (RoomLayer *)calloc(r->nlayer + 1, sizeof(RoomLayer));
            for (uint32_t k = 0; k < r->nlayer; k++) {
                RoomLayer *l = &r->layer[k];
                l->name = I32(p); l->id = U32(p + 4); l->type = I32(p + 8); l->depth = I32(p + 12);
                l->xoff = F32(p + 16); l->yoff = F32(p + 20); l->hspeed = F32(p + 24); l->vspeed = F32(p + 28); l->visible = I32(p + 32);
                p += 36;
                if (l->type == 1) {            // background
                    l->spr = I32(p); l->tileh = I32(p + 4); l->tilev = I32(p + 8); l->stretch = I32(p + 12); l->color = U32(p + 16); l->fg = I32(p + 20);
                    p += 24;
                } else if (l->type == 4) {     // tiles (not used by this game; skip safely)
                    int tx = I32(p + 4), ty = I32(p + 8);
                    p += 12 + (size_t)tx * ty * 4;
                }
            }
        }
    }
    // sprites + masks
    NEED(b = slurp(dir, "sprites.bin", &sz));
    G.nspr = U32(b); G.spr = (SpriteDef *)calloc(G.nspr, sizeof(SpriteDef));
    {
        // names live in the sprite table itself; register them as extra constant strings by pointer
        const uint8_t *p = b + 4;
        for (uint32_t i = 0; i < G.nspr; i++) {
            SpriteDef *s = &G.spr[i];
            s->rec = p;
            unsigned nl = U16(p); p += 2;
            s->nameStr = (const char *)p; s->nameLen = (int)nl; p += nl;
            s->w = U16(p); s->h = U16(p + 2); s->ox = I16(p + 4); s->oy = I16(p + 6);
            s->ml = I16(p + 8); s->mr = I16(p + 10); s->mt = I16(p + 12); s->mb = I16(p + 14);
            s->bbmode = p[16]; s->sepmask = p[17]; p += 18;
            s->frames = U16(p); p += 2;
            s->frameItems = p; p += 4 * s->frames;
        }
    }
    for (uint32_t i = 0; i < G.nspr; i++) { G.spr[i].animSpeed = 1; G.spr[i].animType = 1; }
    {
        uint8_t *an = slurp(dir, "sprite_anim.bin", &sz);
        if (an) for (uint32_t i = 0; i < G.nspr && i < U32(an); i++) { G.spr[i].animSpeed = F32(an + 4 + i * 8); G.spr[i].animType = an[8 + i * 8]; }
    }
    {
        uint8_t *m = slurp(dir, "masks.bin", &sz);
        if (m) {
            const uint8_t *p = m + 4;
            for (uint32_t i = 0; i < G.nspr; i++) {
                SpriteDef *s = &G.spr[i];
                s->nmask = U16(p); s->maskw = U16(p + 2); s->maskh = U16(p + 4); p += 6;
                s->mask = (const uint8_t **)calloc(s->nmask + 1, sizeof(uint8_t *));
                for (int k = 0; k < s->nmask; k++) { int len = I32(p); s->mask[k] = p + 4; p += 4 + len; }
            }
        }
    }
    // sounds
    {
        uint8_t *sn = slurp(dir, "sounds.bin", &sz);
        if (sn) {
            G.nsound = U32(sn); G.soundName = (int32_t *)malloc((G.nsound + 1) * sizeof(int32_t));
            for (uint32_t i = 0; i < G.nsound; i++) G.soundName[i] = I32(sn + 4 + i * 28);
        }
    }
    // scripts / global init / room order
    NEED(b = slurp(dir, "scripts.bin", &sz));
    {
        const uint8_t *p = b;
        uint32_t ns = U32(p); p += 4 + ns * 8;
        G.nglobalInit = U32(p); p += 4;
        G.globalInit = (int32_t *)malloc((G.nglobalInit + 1) * sizeof(int32_t));
        for (uint32_t i = 0; i < G.nglobalInit; i++, p += 4) G.globalInit[i] = I32(p);
        G.nroomOrder = U32(p); p += 4;
        G.roomOrder = (int32_t *)malloc((G.nroomOrder + 1) * sizeof(int32_t));
        for (uint32_t i = 0; i < G.nroomOrder; i++, p += 4) G.roomOrder[i] = I32(p);
        G.winW = I32(p); G.winH = I32(p + 4);
    }
    // graphics tables (optional: headless logic tests can run without them)
    {
        uint8_t *pg = slurp(dir, "gfx_pages.bin", &sz);
        if (pg) { G.pages = pg; G.npages = sz / (512 * 512); }
        // optional port pictures, each appended as one more 512x512 page: the controls picture (drawn in place of the game's own sprControls splash, or by the boot screens)
        // and the landscape "turn your PSP sideways" intro picture (boot screens only). Both are u16 w, u16 h, then w*h palette indices.
        if (G.pages) {
            static const struct { const char **name; int *page, *w, *h; } extra[2] = { { &dw_controls_file, &G.ctlPage, &G.ctlW, &G.ctlH }, { &dw_intro_file, &G.introPage, &G.introW, &G.introH } };
            uint8_t *pic[2] = { NULL, NULL }; int pw[2] = { 0, 0 }, ph[2] = { 0, 0 }, nadd = 0;
            for (int e = 0; e < 2; e++) {
                if (!*extra[e].name) continue;
                char cp[512]; snprintf(cp, sizeof cp, "%s/%s", dir, *extra[e].name);
                FILE *cf = fopen(cp, "rb");
                if (!cf) continue;
                fclose(cf);
                long psz2 = 0; uint8_t *cb = slurp(dir, *extra[e].name, &psz2);
                int cw = cb ? U16(cb) : 0, ch = cb ? U16(cb + 2) : 0;
                if (cb && cw > 0 && ch > 0 && cw <= 512 && ch <= 512 && psz2 >= 4 + (long)cw * ch) { pic[e] = cb; pw[e] = cw; ph[e] = ch; nadd++; }
                else free(cb);
            }
            if (nadd) {
                size_t psz = 512 * 512, np = G.npages;
#ifdef __PSP__
                uint8_t *grown = (uint8_t *)memalign(16, (np + nadd) * psz);
#else
                uint8_t *grown = (uint8_t *)malloc((np + nadd) * psz);
#endif
                if (grown) {
                    memcpy(grown, G.pages, np * psz); memset(grown + np * psz, 0, nadd * psz);
                    size_t at = np;
                    for (int e = 0; e < 2; e++) {
                        if (!pic[e]) continue;
                        for (int y = 0; y < ph[e]; y++) memcpy(grown + at * psz + (size_t)y * 512, pic[e] + 4 + (size_t)y * pw[e], pw[e]);
                        *extra[e].page = (int)at; *extra[e].w = pw[e]; *extra[e].h = ph[e]; at++;
                    }
                    free(G.pages); G.pages = grown; G.npages = (uint32_t)at;
                }
                for (int e = 0; e < 2; e++) free(pic[e]);
            }
        }
        uint8_t *pl = slurp(dir, "gfx_palette.bin", &sz);
        if (pl) for (int i = 0; i < 256; i++) G.pal[i] = pl[i * 4] | (pl[i * 4 + 1] << 8) | (pl[i * 4 + 2] << 16) | ((uint32_t)pl[i * 4 + 3] << 24);
        {   // optional: packs made before the shader tool have no shaders.bin, and every shader then stays a no-op
            char sp[512]; snprintf(sp, sizeof sp, "%s/shaders.bin", dir);
            FILE *sf = fopen(sp, "rb");
            if (sf) {
                fclose(sf);
                uint8_t *sh = slurp(dir, "shaders.bin", &sz);
                if (sh && sz >= 4 && sz >= 4 + (long)U32(sh) * 32) {
                    G.nshader = U32(sh); G.shader = (ShaderDef *)calloc(G.nshader + 1, sizeof(ShaderDef));
                    for (uint32_t i = 0; i < G.nshader; i++) {
                        const uint8_t *p = sh + 4 + i * 32; ShaderDef *d = &G.shader[i];
                        d->kind = p[0]; d->flags = p[1]; d->period = p[2]; d->gthr = U16(p + 4); d->step = U16(p + 6);
                        for (int k = 0; k < 4; k++) for (int c = 0; c < 3; c++) d->col[k][c] = U16(p + 8 + (k * 3 + c) * 2);
                    }
                }
                free(sh);
            }
        }
        uint8_t *it = slurp(dir, "gfx_items.bin", &sz);
        if (it) {
            G.nitem = U32(it); G.item = (ItemDef *)calloc(G.nitem + 1, sizeof(ItemDef));
            for (uint32_t i = 0; i < G.nitem; i++) {
                const uint8_t *p = it + 4 + i * 22; ItemDef *d = &G.item[i];
                d->first = U32(p); d->count = U16(p + 4); d->tx = I16(p + 6); d->ty = I16(p + 8); d->tw = U16(p + 10); d->th = U16(p + 12);
                d->bw = U16(p + 14); d->bh = U16(p + 16); d->sw = U16(p + 18); d->sh = U16(p + 20);
            }
        }
        uint8_t *tl = slurp(dir, "gfx_tiles.bin", &sz);
        if (tl) {
            G.ntile = U32(tl); G.tile = (TileDef *)calloc(G.ntile + 1, sizeof(TileDef));
            for (uint32_t i = 0; i < G.ntile; i++) {
                const uint8_t *p = tl + 4 + i * 14; TileDef *d = &G.tile[i];
                d->page = p[0]; d->u = U16(p + 2); d->v = U16(p + 4); d->w = U16(p + 6); d->h = U16(p + 8); d->dx = U16(p + 10); d->dy = U16(p + 12);
            }
        }
        uint8_t *fn = slurp(dir, "fonts.bin", &sz);
        if (fn) {
            G.nfont = U32(fn); G.font = (FontDef *)calloc(G.nfont + 1, sizeof(FontDef));
            const uint8_t *p = fn + 4;
            for (uint32_t i = 0; i < G.nfont; i++) {
                FontDef *f = &G.font[i];
                f->name = I32(p); f->item = I32(p + 4); f->em = F32(p + 8); f->lineh = I32(p + 12); /* sx,sy,ascender skipped */
                f->nglyph = U16(p + 28); p += 32;
                f->g = (Glyph *)calloc(f->nglyph + 1, sizeof(Glyph));
                for (int k = 0; k < f->nglyph; k++, p += 14) {
                    f->g[k].ch = U16(p); f->g[k].sx = I16(p + 2); f->g[k].sy = I16(p + 4); f->g[k].sw = I16(p + 6); f->g[k].sh = I16(p + 8); f->g[k].shift = I16(p + 10); f->g[k].off = I16(p + 12);
                }
            }
        }
    }
    return 0;
}
