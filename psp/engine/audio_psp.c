// audio_psp.c - PSP output for audio.c: a high-priority thread that mixes 512-frame blocks and hands them to sceAudio.
#ifdef __PSP__
#include <pspkernel.h>
#include <pspaudio.h>
#include <string.h>
#include "dw.h"

#define BLOCK 512
static int ach = -1;
static int16_t abuf[2][BLOCK * 2] __attribute__((aligned(64)));

unsigned audio_blocks = 0, audio_us_sum = 0, audio_us_max = 0;      // read and reset by the front-end log
static int audio_thread(SceSize args, void *argp) {
    int cur = 0;
    for (;;) {
        unsigned t0 = sceKernelGetSystemTimeLow();
        audio_mix(abuf[cur], BLOCK);
        unsigned dt = sceKernelGetSystemTimeLow() - t0;
        audio_blocks++; audio_us_sum += dt; if (dt > audio_us_max) audio_us_max = dt;
        sceAudioOutputBlocking(ach, PSP_AUDIO_VOLUME_MAX, abuf[cur]);
        cur ^= 1;
    }
    return 0;
}
void audio_psp_start(void) {
    ach = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO);
    if (ach < 0) return;
    int th = sceKernelCreateThread("audio", audio_thread, 0x12, 0x10000, PSP_THREAD_ATTR_USER, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);
}
#endif
