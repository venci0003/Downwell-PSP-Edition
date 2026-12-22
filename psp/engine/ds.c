// ds.c - GameMaker data structures: ds_list and ds_map (the only kinds the game uses, and only in its Steam leaderboard / Workshop callbacks).
// Handles are small integers like GameMaker's. Values are stored as owned copies (strings/arrays are reference counted). Maps are small, so they are
// unsorted arrays with linear lookup; ds_map_find_first/next/last/previous walk the keys in GameMaker's order (numbers ascending, then strings A-Z).
#include "dw.h"

#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define UNUSED (void)f; (void)argc; (void)a
#define A(i) ((i) < argc ? v_num(a[i]) : 0.0)

typedef struct { int used; int n, cap; Value *v; } DsList;
typedef struct { int used; int n, cap; Value *k, *v; } DsMap;
static DsList *lists; static int nlists;
static DsMap *maps; static int nmaps;

static int new_handle(void **tab, int *n, size_t esz) {
    char *t = (char *)*tab;
    for (int i = 0; i < *n; i++) if (!*(int *)(t + i * esz)) return i;      // `used` is the first field of every record: reuse a freed slot
    *tab = realloc(*tab, (size_t)(*n + 1) * esz); t = (char *)*tab;
    memset(t + (size_t)*n * esz, 0, esz);
    return (*n)++;
}
static DsList *get_list(Value v, const char *fn) {
    int id = (int)v_num(v);
    if (v.t != T_REAL || id < 0 || id >= nlists || !lists[id].used) { vm_error("%s: list %d does not exist", fn, id); return NULL; }
    return &lists[id];
}
static DsMap *get_map(Value v, const char *fn) {
    int id = (int)v_num(v);
    if (v.t != T_REAL || id < 0 || id >= nmaps || !maps[id].used) { vm_error("%s: map %d does not exist", fn, id); return NULL; }
    return &maps[id];
}

// ------------------------------------------------------------------ lists
NF(ds_list_create) { UNUSED; int id = new_handle((void **)&lists, &nlists, sizeof(DsList)); lists[id].used = 1; return v_real(id); }
static void list_clear(DsList *l) { for (int i = 0; i < l->n; i++) v_free(l->v[i]); l->n = 0; }
NF(ds_list_destroy) {
    UNUSED; if (argc < 1) return v_undef();
    DsList *l = get_list(a[0], "ds_list_destroy"); if (!l) return v_undef();
    list_clear(l); free(l->v); memset(l, 0, sizeof *l);
    return v_undef();
}
NF(ds_list_clear) { UNUSED; DsList *l = argc ? get_list(a[0], "ds_list_clear") : NULL; if (l) list_clear(l); return v_undef(); }
NF(ds_list_size) { UNUSED; DsList *l = argc ? get_list(a[0], "ds_list_size") : NULL; return v_real(l ? l->n : 0); }
NF(ds_list_empty) { UNUSED; DsList *l = argc ? get_list(a[0], "ds_list_empty") : NULL; return v_real(l ? l->n == 0 : 1); }
NF(ds_list_exists) { UNUSED; int id = (int)A(0); return v_real(id >= 0 && id < nlists && lists[id].used); }
static void list_insert(DsList *l, int pos, Value v) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 8; l->v = (Value *)realloc(l->v, l->cap * sizeof(Value)); }
    if (pos < 0) { pos = 0; }
    if (pos > l->n) { pos = l->n; }
    memmove(l->v + pos + 1, l->v + pos, (l->n - pos) * sizeof(Value));
    l->v[pos] = v_copy(v); l->n++;
}
NF(ds_list_add) {                                   // ds_list_add(list, value, ...): appends every value
    UNUSED; DsList *l = argc ? get_list(a[0], "ds_list_add") : NULL; if (!l) return v_undef();
    for (int k = 1; k < argc; k++) list_insert(l, l->n, a[k]);
    return v_undef();
}
NF(ds_list_insert) { UNUSED; DsList *l = argc > 2 ? get_list(a[0], "ds_list_insert") : NULL; if (l) list_insert(l, (int)A(1), a[2]); return v_undef(); }
NF(ds_list_replace) {                               // also ds_list_set
    UNUSED; DsList *l = argc > 2 ? get_list(a[0], "ds_list_replace") : NULL; if (!l) return v_undef();
    int p = (int)A(1); if (p < 0 || p >= l->n) { vm_error("ds_list_replace: position %d out of range (size %d)", p, l->n); return v_undef(); }
    Value old = l->v[p]; l->v[p] = v_copy(a[2]); v_free(old);
    return v_undef();
}
NF(ds_list_delete) {
    UNUSED; DsList *l = argc > 1 ? get_list(a[0], "ds_list_delete") : NULL; if (!l) return v_undef();
    int p = (int)A(1); if (p < 0 || p >= l->n) { vm_error("ds_list_delete: position %d out of range (size %d)", p, l->n); return v_undef(); }
    v_free(l->v[p]); memmove(l->v + p, l->v + p + 1, (l->n - p - 1) * sizeof(Value)); l->n--;
    return v_undef();
}
NF(ds_list_find_value) {                            // out of range gives undefined, as in GameMaker
    UNUSED; DsList *l = argc > 1 ? get_list(a[0], "ds_list_find_value") : NULL; if (!l) return v_undef();
    int p = (int)A(1); return (p >= 0 && p < l->n) ? v_copy(l->v[p]) : v_undef();
}
static int key_eq(Value x, Value y) {
    if (x.t != y.t) return 0;
    if (x.t == T_REAL) return x.u.r == y.u.r;
    if (x.t == T_STR) return x.u.s->len == y.u.s->len && !memcmp(x.u.s->s, y.u.s->s, x.u.s->len);
    return 0;
}
NF(ds_list_find_index) {                            // position of the first equal value, or -1
    UNUSED; DsList *l = argc > 1 ? get_list(a[0], "ds_list_find_index") : NULL; if (!l) return v_real(-1);
    for (int i = 0; i < l->n; i++) if (key_eq(l->v[i], a[1])) return v_real(i);
    return v_real(-1);
}

