// collide.c - collision queries (place_meeting, collision_*, ...) and Collision events.
// Masks are the sprite's collision bounding box (only 4 sprites in the game use precise masks; they are treated as boxes for now).
#include "dw.h"

#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define A(i) ((i) < argc ? v_num(a[i]) : 0.0)
#define UNUSED (void)f; (void)argc; (void)a

typedef struct { int l, t, r, b; } Box;      // r,b exclusive

static inline int ri(real v) { real w = v + 0.5f; int t = (int)w; return t - ((real)t > w); }      // floor(v + 0.5) without a libm call

// Per-sprite collision box relative to the sprite origin (unscaled, at least 1 px each way), kept in a small table so a query touches 8 bytes per sprite
// instead of the whole SpriteDef.
typedef struct { int16_t l, t, r, b; } SprBB;
static SprBB *sbb;
static void sbb_build(void) {
    sbb = (SprBB *)calloc(G.nspr + 1, sizeof(SprBB));
    for (uint32_t s = 0; s < G.nspr; s++) {
        const SpriteDef *sp = &G.spr[s];
        // A sprite without any image (sprMaskNothing, noMask, sprite357: 32 x 32, mask 0,0,0,0) is the game's "no collision mask": a gem pile that has been broken swaps its mask to noMask. Read as a rectangle it left a solid
        // 1 x 1 pixel at the top-left corner of the old pile, an invisible peg the player could stand on or get stuck in. Its box is empty and inverted, so no query ever overlaps it.
        if (sp->frames <= 0) { sbb[s].l = 30000; sbb[s].t = 30000; sbb[s].r = -30000; sbb[s].b = -30000; continue; }
        int l = sp->ml - sp->ox, r = sp->mr + 1 - sp->ox, t = sp->mt - sp->oy, b = sp->mb + 1 - sp->oy;
        if (l > r) { int q = l; l = r; r = q; }
        if (t > b) { int q = t; t = b; b = q; }
        if (r <= l) r = l + 1;
        if (b <= t) b = t + 1;
        sbb[s].l = (int16_t)l; sbb[s].t = (int16_t)t; sbb[s].r = (int16_t)r; sbb[s].b = (int16_t)b;
    }
}

// bounding box of instance i if it stood at (x,y); returns 0 when it has no mask
static int bbox_at(const Inst *i, real x, real y, Box *o) {
    int s = i->mask >= 0 ? i->mask : i->sprite;
    if (s < 0 || (uint32_t)s >= G.nspr) return 0;
    const SpriteDef *sp = &G.spr[s];
    if (sp->frames <= 0) return 0;                            // no image = no collision mask (see sbb_build)
    real xs = i->image_xscale, ys = i->image_yscale;
    if (xs == 1 && ys == 1 && i->image_angle == 0) {          // the usual case: the box is the mask rectangle shifted by the rounded position (integer math only)
        if (!sbb) sbb_build();
        const SprBB *bb = &sbb[s];
        int rx = ri(x), ry = ri(y);
        o->l = rx + bb->l; o->r = rx + bb->r; o->t = ry + bb->t; o->b = ry + bb->b;
        return 1;
    }
    real l = (sp->ml - sp->ox) * xs, r = (sp->mr + 1 - sp->ox) * xs, t = (sp->mt - sp->oy) * ys, b = (sp->mb + 1 - sp->oy) * ys;
    if (l > r) { real q = l; l = r; r = q; }
    if (t > b) { real q = t; t = b; b = q; }
    if (i->image_angle != 0) {
        real ang = i->image_angle * 3.14159265358979323846 / 180.0, c = cos(ang), sn = sin(ang);
        real px[4] = { l, r, l, r }, py[4] = { t, t, b, b };
        real minx = 1e30, maxx = -1e30, miny = 1e30, maxy = -1e30;
        for (int k = 0; k < 4; k++) {
            real rx = px[k] * c + py[k] * sn, ry = -px[k] * sn + py[k] * c;
            if (rx < minx) minx = rx; if (rx > maxx) maxx = rx; if (ry < miny) miny = ry; if (ry > maxy) maxy = ry;
        }
        l = minx; r = maxx; t = miny; b = maxy;
    }
    o->l = ri(x + l); o->r = ri(x + r); o->t = ri(y + t); o->b = ri(y + b);
    if (o->r <= o->l) o->r = o->l + 1;
    if (o->b <= o->t) o->b = o->t + 1;
    return 1;
}
int inst_bounds(const Inst *i, int *l, int *t, int *r, int *b) {
    Box q; if (!bbox_at(i, i->x, i->y, &q)) return 0;
    *l = q.l; *t = q.t; *r = q.r; *b = q.b; return 1;
}
static int match(const Inst *j, int spec) {
    if (spec == -3) return 1;
    if (spec >= 100000) return j->id == spec;
    if (spec < 0) return 0;
    return obj_is_a(j->obj, spec);
}
static int overlap(const Box *a, const Box *b) { return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b; }

// first instance of `spec` whose box overlaps rect, excluding `skip`
unsigned dw_q_calls, dw_q_scan, dw_q_match;      // profiler counters: queries, instances looked at, instances of the asked type
#ifdef DW_PROFILE
unsigned dw_qs_calls[4096], dw_qs_match[4096], dw_qs_hit[4096];      // profiling build: per asked type (spec): queries, instances of that type looked at, queries that found something
#endif
static Inst *query_scan(int spec, const Box *q, const Inst *skip) {
    const uint8_t *row = NULL; int byId = 0;
    if (spec >= 100000) byId = 1;
    else if (spec != -3) { if (spec < 0) return NULL; row = obj_desc_row(spec); if (!row) return NULL; }
    if (!sbb) sbb_build();
    int n = W.ninst; Inst **list = W.inst;
    dw_q_calls++; dw_q_scan += (unsigned)n;
#ifdef DW_PROFILE
    if (spec >= 0 && spec < 4096) dw_qs_calls[spec]++;
#endif
    for (int k = 0; k < n; k++) {
        Inst *j = list[k];
        if (j == skip || j->dead) continue;
        if (row) { uint32_t o = (uint32_t)j->obj; if (o >= G.nobj || !((row[o >> 3] >> (o & 7)) & 1)) continue; }
        else if (byId && j->id != spec) continue;
        dw_q_match++;
#ifdef DW_PROFILE
        if (spec >= 0 && spec < 4096) dw_qs_match[spec]++;
#endif
        int s = j->mask >= 0 ? j->mask : j->sprite;
        if ((uint32_t)s >= G.nspr) continue;
        Box b;
        if (j->image_xscale == 1 && j->image_yscale == 1 && j->image_angle == 0) {      // usual case, same arithmetic as bbox_at, with the x test first
            const SprBB *bb = &sbb[s];
            int rx = ri(j->x); b.l = rx + bb->l; b.r = rx + bb->r;
            if (b.l >= q->r || q->l >= b.r) continue;
            int ry = ri(j->y); b.t = ry + bb->t; b.b = ry + bb->b;
            if (b.t >= q->b || q->t >= b.b) continue;
            return j;
        }
        if (!bbox_at(j, j->x, j->y, &b)) continue;
        if (overlap(q, &b)) return j;
    }
    return NULL;
}

