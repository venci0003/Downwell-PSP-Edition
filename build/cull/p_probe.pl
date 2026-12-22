use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $E='psp/engine/';
patch($E.'dw.h','extern uint32_t *dw_ev_us, *dw_ev_n;',
"extern uint64_t (*dw_probe_hard)(void), (*dw_probe_soft)(void);   // harness only (DW_DRAWPROBE): per Draw event, did the game state / the draw state change?\nextern uint32_t *dw_probe_runs, *dw_probe_hardn, *dw_probe_softn;\nuint32_t dw_rng_state(void);\nuint64_t dw_draw_state_hash(void);\nextern uint32_t *dw_ev_us, *dw_ev_n;");
patch($E.'world.c','void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {
    uint32_t t0 = dw_ev_us ? dw_clock_us() : 0;',
'uint64_t (*dw_probe_hard)(void) = NULL, (*dw_probe_soft)(void) = NULL; uint32_t *dw_probe_runs = NULL, *dw_probe_hardn = NULL, *dw_probe_softn = NULL;
void run_event_code(Inst *i, int code, int def, int type, int sub, Inst *other) {
    uint32_t t0 = dw_ev_us ? dw_clock_us() : 0;
    uint64_t ph = 0, ps = 0; const int probe = dw_probe_hard && type == 8;
    if (probe) { ph = dw_probe_hard(); ps = dw_probe_soft(); }');
patch($E.'world.c','    if (dw_ev_us) { dw_ev_us[code] += dw_clock_us() - t0; dw_ev_n[code]++; }
}','    if (dw_ev_us) { dw_ev_us[code] += dw_clock_us() - t0; dw_ev_n[code]++; }
    if (probe) { dw_probe_runs[code]++; if (dw_probe_hard() != ph) dw_probe_hardn[code]++; if (dw_probe_soft() != ps) dw_probe_softn[code]++; }
}');
patch($E.'builtins.c','static uint32_t rnd32(void) {','uint32_t dw_rng_state(void) { return rngs; }
static uint32_t rnd32(void) {');
patch($E.'draw.c','void draw_configure(int w, int h, real scale) {','uint64_t dw_draw_state_hash(void) { uint64_t h = 1469598103934665603ULL; uint64_t v[] = { D.color, (uint64_t)(uint32_t)D.font, (uint64_t)(uint32_t)D.halign, (uint64_t)(uint32_t)D.valign, (uint64_t)(uint32_t)D.blend, (uint64_t)(uint32_t)D.target, (uint64_t)(D.alpha * 1000) }; for (int k = 0; k < 7; k++) { h ^= v[k]; h *= 1099511628211ULL; } return h; }
void draw_configure(int w, int h, real scale) {');
patch($E.'test_linux.c','int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);','static uint64_t probe_hard(void) { return world_hash() ^ ((uint64_t)dw_rng_state() * 0x9E3779B97F4A7C15ULL); }
static uint64_t probe_soft(void) { return dw_draw_state_hash(); }
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);');
