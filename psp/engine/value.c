// value.c - dynamic values, refcounted strings and copy-on-write arrays
#include "dw.h"


static DwStr *str_alloc(int len) {
    DwStr *s = (DwStr *)malloc(sizeof(DwStr) + len);
    s->rc = 1; s->len = len; s->s[len] = 0;
    return s;
}
Value v_strn(const char *p, int len) {
    Value v; memset(&v, 0, sizeof v);
    DwStr *s = str_alloc(len);
    if (len) memcpy(s->s, p, len);
    v.t = T_STR; v.u.s = s;
    return v;
}
Value v_cstr(const char *p) { return v_strn(p, (int)strlen(p)); }

DwArr *arr_new(int n) {
    DwArr *a = (DwArr *)calloc(1, sizeof(DwArr));
    a->rc = 1;
    if (n > 0) { a->v = (Value *)calloc(n, sizeof(Value)); a->len = a->cap = n; }
    return a;
}
void arr_release(DwArr *a) {
    if (--a->rc > 0) return;
    for (int i = 0; i < a->len; i++) v_free(a->v[i]);
    free(a->v);
    free(a);
}
DwArr *arr_clone(DwArr *a) {
    DwArr *c = arr_new(a->len);
    for (int i = 0; i < a->len; i++) c->v[i] = v_copy(a->v[i]);
    return c;
}
Value *arr_slot(DwArr *a, int i) {
    if (i < 0) i = 0;
    if (i >= a->len) {
        if (i >= a->cap) {
            int nc = a->cap ? a->cap : 4;
            while (nc <= i) nc *= 2;
            a->v = (Value *)realloc(a->v, nc * sizeof(Value));
            memset(a->v + a->cap, 0, (nc - a->cap) * sizeof(Value));
            a->cap = nc;
        }
        a->len = i + 1;
    }
    return &a->v[i];
}


int fmt_real(real d, char *buf) {
    if (d != d) return sprintf(buf, "NaN");
    if (d == floor(d) && fabs(d) < 1e15) {
        if (d == 0) d = 0;                          // no "-0"
        return sprintf(buf, "%.0f", d);
    }
    int n = sprintf(buf, "%.2f", d);
    while (n > 0 && buf[n - 1] == '0') buf[--n] = 0;
    if (n > 0 && buf[n - 1] == '.') buf[--n] = 0;
    return n;
}

DwStr *v_tostr(Value v) {
    char tmp[64];
    switch (v.t) {
    case T_STR: v.u.s->rc++; return v.u.s;
    case T_REAL: { int n = fmt_real(v.u.r, tmp); DwStr *s = str_alloc(n); memcpy(s->s, tmp, n); return s; }
    case T_ARR: case T_ARRW: { DwStr *s = str_alloc(7); memcpy(s->s, "<array>", 7); return s; }
    case T_FUNC: { int n = sprintf(tmp, "<method %d>", v.u.f.fn); DwStr *s = str_alloc(n); memcpy(s->s, tmp, n); return s; }
    default: { DwStr *s = str_alloc(9); memcpy(s->s, "undefined", 9); return s; }
    }
}

int v_equal(Value a, Value b) {
    if (a.t == T_STR && b.t == T_STR) return a.u.s->len == b.u.s->len && memcmp(a.u.s->s, b.u.s->s, a.u.s->len) == 0;
    if (a.t == T_STR || b.t == T_STR) return 0;
    if (a.t == T_UNDEF || b.t == T_UNDEF) return a.t == b.t;
    return fabs(v_num(a) - v_num(b)) < 0.00001;
}
int v_compare(Value a, Value b) {
    if (a.t == T_STR && b.t == T_STR) return strcmp(a.u.s->s, b.u.s->s);
    real x = v_num(a), y = v_num(b);
    if (fabs(x - y) < 0.00001) return 0;
    return x < y ? -1 : 1;
}