// ---------------------------------------------------------------- class index
// A collision query asks for the first instance of one object type (and its children) whose box overlaps a rectangle. The plain scan visits every instance (about 230 per query);
// a busy scene makes 150-400 queries a frame (every gem asks the wall type several times), which was the biggest cost with many gems on screen. A type that is queried often while
// nothing of it changes gets an index: its members in W.inst order with their boxes and, for a type with more than 12 members, a hash grid of 32 px cells. A query then touches the few
// members in the cells under the rectangle and returns the same instance the scan would (lowest W.inst position; place_meeting only needs "any", so it may stop at the first hit).
// An index lives in one of six slots and is valid while its slot's epoch is unchanged; geom_dirty() (dw.h) bumps the epoch of every slot whose class contains the changed instance whenever a member
// can appear, disappear or change box (creation, destruction, deactivation, x/y/sprite/mask/scale/angle writes, movement). A type gets an index when it is queried three times in one frame; a type
// that is rebuilt more than twice in a frame (its members change between the queries) keeps scanning until the next frame.
uint8_t *dw_idx_mask; unsigned dw_idx_slot_epoch[8] = { 1, 1, 1, 1, 1, 1, 1, 1 }; int dw_idx_off = 0, dw_idx_check = 0;
unsigned dw_idx_builds, dw_idx_served, dw_idx_bad;
#define NIDX 6
typedef struct {
    int spec; unsigned epoch, used, buildFrame; int buildsInFrame;
    int n, cap; Inst **mem; Box *box;
    int nb, capstart; int *start; int capent; int *ent;
    int nbig, capbig; int *big;
} ClsIdx;
static ClsIdx cidx[NIDX] = { { -1 }, { -1 }, { -1 }, { -1 }, { -1 }, { -1 } };
static struct QSeen { int frame, n; } *qseen;
static unsigned idx_tick;
#define GROW(p, cap, need, T) do { if ((need) > (cap)) { (cap) = (need) + (need) / 2 + 16; (p) = (T *)realloc((p), (size_t)(cap) * sizeof(T)); } } while (0)
static inline unsigned cellhash(int cx, int cy) { return ((unsigned)cx * 73856093u) ^ ((unsigned)cy * 19349663u); }
static inline int box_hit(const Box *q, const Box *b) { return q->l < b->r && b->l < q->r && q->t < b->b && b->t < q->b; }

static void idx_build(ClsIdx *c, int spec, const uint8_t *row) {
    c->spec = spec;
    int n = 0;
    for (int k = 0; k < W.ninst; k++) {
        Inst *j = W.inst[k];
        if (j->dead) continue;
        uint32_t o = (uint32_t)j->obj; if (o >= G.nobj || !((row[o >> 3] >> (o & 7)) & 1)) continue;
        Box b; if (!bbox_at(j, j->x, j->y, &b)) continue;
        if (n + 1 > c->cap) { int nc = n + n / 2 + 32; c->mem = (Inst **)realloc(c->mem, (size_t)nc * sizeof(Inst *)); c->box = (Box *)realloc(c->box, (size_t)nc * sizeof(Box)); c->cap = nc; }
        c->mem[n] = j; c->box[n] = b; n++;
    }
    c->n = n; c->nb = 0; c->nbig = 0;
    if (n > 12) {
        static int fillc[4096];
        int nb = 64; while (nb < 2 * n && nb < 4096) nb <<= 1;
        GROW(c->start, c->capstart, nb + 1, int);
        memset(c->start, 0, (size_t)(nb + 1) * sizeof(int));
        for (int m = 0; m < n; m++) {
            const Box *b = &c->box[m]; int cx0 = b->l >> 5, cx1 = (b->r - 1) >> 5, cy0 = b->t >> 5, cy1 = (b->b - 1) >> 5;
            if ((long)(cx1 - cx0 + 1) * (cy1 - cy0 + 1) > 16) { GROW(c->big, c->capbig, c->nbig + 1, int); c->big[c->nbig++] = m; continue; }
            for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) c->start[(cellhash(cx, cy) & (unsigned)(nb - 1)) + 1]++;
        }
        for (int b = 0; b < nb; b++) c->start[b + 1] += c->start[b];
        GROW(c->ent, c->capent, c->start[nb] + 1, int);
        memcpy(fillc, c->start, (size_t)nb * sizeof(int));
        for (int m = 0; m < n; m++) {
            const Box *b = &c->box[m]; int cx0 = b->l >> 5, cx1 = (b->r - 1) >> 5, cy0 = b->t >> 5, cy1 = (b->b - 1) >> 5;
            if ((long)(cx1 - cx0 + 1) * (cy1 - cy0 + 1) > 16) continue;
            for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) c->ent[fillc[cellhash(cx, cy) & (unsigned)(nb - 1)]++] = m;
        }
        c->nb = nb;
    }
    c->epoch = dw_idx_slot_epoch[c - cidx];
}
static ClsIdx *idx_get(int spec, const uint8_t *row) {
    ClsIdx *mine = NULL;
    for (int s = 0; s < NIDX; s++) if (cidx[s].spec == spec) { mine = &cidx[s]; break; }
    if (mine && mine->epoch == dw_idx_slot_epoch[mine - cidx]) { mine->used = ++idx_tick; return mine; }
    if (!qseen) qseen = (struct QSeen *)calloc(G.nobj + 1, sizeof(struct QSeen));
    if ((uint32_t)spec >= G.nobj) return NULL;
    struct QSeen *qs = &qseen[spec];
    if (qs->frame != W.frame) { qs->frame = W.frame; qs->n = 0; }
    if (++qs->n < 3) return NULL;
    ClsIdx *c = mine;
    if (c && c->buildFrame == (unsigned)W.frame && c->buildsInFrame >= 2) return NULL;      // its members keep changing between the queries: scan until the next frame
    if (!dw_idx_mask) dw_idx_mask = (uint8_t *)calloc(G.nobj + 1, 1);
    if (!c) {
        c = &cidx[0]; for (int s = 0; s < NIDX; s++) { if (cidx[s].spec < 0) { c = &cidx[s]; break; } if (cidx[s].used < c->used) c = &cidx[s]; }
        int slot = (int)(c - cidx);
        for (uint32_t o = 0; o < G.nobj; o++) dw_idx_mask[o] &= (uint8_t)~(1u << slot);        // the slot's old class (if any) no longer needs to hear about changes
        for (uint32_t o = 0; o < G.nobj; o++) if ((row[o >> 3] >> (o & 7)) & 1) dw_idx_mask[o] |= (uint8_t)(1u << slot);      // from now on changes to these objects' instances invalidate this slot
        c->buildFrame = 0; c->buildsInFrame = 0;
    }
    if (c->buildFrame != (unsigned)W.frame) { c->buildFrame = (unsigned)W.frame; c->buildsInFrame = 0; }
    c->buildsInFrame++;
    idx_build(c, spec, row); c->used = ++idx_tick; dw_idx_builds++;
    return c;
}
// The instances of every index die with the room (their memory is freed) and everything changes at a pause: invalidates all indexes
void dw_idx_reset(void) { for (int s = 0; s < 8; s++) dw_idx_slot_epoch[s]++; }
static Inst *idx_query(const ClsIdx *c, const Box *q, const Inst *skip, int any) {
    int n = c->n;
    if (c->nb) {
        int cx0 = q->l >> 5, cx1 = (q->r - 1) >> 5, cy0 = q->t >> 5, cy1 = (q->b - 1) >> 5;
        if ((long)(cx1 - cx0 + 1) * (cy1 - cy0 + 1) <= 16) {
            int best = n; unsigned mask = (unsigned)c->nb - 1;
            for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) {
                unsigned bk = cellhash(cx, cy) & mask;
                for (int e = c->start[bk]; e < c->start[bk + 1]; e++) {
                    int m = c->ent[e]; if (m >= best) continue;
                    if (box_hit(q, &c->box[m]) && c->mem[m] != skip) { if (any) return c->mem[m]; best = m; }
                }
            }
            for (int e = 0; e < c->nbig; e++) { int m = c->big[e]; if (m >= best) continue; if (box_hit(q, &c->box[m]) && c->mem[m] != skip) { if (any) return c->mem[m]; best = m; } }
            return best < n ? c->mem[best] : NULL;
        }
    }
    for (int m = 0; m < n; m++) if (box_hit(q, &c->box[m]) && c->mem[m] != skip) return c->mem[m];
    return NULL;
}
static Inst *query_x(int spec, const Box *q, const Inst *skip, int any) {
    if (spec >= 0 && W.ninst >= 48 && !dw_idx_off) {
        const uint8_t *row = obj_desc_row(spec);
        ClsIdx *c = row ? idx_get(spec, row) : NULL;
        if (c) {
            dw_q_calls++; dw_idx_served++; dw_q_scan += (unsigned)(c->nb ? 6 : c->n);
#ifdef DW_PROFILE
            if (spec < 4096) dw_qs_calls[spec]++;
#endif
            Inst *r = idx_query(c, q, skip, any);
            if (dw_idx_check) {
                Inst *s = query_scan(spec, q, skip);
                if (any ? ((r != NULL) != (s != NULL)) : (r != s)) { dw_idx_bad++; if (dw_idx_bad < 20) fprintf(stderr, "[idx] MISMATCH type %d box %d,%d,%d,%d any %d: index %p scan %p (members %d)\n", spec, q->l, q->t, q->r, q->b, any, (void *)r, (void *)s, c->n); }
            }
            return r;
        }
    }
    return query_scan(spec, q, skip);
}
static Inst *query_rect(int spec, const Box *q, const Inst *skip) { return query_x(spec, q, skip, 0); }
static Inst *query_any(int spec, const Box *q, const Inst *skip) { return query_x(spec, q, skip, 1); }

