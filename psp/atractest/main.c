// atractest - loads the ATRAC3 files t1.at3 .. t8.at3 next to the EBOOT through the console's own ATRAC decoder (sceAtrac), the same way the XMB loads an SND0.AT3,
// and writes what it finds to atrac_log.txt: parser result, channels, bitrate, loop info, then decodes every frame (peak / RMS / sample count) and dumps the first
// 12 s of decoded audio to dec_<n>.raw (16-bit interleaved). Used to check that a music file is valid ATRAC3 before it goes into an EBOOT as SND0.AT3.
#include <pspkernel.h>
#include <pspatrac3.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <malloc.h>
#include <math.h>

PSP_MODULE_INFO("atractest", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static FILE *lg;
static void say(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vfprintf(lg, fmt, ap); va_end(ap); fflush(lg); }

static void test(int index, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *buf = (unsigned char *)memalign(64, n + 64);
    if (fread(buf, 1, n, f) != (size_t)n) say("short read\n");
    fclose(f);
    say("== %s: %ld bytes\n", path, n);
    int id = sceAtracSetDataAndGetID(buf, n);
    say("sceAtracSetDataAndGetID -> 0x%08x\n", (unsigned)id);
    if (id < 0) { free(buf); return; }
    int br = -1, mx = -1, es = -1, ls = -1, le = -1, nl = 99; u32 ch = 0, st = 99;
    int r1 = sceAtracGetChannel(id, &ch), r2 = sceAtracGetBitrate(id, &br), r3 = sceAtracGetMaxSample(id, &mx);
    say("GetChannel 0x%x ch=%u | GetBitrate 0x%x br=%d | GetMaxSample 0x%x max=%d\n", (unsigned)r1, ch, (unsigned)r2, br, (unsigned)r3, mx);
    int r4 = sceAtracGetSoundSample(id, &es, &ls, &le);
    say("GetSoundSample 0x%x endSample=%d loopStart=%d loopEnd=%d\n", (unsigned)r4, es, ls, le);
    int r5 = sceAtracGetLoopStatus(id, &nl, &st);
    say("GetLoopStatus 0x%x loopNum=%d status=%u\n", (unsigned)r5, nl, st);
    int r6 = sceAtracSetLoopNum(id, -1);
    say("SetLoopNum(-1) -> 0x%08x\n", (unsigned)r6);
    short *out = (short *)memalign(64, 16384);
    char nm[32]; snprintf(nm, sizeof nm, "dec_%d.raw", index); FILE *raw = fopen(nm, "wb");
    int outN = 0, end = 0, remain = 0, frames = 0; long total = 0; double sumsq = 0; int peak = 0; long cnt = 0;
    for (;;) {
        int rc = sceAtracDecodeData(id, (u16 *)out, &outN, &end, &remain);
        if (rc < 0) { say("DecodeData error 0x%08x at frame %d\n", (unsigned)rc, frames); break; }
        if (frames == 0) say("first DecodeData: outN=%d end=%d remainFrame=%d\n", outN, end, remain);
        total += outN;
        int c = ch ? (int)ch : 2;
        for (int k = 0; k < outN * c; k++) { int v = out[k]; if (v < 0) v = -v; if (v > peak) peak = v; sumsq += (double)out[k] * out[k]; cnt++; }
        if (raw && total <= 44100 * 12) fwrite(out, 2, (size_t)outN * c, raw);
        frames++;
        if (end || frames > 700) break;
    }
    if (raw) fclose(raw);
    say("decoded %d frames, %ld samples per channel, peak %d, rms %.1f, end=%d\n", frames, total, peak, cnt ? sqrt(sumsq / cnt) : 0.0, end);
    sceAtracReleaseAtracID(id);
    free(out); free(buf);
}

int main(void) {
    lg = fopen("atrac_log.txt", "w"); if (!lg) return 1;
    say("atractest\n");
    char p[16];
    for (int k = 1; k <= 8; k++) { snprintf(p, sizeof p, "t%d.at3", k); test(k, p); }
    say("done\n");
    fclose(lg);
    sceKernelExitGame();
    return 0;
}