// ------------------------------------------------------------------ maps
NF(ds_map_create) { UNUSED; int id = new_handle((void **)&maps, &nmaps, sizeof(DsMap)); maps[id].used = 1; return v_real(id); }
static void map_clear(DsMap *m) { for (int i = 0; i < m->n; i++) { v_free(m->k[i]); v_free(m->v[i]); } m->n = 0; }
NF(ds_map_destroy) {
    UNUSED; if (argc < 1) return v_undef();
    DsMap *m = get_map(a[0], "ds_map_destroy"); if (!m) return v_undef();
    map_clear(m); free(m->k); free(m->v); memset(m, 0, sizeof *m);
    return v_undef();
}
NF(ds_map_clear) { UNUSED; DsMap *m = argc ? get_map(a[0], "ds_map_clear") : NULL; if (m) map_clear(m); return v_undef(); }
NF(ds_map_size) { UNUSED; DsMap *m = argc ? get_map(a[0], "ds_map_size") : NULL; return v_real(m ? m->n : 0); }
NF(ds_map_empty) { UNUSED; DsMap *m = argc ? get_map(a[0], "ds_map_empty") : NULL; return v_real(m ? m->n == 0 : 1); }
static int map_find(DsMap *m, Value key) { for (int i = 0; i < m->n; i++) if (key_eq(m->k[i], key)) return i; return -1; }
static void map_put(DsMap *m, Value key, Value val) {
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 8; m->k = (Value *)realloc(m->k, m->cap * sizeof(Value)); m->v = (Value *)realloc(m->v, m->cap * sizeof(Value)); }
    m->k[m->n] = v_copy(key); m->v[m->n] = v_copy(val); m->n++;
}
NF(ds_map_exists) {                                 // ds_map_exists(map, key); a missing map is simply "no" (the game probes async_load this way)
    UNUSED; int id = (int)A(0);
    if (argc < 2 || a[0].t != T_REAL || id < 0 || id >= nmaps || !maps[id].used) return v_real(0);
    return v_real(map_find(&maps[id], a[1]) >= 0);
}
NF(ds_map_add) {                                    // adds only when the key is new; returns whether it did
    UNUSED; DsMap *m = argc > 2 ? get_map(a[0], "ds_map_add") : NULL; if (!m) return v_real(0);
    if (map_find(m, a[1]) >= 0) return v_real(0);
    map_put(m, a[1], a[2]); return v_real(1);
}
NF(ds_map_replace) {                                // also ds_map_set: add or overwrite
    UNUSED; DsMap *m = argc > 2 ? get_map(a[0], "ds_map_replace") : NULL; if (!m) return v_real(0);
    int i = map_find(m, a[1]);
    if (i < 0) { map_put(m, a[1], a[2]); return v_real(1); }
    Value old = m->v[i]; m->v[i] = v_copy(a[2]); v_free(old);
    return v_real(1);
}
NF(ds_map_delete) {
    UNUSED; DsMap *m = argc > 1 ? get_map(a[0], "ds_map_delete") : NULL; if (!m) return v_undef();
    int i = map_find(m, a[1]); if (i < 0) return v_undef();
    v_free(m->k[i]); v_free(m->v[i]);
    m->k[i] = m->k[m->n - 1]; m->v[i] = m->v[m->n - 1]; m->n--;
    return v_undef();
}
NF(ds_map_find_value) {
    UNUSED; DsMap *m = argc > 1 ? get_map(a[0], "ds_map_find_value") : NULL; if (!m) return v_undef();
    int i = map_find(m, a[1]); return i >= 0 ? v_copy(m->v[i]) : v_undef();
}
// key order: numbers ascending, then strings by strcmp
static int key_cmp(Value x, Value y) {
    if (x.t != y.t) return x.t == T_REAL ? -1 : 1;
    if (x.t == T_REAL) return x.u.r < y.u.r ? -1 : (x.u.r > y.u.r ? 1 : 0);
    return strcmp(x.u.s->s, y.u.s->s);
}
// dir > 0: smallest key greater than `after` (all keys when after is NULL); dir < 0: largest key smaller than `after`
static Value map_walk(DsMap *m, const Value *after, int dir) {
    int best = -1;
    for (int i = 0; i < m->n; i++) {
        if (after) { int c = key_cmp(m->k[i], *after); if (dir > 0 ? c <= 0 : c >= 0) continue; }
        if (best < 0 || (dir > 0 ? key_cmp(m->k[i], m->k[best]) < 0 : key_cmp(m->k[i], m->k[best]) > 0)) best = i;
    }
    return best >= 0 ? v_copy(m->k[best]) : v_undef();
}
NF(ds_map_find_first) { UNUSED; DsMap *m = argc ? get_map(a[0], "ds_map_find_first") : NULL; return m ? map_walk(m, NULL, 1) : v_undef(); }
NF(ds_map_find_last) { UNUSED; DsMap *m = argc ? get_map(a[0], "ds_map_find_last") : NULL; return m ? map_walk(m, NULL, -1) : v_undef(); }
NF(ds_map_find_next) { UNUSED; DsMap *m = argc > 1 ? get_map(a[0], "ds_map_find_next") : NULL; return m ? map_walk(m, &a[1], 1) : v_undef(); }
NF(ds_map_find_previous) { UNUSED; DsMap *m = argc > 1 ? get_map(a[0], "ds_map_find_previous") : NULL; return m ? map_walk(m, &a[1], -1) : v_undef(); }

