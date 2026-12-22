// save.c - GameMaker ini_* file API (save.ini, language.ini). Files are parsed once and kept in memory;
// a file that was written to is saved back to disk when the game calls ini_close().
// Lookup order for reading: ./<name>, then <pack dir>/<name>. Writes always go to ./<name> (next to the EBOOT).
#include "dw.h"
#include <stdio.h>
#include <ctype.h>

#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define UNUSED (void)f; (void)argc; (void)a

typedef struct { char *sec, *key, *val; } IniEnt;
typedef struct {
    char name[64];
    IniEnt *e; int n, cap;
    int *hash, hcap;
    int dirty;
} IniFile;

extern char dw_pack_dir[160];
#define MAXFILES 4
static IniFile files[MAXFILES];
static int nfiles = 0;
static IniFile *cur = NULL;

static unsigned hsh(const char *s, const char *k) {
    unsigned h = 2166136261u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    h = (h ^ 1u) * 16777619u;
    for (; *k; k++) h = (h ^ (unsigned char)*k) * 16777619u;
    return h;
}
static void rehash(IniFile *f) {
    free(f->hash);
    f->hcap = 64; while (f->hcap < f->n * 2 + 2) f->hcap <<= 1;
    f->hash = (int *)malloc((size_t)f->hcap * sizeof(int));
    memset(f->hash, 0xFF, (size_t)f->hcap * sizeof(int));
    for (int i = 0; i < f->n; i++) {
        unsigned h = hsh(f->e[i].sec, f->e[i].key) & (f->hcap - 1);
        while (f->hash[h] >= 0) h = (h + 1) & (f->hcap - 1);
        f->hash[h] = i;
    }
}
static int find(IniFile *f, const char *sec, const char *key) {
    if (!f->hash) return -1;
    unsigned h = hsh(sec, key) & (f->hcap - 1);
    while (f->hash[h] >= 0) {
        IniEnt *e = &f->e[f->hash[h]];
        if (!strcmp(e->sec, sec) && !strcmp(e->key, key)) return f->hash[h];
        h = (h + 1) & (f->hcap - 1);
    }
    return -1;
}
static char *sdup(const char *s, size_t n) { char *p = (char *)malloc(n + 1); memcpy(p, s, n); p[n] = 0; return p; }
static void put(IniFile *f, const char *sec, const char *key, const char *val) {
    int i = find(f, sec, key);
    if (i >= 0) { free(f->e[i].val); f->e[i].val = sdup(val, strlen(val)); return; }
    if (f->n == f->cap) { f->cap = f->cap ? f->cap * 2 : 64; f->e = (IniEnt *)realloc(f->e, (size_t)f->cap * sizeof(IniEnt)); }
    f->e[f->n].sec = sdup(sec, strlen(sec)); f->e[f->n].key = sdup(key, strlen(key)); f->e[f->n].val = sdup(val, strlen(val));
    f->n++;
    if (f->n * 2 + 2 > f->hcap) rehash(f);
    else {
        unsigned h = hsh(sec, key) & (f->hcap - 1);
        while (f->hash[h] >= 0) h = (h + 1) & (f->hcap - 1);
        f->hash[h] = f->n - 1;
    }
}

