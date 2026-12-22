// makesnd0.c - cut the start of one of the game's own music tracks into a 44.1 kHz stereo 16-bit WAV with a fade-out.
// This is the source for the PSP menu music (SND0.AT3, played while the game is highlighted in the Game list); an ATRAC3 encoder turns the WAV into the .at3.
// usage: makesnd0 <in.ogg> <out.wav> [seconds=30] [fade seconds=2] [normalise to this fraction of full scale=0.9, 0 = off] [start at this second=0] [fade-in seconds=0]
// build: gcc -O2 -o makesnd0 tools/makesnd0.c -lm
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "third_party/stb_vorbis.c"

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s in.ogg out.wav [seconds] [fade]\n", argv[0]); return 1; }
    double secs = argc > 3 ? atof(argv[3]) : 30.0, fade = argc > 4 ? atof(argv[4]) : 2.0;
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = (unsigned char *)malloc((size_t)n); if (fread(b, 1, (size_t)n, f) != (size_t)n) { fprintf(stderr, "read failed\n"); return 1; } fclose(f);
    int ch = 0, rate = 0; short *pcm = NULL;
    int frames = stb_vorbis_decode_memory(b, (int)n, &ch, &rate, &pcm);
    if (frames <= 0 || ch < 1 || ch > 2) { fprintf(stderr, "decode failed (%d frames, %d channels)\n", frames, ch); return 1; }
    if (rate != 44100) { fprintf(stderr, "expected 44100 Hz, got %d\n", rate); return 1; }
    int skip = argc > 6 ? (int)(atof(argv[6]) * rate) : 0; if (skip < 0 || skip >= frames) skip = 0;        // the track opens with several seconds of silence and a slow fade-in: start later so the menu music is audible at once
    double fadeIn = argc > 7 ? atof(argv[7]) : 0.0; int fadeInN = (int)(fadeIn * rate);
    pcm += (size_t)skip * ch; frames -= skip;
    int want = (int)(secs * rate); if (want > frames) want = frames;
    int fadeN = (int)(fade * rate); if (fadeN > want) fadeN = want;
    FILE *o = fopen(argv[2], "wb"); if (!o) { perror(argv[2]); return 1; }
    uint32_t dataLen = (uint32_t)want * 2 * 2;
    fwrite("RIFF", 1, 4, o); put32(o, 36 + dataLen); fwrite("WAVEfmt ", 1, 8, o); put32(o, 16); put16(o, 1); put16(o, 2); put32(o, 44100); put32(o, 44100 * 4); put16(o, 4); put16(o, 16);
    fwrite("data", 1, 4, o); put32(o, dataLen);
    int peak = 0, srcPeak = 1;
    for (int i = 0; i < want * ch; i++) if (abs(pcm[i]) > srcPeak) srcPeak = abs(pcm[i]);
    double norm = argc > 5 ? atof(argv[5]) : 0.9;                         // the game's music is quiet (peak about -11 dB): scale the cut so its loudest sample reaches this fraction of full scale (0 = leave as is)
    double gain = norm > 0 ? norm * 32767.0 / srcPeak : 1.0;
    for (int i = 0; i < want; i++) {
        double g = gain; if (i < fadeInN) g *= (double)i / fadeInN; if (i >= want - fadeN) { double t = (double)(want - i) / fadeN; g *= t * t * (3 - 2 * t); }      // smoothstep fade-out
        for (int c = 0; c < 2; c++) {
            int v = (int)lrint(pcm[i * ch + (ch == 1 ? 0 : c)] * g); if (v > 32767) v = 32767; if (v < -32768) v = -32768;
            if (abs(v) > peak) peak = abs(v);
            put16(o, (uint16_t)(int16_t)v);
        }
    }
    fclose(o);
    printf("%s: %d frames decoded, wrote %.1f s (fade %.1f s), gain x%.2f, output peak %d of 32767\n", argv[2], frames, (double)want / rate, fade, gain, peak);
    return 0;
}