typedef struct { const char *name; NativeFn fn; } DsTab;
static const DsTab dstab[] = {
    {"ds_list_create", nf_ds_list_create}, {"ds_list_destroy", nf_ds_list_destroy}, {"ds_list_clear", nf_ds_list_clear}, {"ds_list_size", nf_ds_list_size},
    {"ds_list_empty", nf_ds_list_empty}, {"ds_list_exists", nf_ds_list_exists}, {"ds_list_add", nf_ds_list_add}, {"ds_list_insert", nf_ds_list_insert},
    {"ds_list_replace", nf_ds_list_replace}, {"ds_list_set", nf_ds_list_replace}, {"ds_list_delete", nf_ds_list_delete},
    {"ds_list_find_value", nf_ds_list_find_value}, {"ds_list_find_index", nf_ds_list_find_index},
    {"ds_map_create", nf_ds_map_create}, {"ds_map_destroy", nf_ds_map_destroy}, {"ds_map_clear", nf_ds_map_clear}, {"ds_map_size", nf_ds_map_size},
    {"ds_map_empty", nf_ds_map_empty}, {"ds_map_exists", nf_ds_map_exists}, {"ds_map_add", nf_ds_map_add}, {"ds_map_replace", nf_ds_map_replace},
    {"ds_map_set", nf_ds_map_replace}, {"ds_map_delete", nf_ds_map_delete}, {"ds_map_find_value", nf_ds_map_find_value},
    {"ds_map_find_first", nf_ds_map_find_first}, {"ds_map_find_last", nf_ds_map_find_last}, {"ds_map_find_next", nf_ds_map_find_next},
    {"ds_map_find_previous", nf_ds_map_find_previous},
    {NULL, NULL}
};
NativeFn ds_native_lookup(const char *name) {
    for (int i = 0; dstab[i].name; i++) if (!strcmp(dstab[i].name, name)) return dstab[i].fn;
    return NULL;
}