static Value id_or_noone(Inst *j) { return v_real(j ? j->id : -4); }

#ifdef DW_PROFILE
long dw_pm_calls[8192], dw_pm_inst[8192];       // profiling build: place_meeting calls (and instances scanned) per calling code entry
extern Frame *vm_frame(void);
#endif
NF(place_meeting) {
    UNUSED;
#ifdef DW_PROFILE
    { Frame *fr_ = vm_frame(); if (fr_ && fr_->code >= 0 && fr_->code < 8192) { dw_pm_calls[fr_->code]++; dw_pm_inst[fr_->code] += W.ninst; } }
#endif
    Inst *s = f->self; if (!s) return v_real(0);
    Box q; if (!bbox_at(s, A(0), A(1), &q)) return v_real(0);
    return v_real(query_any((int)A(2), &q, s) != NULL);
}
NF(instance_place) {
    UNUSED; Inst *s = f->self; if (!s) return v_real(-4);
    Box q; if (!bbox_at(s, A(0), A(1), &q)) return v_real(-4);
    return id_or_noone(query_rect((int)A(2), &q, s));
}
NF(position_meeting) { UNUSED; Box q = { (int)floor(A(0)), (int)floor(A(1)), (int)floor(A(0)) + 1, (int)floor(A(1)) + 1 }; return v_real(query_any((int)A(2), &q, NULL) != NULL); }
NF(instance_position) { UNUSED; Box q = { (int)floor(A(0)), (int)floor(A(1)), (int)floor(A(0)) + 1, (int)floor(A(1)) + 1 }; return id_or_noone(query_rect((int)A(2), &q, NULL)); }
NF(collision_point) {
    UNUSED; Box q = { (int)floor(A(0)), (int)floor(A(1)), (int)floor(A(0)) + 1, (int)floor(A(1)) + 1 };
    return id_or_noone(query_rect((int)A(2), &q, argc > 4 && A(4) >= 0.5 ? f->self : NULL));
}
NF(collision_rectangle) {
    UNUSED; real x1 = A(0), y1 = A(1), x2 = A(2), y2 = A(3);
    if (x2 < x1) { real t = x1; x1 = x2; x2 = t; } if (y2 < y1) { real t = y1; y1 = y2; y2 = t; }
    Box q = { (int)floor(x1), (int)floor(y1), (int)floor(x2) + 1, (int)floor(y2) + 1 };
    return id_or_noone(query_rect((int)A(4), &q, argc > 6 && A(6) >= 0.5 ? f->self : NULL));
}
// segment vs box (Liang-Barsky)
static int seg_box(real x1, real y1, real x2, real y2, const Box *b) {
    real t0 = 0, t1 = 1, dx = x2 - x1, dy = y2 - y1;
    real p[4] = { -dx, dx, -dy, dy }, q[4] = { x1 - b->l, b->r - x1, y1 - b->t, b->b - y1 };
    for (int k = 0; k < 4; k++) {
        if (p[k] == 0) { if (q[k] < 0) return 0; }
        else { real r = q[k] / p[k]; if (p[k] < 0) { if (r > t1) return 0; if (r > t0) t0 = r; } else { if (r < t0) return 0; if (r < t1) t1 = r; } }
    }
    return 1;
}
// first instance (in W.inst order) of `spec` whose box the segment touches. The scan tests every instance; with the class index only the members in the cells around the segment's own bounding box can be
// hit, and the lowest W.inst position among those that pass the very same seg_box test is what the scan would have returned first.
static Inst *line_scan(int spec, real x1, real y1, real x2, real y2, const Inst *skip) {
    for (int k = 0; k < W.ninst; k++) {
        Inst *j = W.inst[k]; Box b;
        if (j == skip || j->dead || !match(j, spec) || !bbox_at(j, j->x, j->y, &b)) continue;
        if (seg_box(x1, y1, x2, y2, &b)) return j;
    }
    return NULL;
}
static Inst *line_x(int spec, real x1, real y1, real x2, real y2, const Inst *skip) {
    if (spec >= 0 && W.ninst >= 48 && !dw_idx_off) {
        const uint8_t *row = obj_desc_row(spec);
        ClsIdx *c = row ? idx_get(spec, row) : NULL;
        if (c) {
            real lo_x = x1 < x2 ? x1 : x2, hi_x = x1 < x2 ? x2 : x1, lo_y = y1 < y2 ? y1 : y2, hi_y = y1 < y2 ? y2 : y1;
            Inst *r = NULL; int n = c->n;
            dw_q_calls++; dw_idx_served++;
            if (!(lo_x > -1e8f && hi_x < 1e8f && lo_y > -1e8f && hi_y < 1e8f)) { dw_q_scan += (unsigned)n; r = line_scan(spec, x1, y1, x2, y2, skip); }      // not a sane segment: the plain scan decides
            else {
                Box q = { (int)floor(lo_x) - 1, (int)floor(lo_y) - 1, (int)floor(hi_x) + 3, (int)floor(hi_y) + 3 };      // a box the segment can touch is within one pixel of the segment's own box (seg_box takes boxes as closed)
                int cx0 = q.l >> 5, cx1 = (q.r - 1) >> 5, cy0 = q.t >> 5, cy1 = (q.b - 1) >> 5, best = n;
                if (c->nb && (long)(cx1 - cx0 + 1) * (cy1 - cy0 + 1) <= 16) {
                    unsigned mask = (unsigned)c->nb - 1;
                    for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) {
                        unsigned bk = cellhash(cx, cy) & mask;
                        for (int e = c->start[bk]; e < c->start[bk + 1]; e++) { int m = c->ent[e]; if (m < best && c->mem[m] != skip && seg_box(x1, y1, x2, y2, &c->box[m])) best = m; }
                    }
                    for (int e = 0; e < c->nbig; e++) { int m = c->big[e]; if (m < best && c->mem[m] != skip && seg_box(x1, y1, x2, y2, &c->box[m])) best = m; }
                    dw_q_scan += 8;
                } else {
                    for (int m = 0; m < n; m++) if (c->mem[m] != skip && seg_box(x1, y1, x2, y2, &c->box[m])) { best = m; break; }
                    dw_q_scan += (unsigned)n;
                }
                r = best < n ? c->mem[best] : NULL;
            }
            if (dw_idx_check) {
                Inst *s = line_scan(spec, x1, y1, x2, y2, skip);
                if (r != s) { dw_idx_bad++; if (dw_idx_bad < 20) fprintf(stderr, "[idx] MISMATCH collision_line type %d (%g,%g)-(%g,%g): index %p scan %p (members %d)\n", spec, (double)x1, (double)y1, (double)x2, (double)y2, (void *)r, (void *)s, n); }
            }
            return r;
        }
    }
    dw_q_calls++; dw_q_scan += (unsigned)W.ninst;
    return line_scan(spec, x1, y1, x2, y2, skip);
}
NF(collision_line) {
    UNUSED; int spec = (int)A(4); const Inst *skip = argc > 6 && A(6) >= 0.5 ? f->self : NULL;
    return id_or_noone(line_x(spec, A(0), A(1), A(2), A(3), skip));
}
NF(collision_circle) {
    UNUSED; real cx = A(0), cy = A(1), r = A(2); int spec = (int)A(3); const Inst *skip = argc > 5 && A(5) >= 0.5 ? f->self : NULL;
    for (int k = 0; k < W.ninst; k++) {
        Inst *j = W.inst[k]; Box b;
        if (j == skip || j->dead || !match(j, spec) || !bbox_at(j, j->x, j->y, &b)) continue;
        real nx = cx < b.l ? b.l : (cx > b.r ? b.r : cx), ny = cy < b.t ? b.t : (cy > b.b ? b.b : cy);
        if ((nx - cx) * (nx - cx) + (ny - cy) * (ny - cy) <= r * r) return v_real(j->id);
    }
    return v_real(-4);
}
NF(move_snap) {
    UNUSED; Inst *s = f->self; if (!s) return v_undef();
    real h = A(0), v = A(1);
    if (h > 0) s->x = floor(s->x / h + 0.5) * h;
    if (v > 0) s->y = floor(s->y / v + 0.5) * v;
    geom_dirty(s);
    return v_undef();
}