static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}
static void parse(IniFile *f, char *buf) {
    char sec[128] = "";
    if ((unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) buf += 3;     // UTF-8 BOM
    rehash(f);
    for (char *line = buf, *next; line && *line; line = next) {
        next = strchr(line, '\n'); if (next) *next++ = 0;
        char *t = trim(line);
        if (!*t || *t == ';') continue;
        if (*t == '[') {
            char *e = strchr(t, ']'); if (!e) continue;
            *e = 0; t = trim(t + 1);
            snprintf(sec, sizeof sec, "%s", t);
            continue;
        }
        char *eq = strchr(t, '='); if (!eq) continue;
        *eq = 0;
        char *key = trim(t), *val = trim(eq + 1);
        size_t vl = strlen(val);
        if (vl >= 2 && val[0] == '"' && val[vl - 1] == '"') { val[vl - 1] = 0; val++; }
        put(f, sec, key, val);
    }
}
static char *slurp_file(const char *path) {
    FILE *fp = fopen(path, "rb"); if (!fp) return NULL;
    fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
    char *b = (char *)malloc((size_t)n + 1);
    size_t got = fread(b, 1, (size_t)n, fp); b[got] = 0; fclose(fp);
    return b;
}
static void load(IniFile *f) {
    char path[240];
    char *b = slurp_file(f->name);
    if (!b) { snprintf(path, sizeof path, "%s/%s", dw_pack_dir, f->name); b = slurp_file(path); }
    if (b) { parse(f, b); free(b); } else rehash(f);
}
static void flush(IniFile *f) {
    FILE *fp = fopen(f->name, "wb"); if (!fp) return;
    const char *last = NULL;
    // group by section in first-seen order
    for (int i = 0; i < f->n; i++) {
        int seen = 0;
        for (int j = 0; j < i; j++) if (!strcmp(f->e[j].sec, f->e[i].sec)) { seen = 1; break; }
        if (seen) continue;
        if (last) fputs("\r\n", fp);
        fprintf(fp, "[%s]\r\n", f->e[i].sec); last = f->e[i].sec;
        for (int j = i; j < f->n; j++) if (!strcmp(f->e[j].sec, f->e[i].sec)) fprintf(fp, "%s=\"%s\"\r\n", f->e[j].key, f->e[j].val);
    }
    fclose(fp);
    f->dirty = 0;
}

// a number from an ini file for the engine itself (trophy.c), without touching the game's current ini
real dw_ini_real(const char *name, const char *sec, const char *key, real def) {
    IniFile *hit = NULL;
    for (int i = 0; i < nfiles; i++) if (!strcmp(files[i].name, name)) { hit = &files[i]; break; }
    if (!hit && nfiles < MAXFILES) { hit = &files[nfiles++]; memset(hit, 0, sizeof *hit); snprintf(hit->name, sizeof hit->name, "%s", name); load(hit); }
    if (!hit) return def;
    int i = find(hit, sec, key);
    return i >= 0 ? (real)atof(hit->e[i].val) : def;
}
NF(ini_open) {
    UNUSED;
    if (argc < 1) return v_undef();
    DwStr *s = v_tostr(a[0]);
    IniFile *hit = NULL;
    for (int i = 0; i < nfiles; i++) if (!strcmp(files[i].name, s->s)) { hit = &files[i]; break; }
    if (!hit && nfiles < MAXFILES) {
        hit = &files[nfiles++]; memset(hit, 0, sizeof *hit);
        snprintf(hit->name, sizeof hit->name, "%s", s->s);
        load(hit);
    }
    str_release(s);
    cur = hit;
    return v_undef();
}
NF(ini_close) {
    UNUSED;
    if (cur && cur->dirty) flush(cur);
    cur = NULL;
    return v_cstr("");
}
NF(ini_read_real) {
    UNUSED;
    if (argc < 3) return v_real(0);
    if (!cur) return v_real(v_num(a[2]));
    DwStr *s = v_tostr(a[0]), *k = v_tostr(a[1]);
    int i = find(cur, s->s, k->s);
    real r = i >= 0 ? (real)atof(cur->e[i].val) : v_num(a[2]);
    str_release(s); str_release(k);
    return v_real(r);
}
NF(ini_read_string) {
    UNUSED;
    if (argc < 3) return v_cstr("");
    DwStr *s = v_tostr(a[0]), *k = v_tostr(a[1]);
    int i = cur ? find(cur, s->s, k->s) : -1;
    str_release(s); str_release(k);
    if (i >= 0) return v_cstr(cur->e[i].val);
    return v_copy(a[2]);
}
NF(ini_write_real) {
    UNUSED;
    if (argc < 3 || !cur) return v_undef();
    DwStr *s = v_tostr(a[0]), *k = v_tostr(a[1]);
    char buf[48]; snprintf(buf, sizeof buf, "%.9g", (double)v_num(a[2]));
    put(cur, s->s, k->s, buf); cur->dirty = 1;
    str_release(s); str_release(k);
    return v_undef();
}
NF(ini_write_string) {
    UNUSED;
    if (argc < 3 || !cur) return v_undef();
    DwStr *s = v_tostr(a[0]), *k = v_tostr(a[1]), *v = v_tostr(a[2]);
    put(cur, s->s, k->s, v->s); cur->dirty = 1;
    str_release(s); str_release(k); str_release(v);
    return v_undef();
}
NF(ini_key_exists) {
    UNUSED;
    if (argc < 2 || !cur) return v_real(0);
    DwStr *s = v_tostr(a[0]), *k = v_tostr(a[1]);
    int i = find(cur, s->s, k->s);
    str_release(s); str_release(k);
    return v_real(i >= 0);
}
NF(ini_section_exists) {
    UNUSED;
    if (argc < 1 || !cur) return v_real(0);
    DwStr *s = v_tostr(a[0]); int hit = 0;
    for (int i = 0; i < cur->n && !hit; i++) hit = !strcmp(cur->e[i].sec, s->s);
    str_release(s);
    return v_real(hit);
}

typedef struct { const char *name; NativeFn fn; } STab;
static const STab stab[] = {
    {"ini_open", nf_ini_open}, {"ini_close", nf_ini_close}, {"ini_read_real", nf_ini_read_real}, {"ini_read_string", nf_ini_read_string},
    {"ini_write_real", nf_ini_write_real}, {"ini_write_string", nf_ini_write_string}, {"ini_key_exists", nf_ini_key_exists},
    {"ini_section_exists", nf_ini_section_exists}, {NULL, NULL}
};
NativeFn save_native_lookup(const char *name) {
    for (int i = 0; stab[i].name; i++) if (!strcmp(stab[i].name, name)) return stab[i].fn;
    return NULL;
}
