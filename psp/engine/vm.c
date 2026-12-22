// vm.c - GameMaker (GMS2, bytecode 17) stack-machine interpreter
#include "dw.h"
#include <stdarg.h>

#define STACK_MAX 16384
static Value stk[STACK_MAX];
static uint8_t ssz[STACK_MAX];           // byte size of each stack entry in GM's own stack layout (needed for dup)
static int sp = 0;
int vm_errors = 0;
int vm_budget_hit = 0;
long vm_ops = 0, vm_budget = 0;           // set vm_budget > 0 to abort runaway code
#ifdef DW_PROFILE
long dw_prof[8192];
#endif
VmHook dw_vm_hook[8];
int vm_check_balance = 1;
static Frame *cur_frame = NULL;
static int16_t *varArg = NULL;           // argument index for "argumentN" variables

void vm_error(const char *fmt, ...) {
    vm_errors++;
    if (vm_errors > 300) return;
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "[vm] ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

static void fatal(const char *msg) { fprintf(stderr, "[vm] FATAL: %s\n", msg); fflush(stderr); exit(2); }

static inline void PUSH(Value v, int sz) {
    if (sp >= STACK_MAX) fatal("stack overflow");
    stk[sp] = v; ssz[sp] = (uint8_t)sz; sp++;
}
static inline Value POP(void) {
    if (sp <= 0) fatal("stack underflow");
    return stk[--sp];
}
static inline int pop_scope(void) {
    int s = (int)v_num(POP());
    if (s == -9) s = (int)v_num(POP());     // -9 marker: the real instance reference is the next stack entry
    return s;
}
static int tsize(int t) {
    switch (t) { case 0: return 8; case 3: return 8; case 5: return 16; case 6: return 16; default: return 4; }
}

// ------------------------------------------------------------------ scopes
enum { SC_INST, SC_GLOBAL, SC_LOCAL, SC_ARG, SC_NONE, SC_ALL, SC_STATIC };
static inline int scope_of(Frame *f, int s, Inst **out) {
    *out = NULL;
    switch (s) {
    case -1: *out = f->self; return *out ? SC_INST : SC_NONE;
    case -2: *out = f->other; return *out ? SC_INST : SC_NONE;
    case -3: return SC_ALL;
    case -4: return SC_NONE;
    case -5: case -6: return SC_GLOBAL;
    case -7: return SC_LOCAL;
    case -15: return SC_ARG;
    case -16: return SC_STATIC;
    default:
        if (s >= 100000) *out = inst_by_id(s);
        else if (s >= 0) *out = inst_first_of(s);
        return *out ? SC_INST : SC_NONE;
    }
}

// Port overrides: reads of these globals return a fixed value whatever the game stores (screen size, compact HUD, low-spec mode ...). A table, not a single slot: with one slot every later call silently dropped the earlier
// override (g_cameraHeight was lost to disp4x3, so the game kept making 160 x 284 surfaces and a 284-row view on every screen).
#define MAX_OVR 8
static int ovr_key[MAX_OVR]; static real ovr_val[MAX_OVR]; static int ovr_n = 0;
void vm_override_global(const char *name, real v) {
    for (uint32_t i = 0; i < G.nvar; i++) if (!strcmp(str_at(G.vars[i].name), name)) {
        int key = G.vars[i].name;
        for (int k = 0; k < ovr_n; k++) if (ovr_key[k] == key) { ovr_val[k] = v; return; }
        if (ovr_n < MAX_OVR) { ovr_key[ovr_n] = key; ovr_val[ovr_n] = v; ovr_n++; }
        return;
    }
}
// What a GML read of the global `key` gives when it is a number: the port override if there is one, else the stored value. 0 when it is not a number (native fast paths then decline).
int vm_global_real(int key, real *out) {
    for (int k = 0; k < ovr_n; k++) if (key == ovr_key[k]) { *out = ovr_val[k]; return 1; }
    Value *p = vm_find(&W.globals, key);
    if (!p || p->t != T_REAL) return 0;
    *out = p->u.r; return 1;
}
static int unset_reports = 0;
static Value var_read(Frame *f, int vi, int scope, int idx) {
    int bi = G.vbi[vi];
    Inst *in; int sc = scope_of(f, scope, &in);
    if (bi >= 0) {
        if (bi_is_global(bi)) return bi_get(bi, NULL, idx);
        if (sc != SC_INST) return v_undef();
        return bi_get(bi, in, idx);
    }
    int key = G.vars[vi].name;
    Value *p = NULL;
    switch (sc) {
    case SC_INST: p = vm_find(&in->vars, key); break;
    case SC_GLOBAL: for (int k = 0; k < ovr_n; k++) if (key == ovr_key[k]) return v_real(ovr_val[k]); p = vm_find(&W.globals, key); break;
    case SC_LOCAL: p = vm_find(&f->loc, key); break;
    case SC_ARG: {
        int ai = varArg[vi] >= 0 ? varArg[vi] : idx;
        if (ai >= 0 && ai < f->argc) return v_copy(f->argv[ai]);
        return v_undef();
    }
    case SC_STATIC: p = vm_find(&f->loc, key); break;
    default: break;
    }
    if (!p) {
        if (sc != SC_NONE && unset_reports++ < 60) vm_error("read of unset variable '%s' (scope %d)", str_at(key), scope);
        return v_undef();
    }
    if (idx >= 0) {
        if (p->t == T_ARR) { if (idx < p->u.a->len) return v_copy(p->u.a->v[idx]); return v_undef(); }
        if (idx == 0) return v_copy(*p);
        return v_undef();
    }
    return v_copy(*p);
}

static DwArr *arr_w(Value *slot) {
    if (slot->t != T_ARR) { v_free(*slot); slot->t = T_ARR; slot->u.a = arr_new(0); }
    else if (slot->u.a->rc > 1) { DwArr *c = arr_clone(slot->u.a); slot->u.a->rc--; slot->u.a = c; }
    return slot->u.a;
}

// storage slot for a non-builtin variable (created if needed); NULL if impossible
static Value *var_slot(Frame *f, int vi, int scope) {
    Inst *in; int sc = scope_of(f, scope, &in);
    int key = G.vars[vi].name;
    switch (sc) {
    case SC_INST: return vm_slot(&in->vars, key);
    case SC_GLOBAL: return vm_slot(&W.globals, key);
    case SC_LOCAL: case SC_STATIC: return vm_slot(&f->loc, key);
    default: return NULL;
    }
}

static void var_write(Frame *f, int vi, int scope, int idx, Value v) {    // consumes v
    int bi = G.vbi[vi];
    Inst *in; int sc = scope_of(f, scope, &in);
    if (bi >= 0) {
        if (bi_is_global(bi)) { bi_set(bi, NULL, idx, v); return; }
        if (sc == SC_INST) { bi_set(bi, in, idx, v); return; }
        if (sc == SC_ALL) {
            for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) bi_set(bi, W.inst[k], idx, v_copy(v));
        }
        v_free(v); return;
    }
    if (sc == SC_ARG) { v_free(v); return; }
    Value *p = var_slot(f, vi, scope);
    if (!p) {
        if (sc == SC_ALL) {
            for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) {
                Value *q = vm_slot(&W.inst[k]->vars, G.vars[vi].name); v_free(*q); *q = v_copy(v);
            }
        } else if (sc != SC_NONE) vm_error("write to variable '%s' with bad scope %d", str_at(G.vars[vi].name), scope);
        v_free(v); return;
    }
    if (idx >= 0) {
        DwArr *a = arr_w(p);
        Value *e = arr_slot(a, idx);
        v_free(*e); *e = v;
    } else {
        v_free(*p); *p = v;
    }
}