// Collision events (type 4): after movement, for every instance and every collision event of its object chain
void collide_events(int n0) {
    for (int k = 0; k < n0 && k < W.ninst; k++) {
        Inst *i = W.inst[k]; if (i->dead) continue;
        int seen[32], ns = 0;
        for (int o = i->obj, guard = 0; o >= 0 && (uint32_t)o < G.nobj && guard < 64; o = G.obj[o].parent, guard++) {
            const ObjDef *od = &G.obj[o];
            for (int e = 0; e < od->nev; e++) {
                if (od->ev[e].type != 4 || od->ev[e].code < 0) continue;
                int target = od->ev[e].sub, dup = 0;
                for (int s = 0; s < ns; s++) if (seen[s] == target) dup = 1;
                if (dup) continue;
                if (ns < 32) seen[ns++] = target;
                Box mine; if (!bbox_at(i, i->x, i->y, &mine)) continue;
                const uint8_t *trow = obj_desc_row(target);
                if (!trow) continue;
                int m0 = 0;
                if (W.ninst >= 48 && !dw_idx_off) {      // the target type's members from the class index: only those can overlap (nothing has changed since the index was built until an event runs)
                    const ClsIdx *c = idx_get(target, trow);
                    if (c) {
                        int ran = 0;
                        for (int ci = 0; ci < c->n; ci++) {
                            Inst *j = c->mem[ci];
                            if (j == i || !box_hit(&mine, &c->box[ci])) continue;
                            int jp = 0; while (jp < W.ninst && W.inst[jp] != j) jp++;
                            m0 = jp;                      // this member is where the plain scan below picks up (it tests it again and runs the event)
                            ran = 1; break;
                        }
                        if (!ran) continue;               // nothing of the target type overlaps: no event
                    }
                }
                for (int m = m0; m < W.ninst && !i->dead; m++) {
                    Inst *j = W.inst[m];
                    if (j == i || j->dead) continue;
                    { uint32_t jo = (uint32_t)j->obj; if (jo >= G.nobj || !((trow[jo >> 3] >> (jo & 7)) & 1)) continue; }
                    Box other; if (!bbox_at(j, j->x, j->y, &other) || !overlap(&mine, &other)) continue;
                    run_event(i, 4, target, j);
                    if (!bbox_at(i, i->x, i->y, &mine)) break;
                }
            }
        }
    }
}

