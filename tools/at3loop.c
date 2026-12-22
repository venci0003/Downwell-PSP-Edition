// at3loop.c - turns an ATRAC3 .at3 file from atracdenc (RIFF: fmt, fact, data) into one laid out the way the PSP's own encoder (at3tool) writes the XMB game sound SND0.AT3:
//   fmt | fact | smpl | data | fact
// The 'smpl' chunk holds one endless loop over (nearly) the whole track; the PSP menu loops the game sound, and sceAtrac refuses to set a loop count on a file that has no loop information.
// Everything else is copied unchanged. Usage: at3loop in.at3 out.at3 [source_samples [start_delay]]
// start_delay replaces the delay the encoder wrote in the first 'fact' chunk (the working Sony-encoded SND0 on the test stick has 2048, atracdenc writes 1024).
// Build: gcc -O2 -o at3loop at3loop.c
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: at3loop in.at3 out.at3 [source_samples [start_delay]]\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *in = (uint8_t *)malloc((size_t)n);
    if (!in || fread(in, 1, (size_t)n, f) != (size_t)n) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
    fclose(f);
    if (n < 12 || memcmp(in, "RIFF", 4) || memcmp(in + 8, "WAVE", 4)) { fprintf(stderr, "%s is not a RIFF WAVE file\n", argv[1]); return 1; }

    const uint8_t *fmt = NULL, *fact = NULL, *data = NULL; uint32_t fmtn = 0, factn = 0, datan = 0;
    for (long p = 12; p + 8 <= n;) {
        uint32_t sz = rd32(in + p + 4); const uint8_t *body = in + p + 8;
        if (p + 8 + (long)sz > n) { if (!memcmp(in + p, "data", 4)) sz = (uint32_t)(n - p - 8); else break; }
        if (!memcmp(in + p, "fmt ", 4) && !fmt) { fmt = body; fmtn = sz; }
        else if (!memcmp(in + p, "fact", 4) && !fact) { fact = body; factn = sz; }
        else if (!memcmp(in + p, "data", 4) && !data) { data = body; datan = sz; }
        p += 8 + (long)sz + (sz & 1);
    }
    if (!fmt || fmtn < 32 || !fact || factn < 8 || !data || !datan) { fprintf(stderr, "need fmt (32 bytes), fact (8 bytes) and data chunks\n"); return 1; }
    uint16_t tag = (uint16_t)(fmt[0] | fmt[1] << 8);
    if (tag != 0x0270) { fprintf(stderr, "not ATRAC3 (format tag 0x%04x)\n", tag); return 1; }

    uint32_t total = rd32(fact), skip = rd32(fact + 4);
    if (argc > 4) skip = (uint32_t)atoi(argv[4]);
    uint32_t source = argc > 3 ? (uint32_t)atoi(argv[3]) : total;
    uint32_t loopStart = skip, loopEnd = total > 2 * skip + 1 ? total - skip - 1 : total - 1;      // inside the decodable range however a player counts the start delay
    uint32_t period = (1000000000u + rd32(fmt + 4) / 2) / rd32(fmt + 4);                                                // sample period in ns (22676 at 44.1 kHz)

    uint32_t riff = 4 + (8 + fmtn) + (8 + 8) + (8 + 60) + (8 + datan + (datan & 1)) + (8 + 4);
    uint8_t *out = (uint8_t *)calloc(1, (size_t)riff + 8);
    uint8_t *q = out;
    memcpy(q, "RIFF", 4); wr32(q + 4, riff); memcpy(q + 8, "WAVE", 4); q += 12;
    memcpy(q, "fmt ", 4); wr32(q + 4, fmtn); memcpy(q + 8, fmt, fmtn); q += 8 + fmtn;
    memcpy(q, "fact", 4); wr32(q + 4, 8); wr32(q + 8, total); wr32(q + 12, skip); q += 16;
    memcpy(q, "smpl", 4); wr32(q + 4, 60);
    {   // the field values at3tool writes (including 24 in the "sampler data" field)
        uint8_t *s = q + 8;
        wr32(s + 8, period); wr32(s + 12, 60); wr32(s + 28, 1); wr32(s + 32, 24);      // period, MIDI unity note, loops, sampler data
        wr32(s + 36, 0); wr32(s + 40, 0); wr32(s + 44, loopStart); wr32(s + 48, loopEnd); wr32(s + 52, 0); wr32(s + 56, 0);      // loop: id, forward, start, end, fraction, endless
    }
    q += 68;
    memcpy(q, "data", 4); wr32(q + 4, datan); memcpy(q + 8, data, datan); q += 8 + datan + (datan & 1);
    memcpy(q, "fact", 4); wr32(q + 4, 4); wr32(q + 8, source); q += 12;
    if ((uint32_t)(q - out) != riff + 8) { fprintf(stderr, "internal size mismatch (%ld vs %u)\n", (long)(q - out), riff + 8); return 1; }

    FILE *o = fopen(argv[2], "wb");
    if (!o || fwrite(out, 1, (size_t)(q - out), o) != (size_t)(q - out)) { fprintf(stderr, "cannot write %s\n", argv[2]); return 1; }
    fclose(o);
    printf("%s: %u bytes; %u samples, start delay %u, loop %u..%u, source %u samples\n", argv[2], (unsigned)(q - out), total, skip, loopStart, loopEnd, source);
    return 0;
}