// ------------------------------------------------------------------ with(...) environments
typedef struct Env { Inst **list; int n, i; Inst *savedSelf, *savedOther; } Env;
static int env_collect(Frame *f, int spec, Inst ***out) {
    Inst **l = NULL; int n = 0;
    if (spec == -1) { if (f->self) { l = (Inst **)malloc(sizeof(Inst *)); l[n++] = f->self; } }
    else if (spec == -2) { if (f->other) { l = (Inst **)malloc(sizeof(Inst *)); l[n++] = f->other; } }
    else if (spec == -3) {
        l = (Inst **)malloc((W.ninst + 1) * sizeof(Inst *));
        for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead) l[n++] = W.inst[k];
    } else if (spec >= 100000) {
        Inst *i = inst_by_id(spec);
        if (i) { l = (Inst **)malloc(sizeof(Inst *)); l[n++] = i; }
    } else if (spec >= 0) {
        l = (Inst **)malloc((W.ninst + 1) * sizeof(Inst *));
        for (int k = 0; k < W.ninst; k++) if (!W.inst[k]->dead && obj_is_a(W.inst[k]->obj, spec)) l[n++] = W.inst[k];
    }
    *out = l;
    return n;
}

// ------------------------------------------------------------------ arithmetic
static int op_result_size(int s1, int s2) { if (s1 == 16 || s2 == 16) return 16; return s1 > s2 ? s1 : s2; }

