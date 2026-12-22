// audio.c - GameMaker audio on top of pack/audio.bin (22 kHz IMA-ADPCM, made by tools/audioenc.c from the user's own sounds).
// Portable software mixer: up to MAXV voices are decoded, pitch-shifted (linear interpolation) and summed to 44.1 kHz stereo.
// Short sounds live in RAM; long ones (music) are streamed from the file through a small ring buffer per voice.
// The PSP front-end runs audio_mix() on its own thread (audio_psp.c); the Linux test harness calls it once per frame.
#include "dw.h"
#include <stdio.h>
#ifdef __PSP__
#include <pspkernel.h>
#endif

#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define A(i) ((i) < argc ? v_num(a[i]) : 0.0)
#define UNUSED (void)f; (void)argc; (void)a

#define OUT_RATE 44100
#define MAXV 20
#define NSTREAM 4
#define RING 32768
#define HANDLE_BASE 500000

typedef struct { uint32_t offset, bytes, frames; uint16_t rate; uint8_t ch, flags; float vol, pitch; int16_t pred[2]; uint8_t idx[2], pad[2]; } AEntry;
typedef struct { int pred, index; } St;

static const int index_table[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
static const int step_table[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190,
    209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
    2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767 };
static inline int dec_nib(St *s, int nib) {
    int step = step_table[s->index], vp = step >> 3;
    if (nib & 4) vp += step;
    if (nib & 2) vp += step >> 1;
    if (nib & 1) vp += step >> 2;
    int p = s->pred + ((nib & 8) ? -vp : vp);
    s->pred = p < -32768 ? -32768 : p > 32767 ? 32767 : p;
    int ix = s->index + index_table[nib];
    s->index = ix < 0 ? 0 : ix > 88 ? 88 : ix;
    return s->pred;
}

typedef struct {
    int active, paused, loop, prio, snd, handle;
    float gain, gain_to, gain_ms;            // instance gain, fade target, fade time left (ms)
    float pitch;
    uint32_t fr;                             // frames decoded so far
    uint32_t bpos;                           // resident: next data byte
    int cur;                                 // mono: byte holding two nibbles
    St st[2];
    float s0[2], s1[2], phase;
    int ended;                               // source exhausted: finish after s1
    // streaming
    int slot;                                // stream slot or -1
    uint32_t rr, rcount, fpos;               // ring read index, bytes buffered, file position inside the entry
    uint32_t serial;                         // start order, for stealing
} Voice;

static AEntry *ae; static int nsnd;
static uint8_t *resident;                    // all non-streamed sounds
static uint8_t **sdata;                      // per sound: pointer into `resident` (NULL when streamed/absent)
static FILE *sfile[NSTREAM]; static uint8_t *sring[NSTREAM]; static int sbusy[NSTREAM];
static float again[1024], again_to[1024], again_ms[1024], apitch[1024];
static float master = 1.0f, emitter_gain = 1.0f;
static Voice vox[MAXV];
static uint32_t serial_ctr = 0; static int handle_ctr = HANDLE_BASE;
static int ready = 0, all_paused = 0;

// ---------------------------------------------------------------- locking
#ifdef __PSP__
static SceUID lock_sema = -1;
static void lock(void) { if (lock_sema >= 0) sceKernelWaitSema(lock_sema, 1, NULL); }
static void unlock(void) { if (lock_sema >= 0) sceKernelSignalSema(lock_sema, 1); }
#else
static void lock(void) {}
static void unlock(void) {}
#endif

// ---------------------------------------------------------------- loading
void audio_init(const char *dir) {
    char path[512]; snprintf(path, sizeof path, "%s/audio.bin", dir);
    FILE *fp = fopen(path, "rb"); if (!fp) return;
    uint32_t hdr[4];
    if (fread(hdr, 4, 4, fp) != 4 || hdr[0] != 0x55415744u || hdr[1] != 1 || hdr[2] == 0 || hdr[2] > 1024) { fclose(fp); return; }
    nsnd = (int)hdr[2];
    ae = (AEntry *)calloc(nsnd, sizeof(AEntry));
    if (fread(ae, sizeof(AEntry), nsnd, fp) != (size_t)nsnd) { fclose(fp); free(ae); ae = NULL; return; }
    size_t total = 0;
    for (int i = 0; i < nsnd; i++) if ((ae[i].flags & 1) && !(ae[i].flags & 2)) total += (ae[i].bytes + 15) & ~15u;
    resident = (uint8_t *)malloc(total + 16);
    sdata = (uint8_t **)calloc(nsnd, sizeof(uint8_t *));
    size_t o = 0;
    for (int i = 0; i < nsnd; i++) {
        again[i] = ae[i].vol; again_to[i] = ae[i].vol; apitch[i] = 1.0f;
        if (!(ae[i].flags & 1) || (ae[i].flags & 2)) continue;
        fseek(fp, (long)ae[i].offset, SEEK_SET);
        if (fread(resident + o, 1, ae[i].bytes, fp) == ae[i].bytes) sdata[i] = resident + o;
        o += (ae[i].bytes + 15) & ~15u;
    }
    fclose(fp);
    for (int k = 0; k < NSTREAM; k++) { sfile[k] = fopen(path, "rb"); sring[k] = (uint8_t *)malloc(RING); }
#ifdef __PSP__
    lock_sema = sceKernelCreateSema("dwaudio", 0, 1, 1, NULL);
#endif
    ready = 1;
}

// ---------------------------------------------------------------- voices
static void voice_reset_decode(Voice *v) {
    const AEntry *e = &ae[v->snd];
    v->fr = 0; v->bpos = 0; v->cur = 0; v->ended = 0;
    for (int c = 0; c < 2; c++) { v->st[c].pred = e->pred[c < e->ch ? c : 0]; v->st[c].index = e->idx[c < e->ch ? c : 0]; }
}
static void stream_fill(Voice *v) {
    if (v->slot < 0) return;
    const AEntry *e = &ae[v->snd];
    while (RING - v->rcount >= 4096) {
        if (v->fpos >= e->bytes) { if (!v->loop) return; v->fpos = 0; }
        uint32_t n = 4096; if (n > e->bytes - v->fpos) n = e->bytes - v->fpos;
        uint32_t w = (v->rr + v->rcount) & (RING - 1);
        if (w + n > RING) n = RING - w;
        fseek(sfile[v->slot], (long)(e->offset + v->fpos), SEEK_SET);
        size_t got = fread(sring[v->slot] + w, 1, n, sfile[v->slot]);
        if (got == 0) return;
        v->fpos += (uint32_t)got; v->rcount += (uint32_t)got;
    }
}
static int vbyte(Voice *v) {
    if (v->slot >= 0) {
        if (v->rcount == 0) return -1;
        int b = sring[v->slot][v->rr]; v->rr = (v->rr + 1) & (RING - 1); v->rcount--; return b;
    }
    return sdata[v->snd][v->bpos++];
}
// decode the next source frame into out[2]; returns 1 ok, 0 = end of sound, -1 = stream underrun
static int next_frame(Voice *v, float *out) {
    const AEntry *e = &ae[v->snd];
    if (v->fr >= e->frames) {
        if (!v->loop) return 0;
        voice_reset_decode(v);
        if (v->slot >= 0) { /* ring already continues from the file start thanks to stream_fill wrapping */ }
    }
    if (e->ch == 2) {
        int b = vbyte(v); if (b < 0) return -1;
        out[0] = (float)dec_nib(&v->st[0], b & 15); out[1] = (float)dec_nib(&v->st[1], b >> 4);
    } else {
        if (!(v->fr & 1)) { int b = vbyte(v); if (b < 0) return -1; v->cur = b; }
        int nib = (v->fr & 1) ? (v->cur >> 4) : (v->cur & 15);
        out[0] = out[1] = (float)dec_nib(&v->st[0], nib);
    }
    v->fr++;
    return 1;
}
static void voice_free(Voice *v) {
    if (v->slot >= 0) sbusy[v->slot] = 0;
    v->active = 0; v->slot = -1;
}
static Voice *voice_alloc(int prio) {
    Voice *best = NULL;
    for (int i = 0; i < MAXV; i++) if (!vox[i].active) return &vox[i];
    for (int i = 0; i < MAXV; i++) {            // steal: lowest priority, then oldest; never steal a higher priority sound
        Voice *v = &vox[i];
        if (v->prio > prio) continue;
        if (!best || v->prio < best->prio || (v->prio == best->prio && v->serial < best->serial)) best = v;
    }
    if (best) voice_free(best);
    return best;
}
static int play(int snd, int prio, int loop) {
    if (!ready || snd < 0 || snd >= nsnd || !(ae[snd].flags & 1)) return -1;
    const AEntry *e = &ae[snd];
    int slot = -1;
    if (e->flags & 2) { for (int k = 0; k < NSTREAM; k++) if (!sbusy[k]) { slot = k; break; } if (slot < 0 || !sfile[slot]) return -1; }
    else if (!sdata[snd]) return -1;
    Voice *v = voice_alloc(prio); if (!v) return -1;
    memset(v, 0, sizeof *v);
    v->active = 1; v->snd = snd; v->prio = prio; v->loop = loop; v->gain = 1.0f; v->gain_to = 1.0f; v->pitch = 1.0f;
    v->handle = ++handle_ctr; v->serial = ++serial_ctr; v->slot = slot;
    if (slot >= 0) { sbusy[slot] = 1; v->rr = v->rcount = v->fpos = 0; stream_fill(v); }
    voice_reset_decode(v);
    if (next_frame(v, v->s0) <= 0) { voice_free(v); return -1; }
    if (next_frame(v, v->s1) <= 0) { v->s1[0] = v->s0[0]; v->s1[1] = v->s0[1]; v->ended = 1; }
    v->phase = 0;
    return v->handle;
}

// ---------------------------------------------------------------- mixer
static void fade_step(float *g, float *to, float *ms, float block_ms) {
    if (*ms > 0) { if (*ms <= block_ms) { *g = *to; *ms = 0; } else { *g += (*to - *g) * (block_ms / *ms); *ms -= block_ms; } }
    else *g = *to;
}
static void mix_block(float *acc, int n) {                  // acc: n stereo frames, float
    float block_ms = n * 1000.0f / OUT_RATE, inv_n = 1.0f / (float)n;
    float ag0[1024];
    for (int i = 0; i < nsnd && i < 1024; i++) { ag0[i] = again[i]; fade_step(&again[i], &again_to[i], &again_ms[i], block_ms); }
    for (int vi = 0; vi < MAXV; vi++) {
        Voice *v = &vox[vi]; if (!v->active || v->paused || all_paused) continue;
        const AEntry *e = &ae[v->snd];
        float g0 = v->gain * ag0[v->snd] * master;
        fade_step(&v->gain, &v->gain_to, &v->gain_ms, block_ms);
        float g1 = v->gain * again[v->snd] * master;
        float step = v->pitch * apitch[v->snd] * (float)e->rate / OUT_RATE;
        stream_fill(v);
        // Per output sample this loop is the whole cost of the mixer (about a tenth of the CPU on a busy screen), so: no division (the gain ramp is one multiply and one add), a source frame is only fetched when the
        // phase has crossed one, and a mono sound (the two channels are always equal) is interpolated once and added to both sides.
        const float gd = (g1 - g0) * inv_n; const int mono = e->ch != 2;
        float ph = v->phase, s0l = v->s0[0], s0r = v->s0[1], s1l = v->s1[0], s1r = v->s1[1];
        for (int i = 0; i < n; i++) {
            if (ph >= 1.0f) {
                v->phase = ph; v->s1[0] = s1l; v->s1[1] = s1r;      // next_frame works on the voice
                while (v->phase >= 1.0f) {
                    v->phase -= 1.0f;
                    v->s0[0] = v->s1[0]; v->s0[1] = v->s1[1];
                    if (v->ended) { voice_free(v); break; }
                    int r = next_frame(v, v->s1);
                    if (r == 0) { v->ended = 1; }
                    else if (r < 0) { v->phase = 1.0f; break; }        // underrun: hold the last sample
                }
                if (!v->active) break;
                ph = v->phase; s0l = v->s0[0]; s0r = v->s0[1]; s1l = v->s1[0]; s1r = v->s1[1];
            }
            const float g = g0 + gd * (float)i;
            const float t = ph > 1.0f ? 1.0f : ph;
            if (mono) { const float s = (s0l + (s1l - s0l) * t) * g; acc[i * 2] += s; acc[i * 2 + 1] += s; }
            else { acc[i * 2] += (s0l + (s1l - s0l) * t) * g; acc[i * 2 + 1] += (s0r + (s1r - s0r) * t) * g; }
            ph += step;
        }
        if (v->active) { v->phase = ph; }
    }
}
// stereo interleaved 44.1 kHz; always writes `frames` frames (silence when idle)
int audio_mix(int16_t *out, int frames) {
    float acc[512 * 2];
    int done = 0;
    lock();
    while (done < frames) {
        int n = frames - done; if (n > 512) n = 512;
        memset(acc, 0, sizeof(float) * 2 * n);
        if (ready) mix_block(acc, n);
        for (int i = 0; i < n * 2; i++) { float s = acc[i]; out[done * 2 + i] = (int16_t)(s > 32767.0f ? 32767 : s < -32768.0f ? -32768 : s); }
        done += n;
    }
    unlock();
    return frames;
}

// ---------------------------------------------------------------- GameMaker API
static int is_handle(real x) { return x >= HANDLE_BASE; }
static Voice *by_handle(int h) { for (int i = 0; i < MAXV; i++) if (vox[i].active && vox[i].handle == h) return &vox[i]; return NULL; }
// apply fn to the voice (handle) or every voice of the asset
#define EACH_VOICE(x, v, body) do { real _xr = (x); int _x = (int)_xr, _h = is_handle(_xr); for (int _i = 0; _i < MAXV; _i++) { Voice *v = &vox[_i]; if (!v->active) continue; if (_h ? v->handle == _x : v->snd == _x) { body; } } } while (0)

NF(audio_play_sound) {
    UNUSED; lock(); int h = play((int)A(0), (int)A(1), A(2) != 0); unlock();
#ifndef __PSP__
    if (getenv("DW_AUDIO_LOG")) fprintf(stderr, "[audio] frame %d play snd=%d prio=%d loop=%d -> %d\n", W.frame, (int)A(0), (int)A(1), (int)(A(2) != 0), h);
#endif
 return v_real(h); }
NF(audio_stop_sound) { UNUSED; lock(); EACH_VOICE(A(0), v, voice_free(v)); unlock(); return v_undef(); }
NF(audio_stop_all) { UNUSED; lock(); for (int i = 0; i < MAXV; i++) if (vox[i].active) voice_free(&vox[i]); unlock(); return v_undef(); }
NF(audio_is_playing) { UNUSED; int r = 0; lock(); EACH_VOICE(A(0), v, r = 1); unlock(); return v_real(r); }
NF(audio_is_paused) { UNUSED; int r = 0; lock(); EACH_VOICE(A(0), v, if (v->paused) r = 1); unlock(); return v_real(r); }
NF(audio_pause_sound) { UNUSED; lock(); EACH_VOICE(A(0), v, v->paused = 1); unlock(); return v_undef(); }
NF(audio_resume_sound) { UNUSED; lock(); EACH_VOICE(A(0), v, v->paused = 0); unlock(); return v_undef(); }
NF(audio_pause_all) { UNUSED; lock(); all_paused = 1; unlock(); return v_undef(); }
NF(audio_resume_all) { UNUSED; lock(); all_paused = 0; unlock(); return v_undef(); }
NF(audio_sound_gain) {
    UNUSED; real x = A(0); float g = (float)A(1), ms = (float)A(2);
    lock();
    if (is_handle(x)) { Voice *v = by_handle((int)x); if (v) { v->gain_to = g; v->gain_ms = ms; if (ms <= 0) v->gain = g; } }
    else if (ready && x >= 0 && x < nsnd && x < 1024) { again_to[(int)x] = g; again_ms[(int)x] = ms; if (ms <= 0) again[(int)x] = g; }
    unlock();
    return v_undef();
}
NF(audio_sound_get_gain) {
    UNUSED; real x = A(0); float r = 1.0f;
    lock();
    if (is_handle(x)) { Voice *v = by_handle((int)x); if (v) r = v->gain_to; }
    else if (ready && x >= 0 && x < nsnd && x < 1024) r = again_to[(int)x];
    unlock();
    return v_real(r);
}
NF(audio_sound_pitch) {
    UNUSED; real x = A(0); float p = (float)A(1);
    lock();
    if (is_handle(x)) { Voice *v = by_handle((int)x); if (v) v->pitch = p; }
    else if (ready && x >= 0 && x < nsnd && x < 1024) apitch[(int)x] = p;
    unlock();
    return v_undef();
}
NF(audio_sound_get_pitch) {
    UNUSED; real x = A(0); float r = 1.0f;
    lock();
    if (is_handle(x)) { Voice *v = by_handle((int)x); if (v) r = v->pitch; }
    else if (ready && x >= 0 && x < nsnd && x < 1024) r = apitch[(int)x];
    unlock();
    return v_real(r);
}
NF(audio_master_gain) { UNUSED; lock(); master = (float)A(0); unlock(); return v_undef(); }
NF(audio_group_load) { UNUSED; return v_real(1); }          // every sound is available from the start
NF(audio_group_unload) { UNUSED; return v_real(1); }
NF(audio_group_is_loaded) { UNUSED; return v_real(1); }
NF(audio_channel_num) { UNUSED; return v_undef(); }
NF(audio_emitter_create) { UNUSED; return v_real(1); }
NF(audio_emitter_gain) { UNUSED; emitter_gain = (float)A(1); return v_undef(); }
NF(audio_emitter_get_gain) { UNUSED; return v_real(emitter_gain); }
NF(audio_sound_length) { UNUSED; int s = (int)A(0); return v_real(ready && s >= 0 && s < nsnd && ae[s].rate ? (real)ae[s].frames / ae[s].rate : 0); }

typedef struct { const char *name; NativeFn fn; } ATab;
static const ATab atab[] = {
    {"audio_play_sound", nf_audio_play_sound}, {"audio_stop_sound", nf_audio_stop_sound}, {"audio_stop_all", nf_audio_stop_all},
    {"audio_is_playing", nf_audio_is_playing}, {"audio_is_paused", nf_audio_is_paused}, {"audio_pause_sound", nf_audio_pause_sound},
    {"audio_resume_sound", nf_audio_resume_sound}, {"audio_pause_all", nf_audio_pause_all}, {"audio_resume_all", nf_audio_resume_all},
    {"audio_sound_gain", nf_audio_sound_gain}, {"audio_sound_get_gain", nf_audio_sound_get_gain}, {"audio_sound_pitch", nf_audio_sound_pitch},
    {"audio_sound_get_pitch", nf_audio_sound_get_pitch}, {"audio_master_gain", nf_audio_master_gain}, {"audio_group_load", nf_audio_group_load},
    {"audio_group_unload", nf_audio_group_unload}, {"audio_group_is_loaded", nf_audio_group_is_loaded}, {"audio_channel_num", nf_audio_channel_num},
    {"audio_emitter_create", nf_audio_emitter_create}, {"audio_emitter_gain", nf_audio_emitter_gain}, {"audio_emitter_get_gain", nf_audio_emitter_get_gain},
    {"audio_sound_length", nf_audio_sound_length}, {NULL, NULL}
};
NativeFn audio_native_lookup(const char *name) {
    for (int i = 0; atab[i].name; i++) if (!strcmp(atab[i].name, name)) return atab[i].fn;
    return NULL;
}

// test hook (Linux harness): play one sound at full gain, bypassing the asset volume and master gain
int audio_test_play(int snd, float pitch, int loop) {
    lock(); int h = play(snd, 100, loop);
    Voice *v = by_handle(h); if (v) { v->pitch = pitch; }
    if (ready && snd >= 0 && snd < nsnd) { again[snd] = again_to[snd] = 1.0f; }
    master = 1.0f; unlock(); return h;
}
int audio_active_voices(void) { int n = 0; for (int i = 0; i < MAXV; i++) n += vox[i].active; return n; }