// ---------------------------------------------------------------- native replacements of two hot GML scripts
// scrCheckCollisionWith(target) is the game's move-and-collide helper (gems, bullets, many enemies call it every frame, up to three place_meeting probes each plus a pixel-stepping loop) and
// TimeStopBound() is asked by every gem and enemy step. The natives do exactly what the GML does, in the same order and with the same arithmetic, and leave every instance variable
// the script writes (the ones the script uses as scratch space included) with the same value; when a variable they need is missing or not a number they run the GML itself.
static int ck_vkey(const char *name) { for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), name)) return G.vars[i].name; return -1; }
static int pm_at(Inst *s, real x, real y, int spec) { Box q; if (!bbox_at(s, x, y, &q)) return 0; return query_any(spec, &q, s) != NULL; }
static inline real r_sign(real x) { return x > 0 ? 1 : (x < 0 ? -1 : 0); }
static inline real r_round(real x) {          // the game's round(): x < 0 ? -floor(-x + 0.5) : floor(x + 0.5), without a libm call for ordinary values
    if (x < 0) { real t = -x + 0.5f; return t < 2147483000.0f ? -(real)(int)t : -(real)floor(t); }
    real t = x + 0.5f; return t < 2147483000.0f ? (real)(int)t : (real)floor(t);
}
static inline real r_ceil_abs(real x) {       // ceil(abs(x))
    real a = x < 0 ? -x : x;
    if (a < 2147483000.0f) { int t = (int)a; return (real)t + ((real)t < a ? 1 : 0); }
    return (real)ceil(a);
}
static inline int vm_ge(real a, real b) { return fabs(a - b) < 0.00001f || a > b; }      // the VM's  a >= b  on reals
enum { C_TARGET, C_WAX, C_WAY, C_XCOL, C_YCOL, C_WL, C_MV, C_XMV, C_YMV, C_XX, C_YY, C_XSP, C_YSP, C_N };
static const char *const ckName[C_N] = { "checkTarget", "workaroundx", "workaroundy", "xcollision", "ycollision", "whileLimit", "moveAmount", "xmoveAmount", "ymoveAmount", "xx", "yy", "xsp", "ysp" };
static int ckKey[C_N], ckState = 0, ckCode = -1;       // ckState: 0 not looked up, 1 usable, -1 some variable name is not in the pack
static unsigned ck_hit, ck_miss;
static Value nf_scrCheckCollisionWith(Frame *f, int argc, Value *a) {
    Inst *s = f->self;
    if (!ckState) {
        ckState = 1; for (int k = 0; k < C_N; k++) if ((ckKey[k] = ck_vkey(ckName[k])) < 0) ckState = -1;
        ckCode = find_code("gml_Script_scrCheckCollisionWith");
    }
    Value *px = NULL, *py = NULL, *pxs = NULL, *pys = NULL; int ok = ckState > 0 && s && argc >= 1;      // the script reads these four; if one is unset or not a number the GML runs (and reports it)
    if (ok) {
        px = vm_find(&s->vars, ckKey[C_XX]); py = vm_find(&s->vars, ckKey[C_YY]); pxs = vm_find(&s->vars, ckKey[C_XSP]); pys = vm_find(&s->vars, ckKey[C_YSP]);
        if (!px || !py || !pxs || !pys || px->t != T_REAL || py->t != T_REAL || pxs->t != T_REAL || pys->t != T_REAL) ok = 0;
    }
    if (!ok) { ck_miss++; return ckCode >= 0 ? vm_run(ckCode, f->self, f->other, argc, a) : v_undef(); }
    ck_hit++;
    const int target = (int)v_num(a[0]);
    real xx = px->u.r, yy = py->u.r, xsp = pxs->u.r, ysp = pys->u.r;
    real wl = 0, mv = 0, xmv = 0, ymv = 0; int wroteWl = 0, wroteMv = 0, wroteXmv = 0;
    real sxs = r_sign(xsp), sys = r_sign(ysp);
    real wx = r_round(xx) + (r_ceil_abs(xsp) * sxs);
    real wy = r_round(yy) + (r_ceil_abs(ysp) * sys);
    real xcol = 0, ycol = 0;
    if (pm_at(s, wx, yy, target)) {
        xx = r_round(xx);
        wl = xsp; mv = 0; wroteWl = wroteMv = 1;
        for (;;) {
            if (pm_at(s, xx + mv + sxs, yy, target)) break;
            mv += sxs;
            if (vm_ge(fabs(mv), fabs(wl))) { mv = 0; break; }
        }
        xx += mv;
        xcol = sxs;
    }
    if (pm_at(s, xx, wy, target)) {
        yy = r_round(yy);
        wl = ysp; mv = 0; wroteWl = wroteMv = 1;
        for (;;) {
            if (pm_at(s, xx, yy + mv + sys, target)) break;
            mv += sys;
            if (vm_ge(fabs(mv), fabs(wl))) { mv = 0; break; }
        }
        yy += mv;
        ycol = sys;
    }
    if (xcol == 0 && ycol == 0) {
        if (pm_at(s, wx, wy, target)) {
            yy = r_round(yy); xx = r_round(xx);
            wl = ysp; xmv = 0; ymv = 0; wroteWl = wroteXmv = 1;
            for (;;) {
                if (pm_at(s, xx + xmv + sxs, yy + ymv, target)) break;
                xmv += sxs;
                if (pm_at(s, xx + xmv, yy + ymv + sys, target)) break;
                ymv += sys;
                if (vm_ge(fabs(ymv), fabs(wl))) { xmv = 0; ymv = 0; break; }
            }
            yy += ymv; xx += xmv;
            ycol = sys; xcol = sxs;
        }
    }
    // every variable is created where the script first assigns it (GML creates `whileLimit`, `moveAmount`, ... only when their block runs), so each store goes through vm_slot
#define STORE(k, val) do { Value *q_ = vm_slot(&s->vars, ckKey[k]); v_free(*q_); *q_ = (val); } while (0)
    STORE(C_TARGET, v_copy(a[0])); STORE(C_WAX, v_real(wx)); STORE(C_WAY, v_real(wy)); STORE(C_XCOL, v_real(xcol)); STORE(C_YCOL, v_real(ycol));
    if (wroteWl) STORE(C_WL, v_real(wl));
    if (wroteMv) STORE(C_MV, v_real(mv));
    if (wroteXmv) { STORE(C_XMV, v_real(xmv)); STORE(C_YMV, v_real(ymv)); }
    if (px != NULL) { STORE(C_XX, v_real(xx)); STORE(C_YY, v_real(yy)); }
#undef STORE
    return v_undef();
}
// TimeStopBound(): return !(global.pTimeStop && !checkTimeStopArea());
static Value tsb_value(Inst *self, Inst *other, int argc, Value *a) {
    static int K = -2, codeSelf = -2, codeArea = -2;
    if (K == -2) { K = ck_vkey("pTimeStop"); codeSelf = find_code("gml_Script_TimeStopBound"); codeArea = find_code("gml_Script_checkTimeStopArea"); }
    Value *g = K >= 0 ? vm_find(&W.globals, K) : NULL;
    if (g && g->t == T_REAL) {
        if (!v_truthy(*g)) return v_real(1);
        if (codeArea >= 0) { Value r = vm_run(codeArea, self, other, 0, NULL); int t = v_truthy(r); v_free(r); return v_real(t ? 1 : 0); }
    }
    return codeSelf >= 0 ? vm_run(codeSelf, self, other, argc, a) : v_real(1);
}
static Value nf_TimeStopBound(Frame *f, int argc, Value *a) { return tsb_value(f->self, f->other, argc, a); }
static int tsb_truthy(Inst *self) { Value r = tsb_value(self, NULL, 0, NULL); int t = v_truthy(r); v_free(r); return t; }
// ---------------------------------------------------------------- native objCurrency Step_0 (the gems)
// Every gem runs this event on every step: about 200 VM operations in flight (two scrCheckCollisionWith calls, place_meeting / position_meeting probes, point_direction, ...), by far the largest
// event in a gem-heavy room. dw_gem_step does exactly what the bytecode does, instruction for instruction (same order of reads, writes, random numbers and script calls; the comparisons are the
// VM's own epsilon comparisons), and declines BEFORE changing anything when the instance is not in the usual shape (first step: allSet is 0 and the sound is picked with choose(); a variable missing or
// not a number). Declining runs the GML as before. DW_NOFAST=1 turns it off (A/B checks).
enum { GM_ALLSET, GM_ATT, GM_STUCK, GM_IMGSP, GM_SUCK, GM_XSP, GM_YSP, GM_UMAX, GM_UGRAV, GM_XCOL, GM_YCOL, GM_XX, GM_YY, GM_ATR, GM_GDIR, GM_GSP, GM_RSP, GM_BSND, GM_MYSND, GM_DISS, GM_DFLASH, GM_OBT, GM_STEPRATE, GM_PLDIR, GM_DIRDIF, GM_I, GM_N };
static const char *const gmName[GM_N] = { "allSet", "attracted", "stuckKamo", "imgSp", "suckable", "xsp", "ysp", "umaxgrav", "ugrav", "xcollision", "ycollision", "xx", "yy", "atr", "gemdir", "gemsp", "rotsp",
                                          "bounceSnd", "mySound", "dissapearing", "dflash", "obtainable", "stepRate", "pldir", "dirdif", "i" };