static Value arith(int op, Value a, Value b) {
    if (op == 0x0C) {                                    // add
        if (a.t == T_STR && b.t == T_STR) {
            int n = a.u.s->len + b.u.s->len;
            char *tmp = (char *)malloc(n + 1);
            memcpy(tmp, a.u.s->s, a.u.s->len); memcpy(tmp + a.u.s->len, b.u.s->s, b.u.s->len);
            Value r = v_strn(tmp, n); free(tmp); return r;
        }
        return v_real(v_num(a) + v_num(b));
    }
    real x = v_num(a), y = v_num(b);
    switch (op) {
    case 0x08: return v_real(x * y);
    case 0x09: return v_real(y != 0 ? x / y : 0.0);
    case 0x0A: return v_real(y != 0 ? (real)((int64_t)x / (int64_t)y) : 0.0);
    case 0x0B: return v_real(y != 0 ? fmod(x, y) : 0.0);
    case 0x0D: return v_real(x - y);
    case 0x0E: return v_real((real)((int64_t)x & (int64_t)y));
    case 0x0F: return v_real((real)((int64_t)x | (int64_t)y));
    case 0x10: return v_real((real)((int64_t)x ^ (int64_t)y));
    case 0x13: return v_real((real)((int64_t)x << ((int)y & 63)));
    case 0x14: return v_real((real)((int64_t)x >> ((int)y & 63)));
    }
    return v_undef();
}

// ------------------------------------------------------------------ calls
Value vm_call_func(int fn, Inst *self, Inst *other, int argc, const Value *argv) {
    if (fn < 0 || (uint32_t)fn >= G.nfunc) { vm_error("call of bad function index %d", fn); return v_undef(); }
    FuncMeta *m = &G.func[fn];
    if (dw_dry && dw_dryskip_fn && dw_dryskip_fn[fn]) return v_undef();      // drawing helper skipped on dry frames (fast.c)
    m->calls++;
    if (m->code >= 0) {
        if (dw_clock_us) { uint32_t t0 = dw_clock_us(); Value r = vm_run(m->code, self, other, argc, argv); m->us += dw_clock_us() - t0; return r; }      // profiler: time per script (inclusive); natives are only counted, a clock read per native call distorts the picture
        return vm_run(m->code, self, other, argc, argv);
    }
    if (m->native) {
        Frame fr; memset(&fr, 0, sizeof fr);
        fr.self = self; fr.other = other; fr.argc = argc; fr.argv = argv; fr.code = -1;
        return m->native(&fr, argc, (Value *)argv);
    }
    return v_undef();
}

