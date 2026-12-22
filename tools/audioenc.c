// audioenc.c - stage 2 of the audio pack. Reads build/audio_src (made by tools/PackAudio.csx from the user's own
// data.win), resamples every sound down to 22.05 kHz and encodes it as IMA-ADPCM (4 bit/sample) into pack/audio.bin.
//   gcc -O2 -o audioenc tools/audioenc.c -lm      then      audioenc <audio_src dir> <pack dir> [rate]
//
// audio.bin (little endian):
//   u32 'DWAU', u32 version(1), u32 count, u32 reserved
//   count x 32-byte entries: u32 offset, u32 bytes, u32 frames, u16 rate, u8 channels, u8 flags(1=present, 2=stream),
//                            f32 volume, f32 pitch, i16 pred[2], u8 index[2], u8 pad[2]
//   data blobs. Mono: one nibble per frame (low nibble first). Stereo: one byte per frame (L = low nibble, R = high nibble).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#define STB_VORBIS_NO_PUSHDATA_API
#include "third_party/stb_vorbis.c"

static const int index_table[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
static const int step_table[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190,
    209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
    2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767 };
typedef struct { int pred, index; } St;
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int enc_sample(St *s, int sample) {
    int step = step_table[s->index], diff = sample - s->pred, nib = 0;
    if (diff < 0) { nib = 8; diff = -diff; }
    int vp = step >> 3;
    if (diff >= step) { nib |= 4; diff -= step; vp += step; }
    step >>= 1;
    if (diff >= step) { nib |= 2; diff -= step; vp += step; }
    step >>= 1;
    if (diff >= step) { nib |= 1; vp += step; }
    s->pred = clampi(s->pred + ((nib & 8) ? -vp : vp), -32768, 32767);
    s->index = clampi(s->index + index_table[nib], 0, 88);
    return nib;
}
static int dec_nib(St *s, int nib) {
    int step = step_table[s->index], vp = step >> 3;
    if (nib & 4) vp += step;
    if (nib & 2) vp += step >> 1;
    if (nib & 1) vp += step >> 2;
    s->pred = clampi(s->pred + ((nib & 8) ? -vp : vp), -32768, 32767);
    s->index = clampi(s->index + index_table[nib], 0, 88);
    return s->pred;
}

static uint8_t *slurp(const char *path, long *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = (uint8_t *)malloc(*n + 1);
    if (fread(b, 1, *n, f) != (size_t)*n) { fclose(f); free(b); return NULL; }
    fclose(f); return b;
}
static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static int le16(const uint8_t *p) { return p[0] | (p[1] << 8); }

// decode to interleaved int16; returns frames or -1
static int load_pcm(const char *path, const char *ext, short **out, int *ch, int *rate) {
    long n; uint8_t *b = slurp(path, &n); if (!b) return -1;
    if (!strcmp(ext, "ogg")) {
        int frames = stb_vorbis_decode_memory(b, (int)n, ch, rate, out);
        free(b); return frames > 0 ? frames : -1;
    }
    // RIFF/WAVE, 16-bit PCM
    int fmt = 0, bits = 0; const uint8_t *data = NULL; long dlen = 0;
    for (long o = 12; o + 8 <= n;) {
        uint32_t len = le32(b + o + 4);
        if (!memcmp(b + o, "fmt ", 4)) { fmt = le16(b + o + 8); *ch = le16(b + o + 10); *rate = (int)le32(b + o + 12); bits = le16(b + o + 22); }
        if (!memcmp(b + o, "data", 4)) { data = b + o + 8; dlen = len; if (o + 8 + dlen > n) dlen = n - o - 8; break; }
        o += 8 + len + (len & 1);
    }
    if (!data || fmt != 1 || bits != 16 || *ch < 1 || *ch > 2) { free(b); return -1; }
    int frames = (int)(dlen / (2 * *ch));
    *out = (short *)malloc((size_t)frames * *ch * 2);
    memcpy(*out, data, (size_t)frames * *ch * 2);
    free(b); return frames;
}

// windowed-sinc resampler (per channel), src_rate -> dst_rate (only ever called with dst <= src)
static float *resample(const short *in, int frames, int ch, int c, int src, int dst, int *outframes) {
    int of = (int)((double)frames * dst / src);
    float *o = (float *)malloc(sizeof(float) * (of > 0 ? of : 1));
    double ratio = (double)src / dst;                 // source samples per output sample (>= 1)
    double fc = 0.46 / ratio;                         // cutoff in cycles per source sample (a little under dst Nyquist)
    int half = (int)ceil(12 * ratio);
    for (int i = 0; i < of; i++) {
        double t = i * ratio; int c0 = (int)floor(t);
        double acc = 0, wsum = 0;
        for (int k = c0 - half + 1; k <= c0 + half; k++) {
            double x = k - t;
            double w = 0.5 + 0.5 * cos(M_PI * x / half);                       // Hann window
            double s = fabs(x) < 1e-9 ? 2 * fc : sin(2 * M_PI * fc * x) / (M_PI * x);
            double v = (k >= 0 && k < frames) ? in[(size_t)k * ch + c] : 0;
            acc += v * s * w; wsum += s * w;
        }
        o[i] = (float)(wsum > 1e-9 ? acc / wsum : 0);
    }
    *outframes = of; return o;
}

typedef struct { uint32_t offset, bytes, frames; uint16_t rate; uint8_t ch, flags; float vol, pitch; int16_t pred[2]; uint8_t idx[2], pad[2]; } Entry;

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: audioenc <audio_src dir> <pack dir> [rate]\n"); return 2; }
    int target = argc > 3 ? atoi(argv[3]) : 22050;
    char path[600]; snprintf(path, sizeof path, "%s/index.txt", argv[1]);
    FILE *ix = fopen(path, "r"); if (!ix) { fprintf(stderr, "no index.txt\n"); return 1; }
    Entry *ents = (Entry *)calloc(1024, sizeof(Entry)); int count = 0;
    uint8_t **blob = (uint8_t **)calloc(1024, sizeof(uint8_t *));
    char line[512], name[256], ext[16]; int id; float vol, pitch;
    long resident = 0, streamed = 0; double worst_snr = 999; char worst[64] = "";
    char rep[200000]; int rl = 0;
    while (fgets(line, sizeof line, ix)) {
        if (sscanf(line, "%d %255s %15s %f %f", &id, name, ext, &vol, &pitch) != 5) continue;
        Entry *e = &ents[id]; if (id >= count) count = id + 1;
        e->vol = vol; e->pitch = pitch;
        if (!strcmp(ext, "none")) continue;
        snprintf(path, sizeof path, "%s/%03d.%s", argv[1], id, ext);
        short *pcm = NULL; int ch = 0, rate = 0;
        int frames = load_pcm(path, ext, &pcm, &ch, &rate);
        if (frames <= 0) { fprintf(stderr, "skip %d %s (cannot decode)\n", id, name); continue; }
        int dst = rate > target ? target : rate;
        float *chan[2] = { 0, 0 }; int of = frames;
        for (int c = 0; c < ch; c++) {
            if (dst != rate) chan[c] = resample(pcm, frames, ch, c, rate, dst, &of);
            else { chan[c] = (float *)malloc(sizeof(float) * frames); for (int i = 0; i < frames; i++) chan[c][i] = pcm[(size_t)i * ch + c]; of = frames; }
        }
        free(pcm);
        int rf = of;                                    // real number of resampled frames
        if (of & 1) of++;                               // keep even so a mono byte holds two whole frames
        size_t bytes = ch == 2 ? (size_t)of : (size_t)of / 2;
        uint8_t *out = (uint8_t *)calloc(bytes + 1, 1);
        St st[2]; double err = 0, sig = 0;
        for (int c = 0; c < ch; c++) { int f0 = (int)lrintf(chan[c][0]); st[c].pred = clampi(f0, -32768, 32767); st[c].index = 0; e->pred[c] = (int16_t)st[c].pred; e->idx[c] = 0; }
        for (int i = 0; i < of; i++) {
            int nib[2] = { 0, 0 };
            for (int c = 0; c < ch; c++) {
                float v = chan[c][i < rf ? i : rf - 1];
                nib[c] = enc_sample(&st[c], clampi((int)lrintf(v), -32768, 32767));
                double d = v - st[c].pred; err += d * d; sig += (double)v * v;
            }
            if (ch == 2) out[i] = (uint8_t)(nib[0] | (nib[1] << 4));
            else out[i / 2] |= (uint8_t)((i & 1) ? (nib[0] << 4) : nib[0]);
        }
        for (int c = 0; c < ch; c++) free(chan[c]);
        double snr = err > 0 ? 10 * log10(sig / err) : 99;
        if (sig > 1e6 && snr < worst_snr) { worst_snr = snr; snprintf(worst, sizeof worst, "%s", name); }
        e->bytes = (uint32_t)bytes; e->frames = of; e->rate = (uint16_t)dst; e->ch = (uint8_t)ch;
        e->flags = 1 | ((double)of / dst > 12.0 ? 2 : 0);
        if (e->flags & 2) streamed += bytes; else resident += bytes;
        blob[id] = out;
        rl += snprintf(rep + rl, sizeof rep - rl, "%3d %-30s %s %dch %5d->%5d Hz %7.2fs %8zu B  snr %5.1f dB%s\n", id, name, ext, ch, rate, dst, (double)of / dst, bytes, snr, (e->flags & 2) ? "  STREAM" : "");
    }
    fclose(ix);
    // layout
    uint32_t off = 16 + (uint32_t)count * 32;
    for (int i = 0; i < count; i++) if (blob[i]) { off = (off + 15) & ~15u; ents[i].offset = off; off += ents[i].bytes; }
    snprintf(path, sizeof path, "%s/audio.bin", argv[2]);
    FILE *fo = fopen(path, "wb"); if (!fo) { fprintf(stderr, "cannot write %s\n", path); return 1; }
    uint32_t hdr[4] = { 0x55415744u /* 'DWAU' */, 1, (uint32_t)count, (uint32_t)target };
    fwrite(hdr, 4, 4, fo);
    for (int i = 0; i < count; i++) fwrite(&ents[i], sizeof(Entry), 1, fo);
    uint32_t pos = 16 + (uint32_t)count * 32;
    for (int i = 0; i < count; i++) if (blob[i]) {
        while (pos < ents[i].offset) { fputc(0, fo); pos++; }
        fwrite(blob[i], 1, ents[i].bytes, fo); pos += ents[i].bytes;
    }
    fclose(fo);
    snprintf(path, sizeof path, "%s/audio_report.txt", argv[2]);
    FILE *fr = fopen(path, "w"); if (fr) { fwrite(rep, 1, rl, fr); fclose(fr); }
    printf("audio.bin: %d sounds, resident %ld KB, streamed %ld KB, total %u KB; worst SNR %.1f dB (%s)\n", count, resident / 1024, streamed / 1024, off / 1024, worst_snr, worst);
    return 0;
}
