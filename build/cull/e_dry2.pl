undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
sub sub1 { my ($s, $old, $new, $tag) = @_; my $n = () = $$s =~ /\Q$old\E/g; die "$tag: $n matches" unless $n == 1; $$s =~ s/\Q$old\E/$new/; }
edit("psp/engine/test_linux.c", sub { my $s = shift;
  sub1($s, "int selftest_run(const char *which);\n", <<'C', "hash");
int selftest_run(const char *which);

// Hash of the whole game state (every instance's built-in fields and variables, the room, the instance count): two runs that did the same game work give the same value. Printed with every state line.
static uint64_t h64(uint64_t h, uint64_t v) { h ^= v; h *= 1099511628211ULL; return h; }
static uint64_t hash_val(uint64_t h, const Value *v, int depth) {
    h = h64(h, v->t);
    switch (v->t) {
    case T_REAL: { double d = (double)v->u.r; uint64_t b; memcpy(&b, &d, 8); return h64(h, b); }
    case T_STR: for (int k = 0; k < v->u.s->len; k++) h = h64(h, (unsigned char)v->u.s->s[k]); return h;
    case T_ARR: case T_ARRW: if (depth < 4 && v->u.a) { h = h64(h, (uint64_t)v->u.a->len); for (int k = 0; k < v->u.a->len; k++) h = hash_val(h, &v->u.a->v[k], depth + 1); } return h;
    case T_FUNC: return h64(h64(h, (uint64_t)v->u.f.fn), (uint64_t)v->u.f.inst);
    }
    return h;
}
static uint64_t hash_vars(const VarMap *m) {      // order of the slots does not matter
    uint64_t sum = 0;
    for (int s = 0; s < m->cap; s++) if (m->s[s].key != -1) sum += hash_val(h64(1469598103934665603ULL, (uint64_t)(uint32_t)m->s[s].key), &m->s[s].v, 0);
    return sum;
}
static uint64_t world_hash(void) {
    uint64_t h = 1469598103934665603ULL;
    h = h64(h, (uint64_t)W.room); h = h64(h, (uint64_t)W.ninst); h = h64(h, (uint64_t)W.nextId); h = h64(h, hash_vars(&W.globals));
    for (int k = 0; k < W.ninst; k++) {
        const Inst *i = W.inst[k];
        h = h64(h, (uint64_t)i->id); h = h64(h, (uint64_t)(uint32_t)i->obj); h = h64(h, i->dead);
        const real fl[] = { i->x, i->y, i->hspeed, i->vspeed, i->speed, i->direction, i->image_index, i->image_speed, i->image_xscale, i->image_yscale, i->image_angle, i->image_alpha, i->depth };
        for (size_t q = 0; q < sizeof fl / sizeof fl[0]; q++) { double d = (double)fl[q]; uint64_t b; memcpy(&b, &d, 8); h = h64(h, b); }
        h = h64(h, (uint64_t)(uint32_t)i->sprite); for (int a = 0; a < 12; a++) h = h64(h, (uint64_t)(uint32_t)i->alarm[a]);
        h = h64(h, hash_vars(&i->vars));
    }
    return h;
}
C
  sub1($s, "        world_frame(draw); if (dw_quit)", <<'C', "loop");
        { int dr = draw;      // DW_DRY=n: all but every n-th frame run as dry frames (Draw events without drawing), like the catch-up in the PSP main loop; the game state must come out the same
          if (dryN >= 2 && draw && ((f + 1) % dryN) != 0) { int shot = 0; for (int k = 4; k < argc; k++) if (atoi(argv[k]) == f + 1) shot = 1; if (!shot) dr = 2; }
          world_frame(dr); } if (dw_quit)
C
  sub1($s, "    for (int f = 0; f < frames && !vm_budget_hit; f++) {\n        if (chunkFrame > 0", "    int dryN = getenv(\"DW_DRY\") ? atoi(getenv(\"DW_DRY\")) : 0;\n    for (int f = 0; f < frames && !vm_budget_hit; f++) {\n        if (chunkFrame > 0", "dryN");
  sub1($s, "printf(\"frame %d: room=%s instances=%d parked=%d errors=%d\\n\", f + 1, W.room >= 0 ? str_at(G.room[W.room].name) : \"?\", W.ninst, W.npark, vm_errors);", "printf(\"frame %d: room=%s instances=%d parked=%d errors=%d hash=%016llx\\n\", f + 1, W.room >= 0 ? str_at(G.room[W.room].name) : \"?\", W.ninst, W.npark, vm_errors, (unsigned long long)world_hash());", "stateline");
});