void vm_init_tables(void) {
    varArg = (int16_t *)malloc(G.nvar * sizeof(int16_t));
    for (uint32_t i = 0; i < G.nvar; i++) {
        const char *n = str_at(G.vars[i].name);
        varArg[i] = -1;
        if (!strncmp(n, "argument", 8) && n[8] >= '0' && n[8] <= '9') varArg[i] = (int16_t)atoi(n + 8);
        G.vbi[i] = (int16_t)bi_lookup(n);
    }
    for (uint32_t i = 0; i < G.nfunc; i++) {
        const char *n = str_at(G.funcName[i]);
        G.func[i].code = -1; G.func[i].native = NULL;
        if (!strncmp(n, "gml_Script_", 11)) {
            NativeFn ov = script_override(n + 11);
            if (ov) G.func[i].native = ov; else G.func[i].code = find_code(n);
        } else G.func[i].native = native_lookup(n);
    }
}
Frame *vm_frame(void) { return cur_frame; }

// Runtime patch of the loaded (converted) game code: every `pushi from` in the named root code entry becomes `pushi to`. Returns how many were changed.
int vm_patch_pushi(const char *codeName, int from, int to) {
    int ci = find_code(codeName);
    if (ci < 0) return 0;
    const CodeEnt *ce = &G.code[ci];
    Ins *p = (Ins *)(G.ins + ce->first); int n = 0;
    for (int k = 0; k < ce->count; k++) if (p[k].op == 0x84 && p[k].a == from) { p[k].a = to; n++; }
    return n;
}

// ------------------------------------------------------------------ main loop
static int missing_calls = 0;