static int gmKey[GM_N], gmPlx = -1, gmPly = -1, gmWall = -1, gmThin = -1, gmWater = -1, gmSoundCode = -1, gmState = 0;
unsigned dw_gem_hit, dw_gem_miss;
#ifdef DW_PROFILE
unsigned dw_gem_cov[10];       // branch coverage of the native step (harness only): 0 stuck probe hit, 1 destroyed as stuck, 2 time-stopped, 3 thin-wall bounce, 4 floor bounce (after the x probe), 5 became attracted, 6 attracted step, 7 in water, 8 sound played, 9 wall bounce on x
#define COV(n) (dw_gem_cov[n]++)
#else
#define COV(n) ((void)0)
#endif
int dw_gem_init(void) {
    gmState = -1;
    for (int k = 0; k < GM_N; k++) if ((gmKey[k] = ck_vkey(gmName[k])) < 0) return 0;
    gmPlx = ck_vkey("plx"); gmPly = ck_vkey("ply");
    gmWall = find_obj("parentWall"); gmThin = find_obj("parentThinwall"); gmWater = find_obj("parentWater"); gmSoundCode = find_code("gml_Script_soundPlay");
    if (gmPlx < 0 || gmPly < 0 || gmSoundCode < 0 || gmWall != 57 || gmThin != 87 || gmWater != 88) return 0;      // the bytecode names these objects by number: only trust the layout it was written for
    gmState = 1; return 1;
}
#define C_EQ(a, b) (fabs((a) - (b)) < 0.00001f)
#define C_LT(a, b) (!C_EQ(a, b) && (a) < (b))
#define C_LE(a, b) (C_EQ(a, b) || (a) < (b))
#define C_GT(a, b) (!C_EQ(a, b) && (a) > (b))
static real gmDummy;
static inline real *GR(Inst *s, int k) { Value *v = vm_find(&s->vars, gmKey[k]); return (v && v->t == T_REAL) ? &v->u.r : NULL; }
static inline real *GRS(Inst *s, int k) { real *p = GR(s, k); if (p) return p; gmDummy = 0; return &gmDummy; }      // after the checks at the top every one of these exists; never crash if one does not
static inline void GSET(Inst *s, int k, real val) { Value *q = vm_slot(&s->vars, gmKey[k]); if (q->t == T_REAL) q->u.r = val; else { v_free(*q); *q = v_real(val); } }
static inline void GSETK(Inst *s, int key, real val) { Value *q = vm_slot(&s->vars, key); if (q->t == T_REAL) q->u.r = val; else { v_free(*q); *q = v_real(val); } }
static void gem_check(Inst *s, int target) {            // scrCheckCollisionWith(target)
    Frame fr; memset(&fr, 0, sizeof fr); fr.self = s; Value a0 = v_real((real)target);
    Value r = nf_scrCheckCollisionWith(&fr, 1, &a0); v_free(r);
}
static void gem_bounce(Inst *s) {                       // if (ysp <= 0) ysp *= 0; else ysp = irandom_range(-0.5, -1.2); xsp *= 0.7; if (yy > __view_get(YView, 0)) mySound = soundPlay(bounceSnd, 30, 0, 1);
    real *ysp = GRS(s, GM_YSP);
    if (C_LE(*ysp, 0)) *ysp = *ysp * 0; else *ysp = dw_irandom_range(-0.5, -1.2);
    { real *xsp = GRS(s, GM_XSP); *xsp = *xsp * 0.7; }
    if (C_GT(*GRS(s, GM_YY), draw_cam_get(0, 1))) {
        Value args[4]; args[0] = v_real(*GRS(s, GM_BSND)); args[1] = v_real(30); args[2] = v_real(0); args[3] = v_real(1);
        COV(8);
        Value r = vm_run(gmSoundCode, s, NULL, 4, args);
        Value *q = vm_slot(&s->vars, gmKey[GM_MYSND]); v_free(*q); *q = r;
    }
}
int dw_gem_step(Inst *s) {
    if (gmState <= 0) return 0;
    {
        real *allSet = GR(s, GM_ALLSET), *att = GR(s, GM_ATT);
        static const unsigned char need[] = { GM_STUCK, GM_IMGSP, GM_SUCK, GM_XSP, GM_YSP, GM_UMAX, GM_UGRAV, GM_XX, GM_YY, GM_ATR, GM_GDIR, GM_GSP, GM_RSP, GM_BSND, GM_DISS };
        int ok = allSet && att && *allSet >= 0.5f;
        for (unsigned k = 0; ok && k < sizeof need; k++) if (!GR(s, need[k])) ok = 0;
        if (ok) { real t0; if (!vm_global_real(gmPlx, &t0) || !vm_global_real(gmPly, &t0) || !vm_find(&s->vars, gmKey[GM_OBT])) ok = 0; }
        if (ok && *GRS(s, GM_DISS) >= 0.5f && !GR(s, GM_DFLASH)) ok = 0;
        if (!ok) { dw_gem_miss++; return 0; }
        dw_gem_hit++;
        if (*att < 0.5f) {                                                   // if (!attracted) { stuck inside a wall for three steps: destroy }
            if (pm_at(s, s->x, s->y, gmWall)) {
                real k = *GRS(s, GM_STUCK) + 1; GSET(s, GM_STUCK, k); COV(0);
                if (C_GT(k, 2)) { COV(1); inst_destroy(s); }
            } else GSET(s, GM_STUCK, 0);
        }
    }
    if (*GRS(s, GM_ATT) < 0.5f) {                                            // if (!attracted) { ... } else if (attracted) { ... }
        if (tsb_truthy(s)) {
            { real is = *GRS(s, GM_IMGSP); if (!C_EQ(s->image_speed, is)) s->image_speed = is; }
            if (*GRS(s, GM_ATT) < 0.5f || *GRS(s, GM_SUCK) < 0.5f) {         // !attracted || !suckable
                { real *ysp = GRS(s, GM_YSP), um = *GRS(s, GM_UMAX); if (C_LT(*ysp, um)) *ysp = *ysp + *GRS(s, GM_UGRAV); else *ysp = um; }
                gem_check(s, 87);
                if (!C_EQ(*GRS(s, GM_YCOL), 0)) {
                    if (C_EQ(*GRS(s, GM_YCOL), 1)) {
                        if (!pm_at(s, *GRS(s, GM_XX), *GRS(s, GM_YY), gmThin)) { COV(3); gem_bounce(s); }
                    }
                }
                gem_check(s, 57);
                if (!C_EQ(*GRS(s, GM_XCOL), 0)) { COV(9); real *xsp = GRS(s, GM_XSP); *xsp = *xsp * -1; *xsp = *xsp * 0.7; }
                if (!C_EQ(*GRS(s, GM_YCOL), 0)) { COV(4); gem_bounce(s); }
                { real *xsp = GRS(s, GM_XSP); if (C_LT(fabs(*xsp), 0.05)) { real sg = *xsp > 0 ? 1 : (*xsp < 0 ? -1 : 0); *xsp = sg * 0.05; } }
                GSET(s, GM_GDIR, dw_point_direction(0, 0, *GRS(s, GM_XSP), *GRS(s, GM_YSP)));
                {
                    real xx = *GRS(s, GM_XX), yy = *GRS(s, GM_YY), atr = *GRS(s, GM_ATR);
                    real plx = 0, ply = 0; vm_global_real(gmPlx, &plx); vm_global_real(gmPly, &ply);
                    if (C_GT(xx, plx - atr) && C_LT(xx, plx + atr) && C_GT(yy, ply - atr) && C_LT(yy, ply + atr)) {
                        if (*GRS(s, GM_SUCK) >= 0.5f) {
                            GSET(s, GM_ATT, 1); COV(5);
                            GSET(s, GM_GDIR, dw_point_direction(xx, yy, plx, ply));
                            GSET(s, GM_GSP, 4); GSET(s, GM_RSP, 32);
                        }
                    }
                }
                {
                    Box q = { (int)floor(s->x), (int)floor(s->y), (int)floor(s->x) + 1, (int)floor(s->y) + 1 };
                    if (query_any(gmWater, &q, NULL) != NULL) { COV(7); real *xsp = GRS(s, GM_XSP), *ysp = GRS(s, GM_YSP); *xsp = *xsp * 0.99; *ysp = *ysp * 0.99; }
                }
                { real *xx = GRS(s, GM_XX); *xx = *xx + *GRS(s, GM_XSP); }
                { real *yy = GRS(s, GM_YY); *yy = *yy + *GRS(s, GM_YSP); }
            }
        } else {                                                             // frozen by a time-stop field
            COV(2); s->image_speed = 0;
            for (int k = 0; k <= 3; k++) if (s->alarm[k] > 0) s->alarm[k] += 1;
            GSET(s, GM_I, 4);
            { Value *ob = vm_find(&s->vars, gmKey[GM_OBT]); if (!ob || !v_truthy(*ob)) GSET(s, GM_OBT, 1); }
        }
    } else if (*GRS(s, GM_ATT) >= 0.5f) {                                    // flying to the player
        GSET(s, GM_STEPRATE, 1); COV(6);
        {
            real plx = 0, ply = 0; vm_global_real(gmPlx, &plx); vm_global_real(gmPly, &ply);
            real pldir = dw_point_direction(*GRS(s, GM_XX), *GRS(s, GM_YY), plx, ply);
            GSET(s, GM_PLDIR, pldir);
            real dd = *GRS(s, GM_GDIR) - pldir;
            GSET(s, GM_DIRDIF, dd);
            if (C_GT(dd, 180)) { dd = dd - 360; GSET(s, GM_DIRDIF, dd); }
            else if (C_LT(dd, -180)) { dd = dd + 360; GSET(s, GM_DIRDIF, dd); }
            real rs = *GRS(s, GM_RSP);
            if (C_GT(dd, rs)) { real *g = GRS(s, GM_GDIR); *g = *g - rs; }
            else if (C_LT(dd, -rs)) { real *g = GRS(s, GM_GDIR); *g = *g + rs; }
            else GSET(s, GM_GDIR, pldir);
        }
        { real *rs = GRS(s, GM_RSP); *rs = *rs + 0.6; if (C_GT(*rs, 32)) *rs = 32; }
        { real *gs = GRS(s, GM_GSP); *gs = *gs + 0.125; if (C_GT(*gs, 9)) *gs = 9; }
        {
            real gs = *GRS(s, GM_GSP), gd = *GRS(s, GM_GDIR);
            GSET(s, GM_XSP, dw_lengthdir_x(gs, gd)); GSET(s, GM_YSP, dw_lengthdir_y(gs, gd));
        }
        { real *xx = GRS(s, GM_XX); *xx = *xx + *GRS(s, GM_XSP); }
        { real *yy = GRS(s, GM_YY); *yy = *yy + *GRS(s, GM_YSP); }
    }
    if (*GRS(s, GM_DISS) >= 0.5f) { real *df = GR(s, GM_DFLASH); if (df) *df = *df * -1; }
    {
        real nx = r_round(*GRS(s, GM_XX)); if (s->x != nx) geom_dirty(s); s->x = nx;
        real ny = r_round(*GRS(s, GM_YY)); if (s->y != ny) geom_dirty(s); s->y = ny;
    }
    return 1;
}

// ---------------------------------------------------------------- native TorchFire Step_0 / Draw_0 (stage 2 and below: a handful of torches in view)
// A torch keeps 9 flame particles in `fPart` (an array of 9 rows of 6 numbers). Its Draw event loops over them twice (round / array reads / draw_sprite per particle) and its Step event once, every
// pass for every torch: on the real PSP that was ~31 ms of a ~106 ms pass in the torch-lit levels (real log, profiler v2). Both are replicated here statement for statement (same random numbers in
// the same order, same scratch variables left behind). They decline, before writing anything, unless fPart is the usual unshared 9 x 6 array of numbers, and the Step event also declines when the torch
// is about to burn out (the objHp <= 0 branch: sounds, effects, gem spawn) - the VM runs that one.
enum { TF_AMT, TF_PART, TF_ACTIVE, TF_HP, TF_I, TF_FPX, TF_FPY, TF_FPL, TF_SPR, TF_SPRX, TF_SPRY, TF_POS, TF_N };
static const char *const tfName[TF_N] = { "fPartAmt", "fPart", "active", "objHp", "i", "fpx", "fpy", "fpl", "spRand", "spRandx", "spRandy", "posRand" };
static int tfKey[TF_N], tfState = 0, tfSprRed = -1, tfSprSmoke = -1, tfSprWhite = -1;
static NativeFn tfInView, tfOutOfView, tfSetColor;
unsigned dw_tf_hit[2], dw_tf_miss[2];
int dw_torch_init(void) {
    tfState = -1;
    for (int k = 0; k < TF_N; k++) if ((tfKey[k] = ck_vkey(tfName[k])) < 0) return 0;
    tfSprRed = find_sprite("sprFxFireRed"); tfSprSmoke = find_sprite("sprFxSmallSmoke"); tfSprWhite = find_sprite("sprFxFireWhite");
    tfInView = native_lookup("scrInView_native"); tfOutOfView = native_lookup("scrOutofview_native"); tfSetColor = native_lookup("draw_set_color");
    if (!tfInView) tfInView = draw_native_lookup("scrInView_native");
    if (!tfOutOfView) tfOutOfView = draw_native_lookup("scrOutofview_native");
    if (tfSprRed != 711 || tfSprSmoke != 83 || tfSprWhite != 712 || !tfInView || !tfOutOfView || !tfSetColor) return 0;      // the bytecode names these sprites by number
    tfState = 1; return 1;
}
// the 9 x 6 particle array, or NULL; *n = the last index (fPartAmt)
static Value *tf_rows(Inst *s, int *n, Value **partOut) {
    Value *pa = vm_find(&s->vars, tfKey[TF_AMT]), *fp = vm_find(&s->vars, tfKey[TF_PART]);
    if (!pa || pa->t != T_REAL || !fp || fp->t != T_ARR) return NULL;
    int amt = (int)pa->u.r; if ((real)amt != pa->u.r || amt < 0 || amt > 15) return NULL;
    DwArr *a = fp->u.a; if (a->rc != 1 || a->len <= amt) return NULL;
    for (int r = 0; r <= amt; r++) {
        const Value *row = &a->v[r];
        if (row->t != T_ARR || row->u.a->rc != 1 || row->u.a->len < 6) return NULL;
        for (int k = 0; k < 6; k++) if (row->u.a->v[k].t != T_REAL) return NULL;
    }
    *n = amt; *partOut = fp; return a->v;
}
int dw_torch_step(Inst *s) {
    if (tfState <= 0) return 0;
    int n; Value *fp; Value *rows = tf_rows(s, &n, &fp);
    Value *ac = vm_find(&s->vars, tfKey[TF_ACTIVE]), *hp = vm_find(&s->vars, tfKey[TF_HP]);
    if (!rows || !ac || ac->t != T_REAL || !hp || hp->t != T_REAL || (C_LE(hp->u.r, 0) && ac->u.r >= 0.5f)) { dw_tf_miss[0]++; return 0; }
    dw_tf_hit[0]++;
    if (!tsb_truthy(s)) return 1;                                            // time stopped: the whole body is skipped
    Frame fr; memset(&fr, 0, sizeof fr); fr.self = s;
    Value z[3] = { v_real(0), v_real(0), v_real(0) };
    { Value r = tfInView(&fr, 3, z); int in = v_truthy(r); v_free(r);
      if (in) {
          rows = tf_rows(s, &n, &fp); if (!rows) return 1;                    // (cannot change: nothing ran in between)
          ac = vm_find(&s->vars, tfKey[TF_ACTIVE]); int act = ac && ac->t == T_REAL && ac->u.r >= 0.5f;
          for (int i = 0; i <= n; i++) {
              Value *p = rows[i].u.a->v;
              if (C_LT(p[2].u.r, 8)) { p[2].u.r = p[2].u.r + p[5].u.r; p[0].u.r = p[0].u.r + p[3].u.r; p[1].u.r = p[1].u.r + p[4].u.r; }
              else if (act) {
                  p[2].u.r = 0;
                  real spRand = dw_random_range(0.2, 0.5);
                  real dv = dw_random_range(2.5, 5);
                  real spRandx = (dv != 0 ? spRand / dv : 0) * (dw_rnd_index(2) == 0 ? -1 : 1);
                  real spRandy = spRand - fabs(spRandx);
                  real posRand = dw_random_range(-2, 2);
                  p[0].u.r = s->x + posRand; p[1].u.r = s->y + posRand; p[3].u.r = spRandx; p[4].u.r = -spRandy;
                  p[5].u.r = dw_random_range(0.2, 0.4);
                  GSETK(s, tfKey[TF_SPR], spRand); GSETK(s, tfKey[TF_SPRX], spRandx); GSETK(s, tfKey[TF_SPRY], spRandy); GSETK(s, tfKey[TF_POS], posRand);
              }
          }
          GSETK(s, tfKey[TF_I], (real)(n + 1));
      } }
    { Value r = tfOutOfView(&fr, 0, NULL); v_free(r); }
    return 1;
}
int dw_torch_draw(Inst *s) {
    if (tfState <= 0) return 0;
    int n; Value *fp; Value *rows = tf_rows(s, &n, &fp);
    Value *ac = vm_find(&s->vars, tfKey[TF_ACTIVE]);
    if (!rows || !ac || ac->t != T_REAL) { dw_tf_miss[1]++; return 0; }
    dw_tf_hit[1]++;
    { Frame fr; memset(&fr, 0, sizeof fr); fr.self = s; Value c = v_real(255); Value r = tfSetColor(&fr, 1, &c); v_free(r); }      // draw_set_color(c_red)
    int act = ac->u.r >= 0.5f;
    if (!dw_dry) {
        for (int i = 0; i <= n; i++) {
            const Value *p = rows[i].u.a->v; real fpl = p[2].u.r;
            if (C_LT(fpl, 8)) dw_draw_sprite(act ? tfSprRed : tfSprSmoke, fpl, r_round(p[0].u.r), r_round(p[1].u.r));
        }
        if (act) for (int i = 0; i <= n; i++) {
            const Value *p = rows[i].u.a->v; real fpl = p[2].u.r;
            if (C_LT(fpl, 8)) dw_draw_sprite(tfSprWhite, fpl, r_round(p[0].u.r), r_round(p[1].u.r));
        }
    }
    { const Value *p = rows[n].u.a->v;                                       // what the loops leave in the scratch variables: the values of the last particle
      GSETK(s, tfKey[TF_FPX], r_round(p[0].u.r)); GSETK(s, tfKey[TF_FPY], r_round(p[1].u.r)); GSETK(s, tfKey[TF_FPL], p[2].u.r); GSETK(s, tfKey[TF_I], (real)(n + 1)); }
    return 1;
}
// ---------------------------------------------------------------- native Chain Step_0 / Draw_0 and spikeTrap Step_0 (common path)
// Chain: `if (!allSet) {...first step...} if (!place_meeting(x, y + 16, parentWall)) image_index = 1;` and `draw_self(); for (i = 16; i < chainLength; i += 16) draw_sprite(sprite_index, 0, x, y - i);`
// spikeTrap Step_0 does a lot, but a trap that is idle (no time stop, set up, spikes in, not triggered, nobody standing on it) only asks place_meeting(x, y - 2, objPlayer_n) and ends with wallHp = 100;
// everything else (first step, spikes moving, the player on the trap, time stop) is left to the GML. Same arithmetic, same scratch variables; they decline before writing anything.
enum { MS_ALLSET, MS_CHAINLEN, MS_I, MS_SPIKEOUT, MS_ACTIVATED, MS_WALLHP, MS_N };
static const char *const msName[MS_N] = { "allSet", "chainLength", "i", "spikeOut", "activated", "wallHp" };
static int msKey[MS_N], msPTimeStop = -1, msHardSpike = -1, msPlayer = -1, msState = 0;
unsigned dw_ms_hit[3], dw_ms_miss[3];
int dw_misc_init(void) {
    msState = -1;
    for (int k = 0; k < MS_N; k++) if ((msKey[k] = ck_vkey(msName[k])) < 0) return 0;
    msPTimeStop = ck_vkey("pTimeStop"); msHardSpike = ck_vkey("hardSpikeActivate"); msPlayer = find_obj("objPlayer_n");
    if (msPTimeStop < 0 || msHardSpike < 0 || gmWall != 57 || msPlayer != 35) return 0;      // (gmWall is looked up by dw_gem_init, which runs first)
    msState = 1; return 1;
}
int dw_chain_step(Inst *s) {
    if (msState <= 0) return 0;
    Value *al = vm_find(&s->vars, msKey[MS_ALLSET]);
    if (!al || al->t != T_REAL || al->u.r < 0.5f) { dw_ms_miss[0]++; return 0; }
    dw_ms_hit[0]++;
    if (!pm_at(s, s->x, s->y + 16, gmWall)) s->image_index = 1;
    return 1;
}
int dw_chain_draw(Inst *s) {
    if (msState <= 0) return 0;
    Value *cl = vm_find(&s->vars, msKey[MS_CHAINLEN]);
    if (!cl || cl->t != T_REAL || cl->u.r > 4096) { dw_ms_miss[1]++; return 0; }
    dw_ms_hit[1]++;
    real len = cl->u.r, i = 16;
    if (!dw_dry) dw_draw_self(s);
    while (C_LT(i, len)) { if (!dw_dry) dw_draw_sprite(s->sprite, 0, s->x, s->y - i); i = i + 16; }
    GSETK(s, msKey[MS_I], i);
    return 1;
}
int dw_spike_step(Inst *s) {
    if (msState <= 0) return 0;
    real ts, hs;
    Value *al = vm_find(&s->vars, msKey[MS_ALLSET]), *so = vm_find(&s->vars, msKey[MS_SPIKEOUT]), *ac = vm_find(&s->vars, msKey[MS_ACTIVATED]);
    if (!vm_global_real(msPTimeStop, &ts) || !vm_global_real(msHardSpike, &hs) || ts >= 0.5f || hs >= 0.5f ||
        !al || al->t != T_REAL || al->u.r < 0.5f || !so || so->t != T_REAL || so->u.r >= 0.5f || !ac || ac->t != T_REAL || ac->u.r >= 0.5f ||
        pm_at(s, s->x, s->y - 2, msPlayer)) { dw_ms_miss[2]++; return 0; }
    dw_ms_hit[2]++;
    GSETK(s, msKey[MS_WALLHP], 100);
    return 1;
}
unsigned dw_ck_hit(void) { return ck_hit; }
unsigned dw_ck_miss(void) { return ck_miss; }

typedef struct { const char *name; NativeFn fn; } CTab;
static const CTab ctab[] = {
    {"place_meeting", nf_place_meeting}, {"instance_place", nf_instance_place}, {"position_meeting", nf_position_meeting},
    {"instance_position", nf_instance_position}, {"collision_point", nf_collision_point}, {"collision_rectangle", nf_collision_rectangle},
    {"collision_line", nf_collision_line}, {"collision_circle", nf_collision_circle}, {"move_snap", nf_move_snap},
    {"scrCheckCollisionWith_native", nf_scrCheckCollisionWith}, {"TimeStopBound_native", nf_TimeStopBound}, {NULL, NULL}
};
NativeFn collide_native_lookup(const char *name) {
    for (int i = 0; ctab[i].name; i++) if (!strcmp(ctab[i].name, name)) return ctab[i].fn;
    return NULL;
}