Value vm_run(int ci, Inst *self, Inst *other, int argc, const Value *argv) {
    if (ci < 0 || (uint32_t)ci >= G.ncode) return v_undef();
    const CodeEnt *ce = &G.code[ci];
    const Ins *base = G.ins + ce->first;
    int pc = ce->start;
    Frame f; memset(&f, 0, sizeof f); f.self = self; f.other = other; f.argc = argc; f.argv = argv; f.code = ci;
    VarSlot lslot[16];                                      // locals live here until a function needs more than 7 (no malloc per call)
    for (int k = 0; k < 16; k++) lslot[k].key = -1;
    f.loc.s = lslot; f.loc.cap = 16; f.loc.inl = 1;
    Frame *prevFrame = cur_frame; cur_frame = &f;
    Env env[24]; int envn = 0;
    int sp0 = sp;
    Value ret = v_undef();
    // saved array refs for compound assignment (savearef/restorearef)
    Value saveA[4]; int saveSz[4][2]; int saveN = 0;
    (void)saveSz;

    for (;;) {
        if (vm_budget && ++vm_ops > vm_budget) { vm_budget_hit = 1; break; }
#ifdef DW_PROFILE
        dw_prof[ci]++;
#endif
        if (pc < 0 || pc >= ce->count) break;                 // ran off the end of the code entry
        const Ins *in = &base[pc++];
        switch (in->op) {
        case 0x07: {                                         // conv
            Value *top = &stk[sp - 1];
            switch (in->t2) {
            case 2: case 3: case 10: if (top->t == T_REAL) top->u.r = (real)(int64_t)top->u.r; break;
            case 4: { int b = v_truthy(*top); v_free(*top); *top = v_real(b); break; }
            case 6: { DwStr *s = v_tostr(*top); v_free(*top); top->t = T_STR; top->u.s = s; break; }
            default: break;
            }
            ssz[sp - 1] = (uint8_t)tsize(in->t2);
            break;
        }
        case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D:
        case 0x0E: case 0x0F: case 0x10: case 0x13: case 0x14: {
            int s1 = ssz[sp - 1], s2 = ssz[sp - 2];
            if (stk[sp - 1].t == T_REAL && stk[sp - 2].t == T_REAL && (in->op == 0x0C || in->op == 0x0D || in->op == 0x08)) {     // real + - * in place
                real y = stk[sp - 1].u.r, x = stk[sp - 2].u.r;
                stk[sp - 2].u.r = in->op == 0x0C ? x + y : (in->op == 0x0D ? x - y : x * y);
                ssz[sp - 2] = (uint8_t)op_result_size(s1, s2); sp--; break;
            }
            Value b = POP(), a = POP();
            Value r = arith(in->op, a, b);
            v_free(a); v_free(b);
            PUSH(r, op_result_size(s1, s2));
            break;
        }
        case 0x11: { Value a = POP(); Value r = v_real(-v_num(a)); v_free(a); PUSH(r, tsize(in->t1)); break; }
        case 0x12: {
            Value a = POP(); Value r;
            if (in->t1 == 4) r = v_real(!v_truthy(a)); else r = v_real((real)(~(int64_t)v_num(a)));
            v_free(a); PUSH(r, 4); break;
        }
        case 0x15: {                                         // cmp
            if (stk[sp - 1].t == T_REAL && stk[sp - 2].t == T_REAL) {
                real y = stk[sp - 1].u.r, x = stk[sp - 2].u.r; int r2;
                int eq = fabs(x - y) < 0.00001f;
                switch (in->x) { case 1: r2 = !eq && x < y; break; case 2: r2 = eq || x < y; break; case 3: r2 = eq; break; case 4: r2 = !eq; break; case 5: r2 = eq || x > y; break; default: r2 = !eq && x > y; break; }
                stk[sp - 2].u.r = (real)r2; ssz[sp - 2] = 4; sp--; break;
            }
            Value b = POP(), a = POP();
            int r;
            switch (in->x) {
            case 1: r = v_compare(a, b) < 0; break;
            case 2: r = v_compare(a, b) <= 0; break;
            case 3: r = v_equal(a, b); break;
            case 4: r = !v_equal(a, b); break;
            case 5: r = v_compare(a, b) >= 0; break;
            default: r = v_compare(a, b) > 0; break;
            }
            v_free(a); v_free(b);
            PUSH(v_real(r), 4);
            break;
        }
        case 0x84: PUSH(v_real(in->a), 4); break;           // pushi
        case 0xF0: {                                         // native hook (see fast.c): runs a whole stretch of GML natively, or declines and acts as the `pushi 0` it replaced
            VmHook h = dw_vm_hook[in->a & 7];
            if (h && h(&f, in)) pc = in->b; else PUSH(v_real(0), 4);
            break;
        }
        case 0xC0: case 0xC1: case 0xC2: case 0xC3: {       // push / pushloc / pushglb / pushbltn
            switch (in->t1) {
            case 0: { if (in->x == 1) { float fl; memcpy(&fl, &in->a, 4); PUSH(v_real(fl), 8); break; } uint64_t bits = ((uint64_t)(uint32_t)in->b << 32) | (uint32_t)in->a; double d; memcpy(&d, &bits, 8); PUSH(v_real((real)d), 8); break; }
            case 3: { int64_t v = ((int64_t)in->b << 32) | (uint32_t)in->a; PUSH(v_real((real)v), 8); break; }
            case 1: { float fl; memcpy(&fl, &in->a, 4); PUSH(v_real(fl), 4); break; }
            case 2: case 4: PUSH(v_real(in->a), 4); break;
            case 15: PUSH(v_real(in->a), 4); break;
            case 6: { Value v; v.t = T_STR; v.u.s = str_const(in->a); v.u.s->rc++; PUSH(v, 16); break; }
            case 5: {                                         // variable
                int vi = in->a; Value v;
                if (vi < 0) { PUSH(v_undef(), 16); break; }
                switch (in->ref) {
                case 0xA0: v = var_read(&f, vi, in->inst, -1); break;
                case 0x80: { int s = pop_scope(); v = var_read(&f, vi, s, -1); break; }
                case 0x90: {                                  // arraypopaf: push writable sub-array
                    int idx = (int)v_num(POP()); int sc = pop_scope();
                    Value *p = G.vbi[vi] >= 0 ? NULL : var_slot(&f, vi, sc);
                    if (!p) { vm_error("arraypopaf on unsupported variable '%s'", str_at(G.vars[vi].name)); v = v_undef(); break; }
                    DwArr *a = arr_w(p);
                    Value *e = arr_slot(a, idx);
                    DwArr *inner = arr_w(e);
                    v.t = T_ARRW; v.u.a = inner;
                    break;
                }
                default: {                                    // 0x00 array / 0x10 arraypushaf
                    int idx = (int)v_num(POP()); int sc = pop_scope();
                    v = var_read(&f, vi, sc, idx < 0 ? 0 : idx);
                    break;
                }
                }
                PUSH(v, 16);
                break;
            }
            default: PUSH(v_undef(), 4); break;
            }
            break;
        }
        case 0x45: {                                         // pop
            if (in->t1 == 15) { vm_error("unsupported popswap"); break; }
            int vi = in->a;
            int layoutB = (in->t1 == 2 || in->t1 == 3);
            Value val; int sc = in->inst, idx = -1;
            if (in->ref == 0x00 || in->ref == 0x10 || in->ref == 0x90) {
                if (layoutB) { val = POP(); idx = (int)v_num(POP()); sc = pop_scope(); }
                else { idx = (int)v_num(POP()); sc = pop_scope(); val = POP(); }
                if (idx < 0) idx = 0;
            } else if (in->ref == 0x80) {
                if (layoutB) { val = POP(); sc = pop_scope(); }
                else { sc = pop_scope(); val = POP(); }
            } else val = POP();
            if (vi >= 0) var_write(&f, vi, sc, idx, val); else v_free(val);
            break;
        }
        case 0x86: {                                         // dup (size-aware)
            int unit = tsize(in->t1);
            int bytes = (in->x + 1) * unit;
            int acc = 0, n = 0;
            while (acc < bytes && n < sp) { acc += ssz[sp - 1 - n]; n++; }
            if (in->a & 0xFF00) break;                       // "dup swap" variant: treated as no-op (see notes)
            if (acc != bytes) vm_error("dup size mismatch (want %d bytes, entries cover %d) in %s", bytes, acc, str_at(G.code[ci].name));
            int base0 = sp - n;
            for (int k = 0; k < n; k++) PUSH(v_copy(stk[base0 + k]), ssz[base0 + k]);
            break;
        }
        case 0x99: {                                         // callv (call a method value)
            Value fv = POP();
            int n = in->b;
            Value args[32]; if (n > 32) { vm_error("callv with %d args", n); n = 32; }
            for (int k = 0; k < n; k++) args[k] = POP();
            Value r = v_undef();
            if (fv.t == T_FUNC) {
                Inst *s2 = fv.u.f.inst >= 0 ? inst_by_id(fv.u.f.inst) : f.self;
                r = vm_call_func(fv.u.f.fn, s2 ? s2 : f.self, f.other, n, args);
            } else vm_error("callv on non-method value");
            for (int k = 0; k < n; k++) v_free(args[k]);
            v_free(fv);
            PUSH(r, 16);
            break;
        }
        case 0xD9: {                                         // call
            int fn = in->a, n = in->b;
            Value args[32]; if (n > 32) { vm_error("call with %d args", n); n = 32; }
            for (int k = 0; k < n; k++) args[k] = POP();
            Value r = vm_call_func(fn, f.self, f.other, n, args);
            if (fn >= 0 && (uint32_t)fn < G.nfunc && G.func[fn].code < 0 && !G.func[fn].native && missing_calls++ < 0) {}
            for (int k = 0; k < n; k++) v_free(args[k]);
            PUSH(r, 16);
            break;
        }
        case 0x9C: ret = POP(); goto done;                   // ret
        case 0x9D: goto done;                                // exit
        case 0x9E: { Value v = POP(); v_free(v); break; }    // popz
        case 0xB6: if (in->a < 0) { vm_error("bad branch in %s", str_at(G.code[ci].name)); goto done; } pc = in->a; break;
        case 0xB7: { Value v = POP(); int t = v_truthy(v); v_free(v); if (t) pc = in->a; break; }
        case 0xB8: { Value v = POP(); int t = v_truthy(v); v_free(v); if (!t) pc = in->a; break; }
        case 0xBA: {                                         // pushenv
            Value v = POP(); int spec = (int)v_num(v); v_free(v);
            if (spec == -9) { v = POP(); spec = (int)v_num(v); v_free(v); }       // -9: the real target is the next stack entry
            Inst **list; int n = env_collect(&f, spec, &list);
            if (n == 0) { free(list); pc = in->a; if (pc >= 0 && pc < ce->count && base[pc].op == 0xBB) pc++; break; }       // empty: skip the body and its popenv
            if (envn >= 24) fatal("with() nesting too deep");
            Env *e = &env[envn++];
            e->list = list; e->n = n; e->i = 0; e->savedSelf = f.self; e->savedOther = f.other;
            f.other = f.self; f.self = list[0];
            break;
        }
        case 0xBB: {                                         // popenv
            if (envn <= 0) { vm_error("popenv without pushenv"); break; }
            Env *e = &env[envn - 1];
            if (in->b == 1) { f.self = e->savedSelf; f.other = e->savedOther; free(e->list); envn--; break; }
            int next = e->i + 1;
            while (next < e->n && e->list[next]->dead) next++;
            if (next < e->n) { e->i = next; f.self = e->list[next]; pc = in->a; }
            else { f.self = e->savedSelf; f.other = e->savedOther; free(e->list); envn--; }
            break;
        }
        case 0xFF: {                                         // break (extended)
            switch (in->a) {
            case -1: break;                                  // chkindex
            case -2: {                                       // pushaf: [array, index] -> element
                int idx = (int)v_num(POP()); Value arr = POP();
                Value r = v_undef();
                if ((arr.t == T_ARR || arr.t == T_ARRW) && idx >= 0 && idx < arr.u.a->len) r = v_copy(arr.u.a->v[idx]);
                v_free(arr); PUSH(r, 16); break;
            }
            case -3: {                                       // popaf: [value, array, index]
                int idx = (int)v_num(POP()); Value arr = POP(); Value val = POP();
                if (arr.t == T_ARRW || arr.t == T_ARR) { Value *e = arr_slot(arr.u.a, idx < 0 ? 0 : idx); v_free(*e); *e = val; }
                else { vm_error("popaf on non-array"); v_free(val); }
                v_free(arr); break;
            }
            case -4: break;                                  // pushac (array copy) - arrays are copy-on-write already
            case -5: { Value v = POP(); v_free(v); break; }  // setowner
            case -8: {                                       // savearef: pop (array, index) into the save slot
                if (saveN >= 4) { vm_error("savearef overflow"); break; }
                Value idx = POP(); Value arr = POP();
                saveA[saveN] = arr; saveSz[saveN][0] = ssz[sp]; saveSz[saveN][1] = (int)v_num(idx); saveN++;
                break;
            }
            case -9: {                                       // restorearef: push saved (array, index)
                if (saveN <= 0) { vm_error("restorearef without savearef"); break; }
                saveN--;
                PUSH(saveA[saveN], 16); PUSH(v_real(saveSz[saveN][1]), 4);
                break;
            }
            default: vm_error("unsupported break kind %d", in->a); break;
            }
            break;
        }
        default:
            vm_error("unknown opcode 0x%02X in %s at %d", in->op, str_at(G.code[ci].name), pc - 1);
            goto done;
        }
    }
done:
    if (vm_budget_hit) fprintf(stderr, "[vm] budget exhausted in %s at pc=%d (self obj=%s)\n", str_at(G.code[ci].name), pc - 1, f.self && f.self->obj >= 0 ? str_at(G.obj[f.self->obj].name) : "?");
    while (envn > 0) { Env *e = &env[--envn]; f.self = e->savedSelf; f.other = e->savedOther; free(e->list); }
    while (saveN > 0) v_free(saveA[--saveN]);
    if (vm_check_balance && sp != sp0 && !vm_budget_hit) {
        static int reports = 0;
        if (reports++ < 40) vm_error("unbalanced stack after %s (%+d entries)", str_at(G.code[ci].name), sp - sp0);
    }
    while (sp > sp0) { Value v = POP(); v_free(v); }
    vm_clear(&f.loc);
    cur_frame = prevFrame;
    return ret;
}
