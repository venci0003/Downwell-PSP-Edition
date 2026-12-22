// musictest - does nothing but show a line of text; the point of this EBOOT is the SND0.AT3 packed into it (the music the XMB plays while it is highlighted in the game list).
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>

PSP_MODULE_INFO("musictest", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static int exit_cb(int a, int b, void *c) { (void)a; (void)b; (void)c; sceKernelExitGame(); return 0; }
static int cb_thread(SceSize args, void *argp) { (void)args; (void)argp; int cb = sceKernelCreateCallback("exit", exit_cb, NULL); sceKernelRegisterExitCallback(cb); sceKernelSleepThreadCB(); return 0; }

int main(void) {
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, NULL); if (th >= 0) sceKernelStartThread(th, 0, NULL);
    pspDebugScreenInit();
    pspDebugScreenPrintf("Downwell XMB music test %s\n\nThis program does nothing.\nThe test is whether the XMB plays music\nwhile this icon is highlighted.\n\nPress any button to exit.\n", TEST_NAME);
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    for (;;) { SceCtrlData p; sceCtrlReadBufferPositive(&p, 1); if (p.Buttons) break; sceKernelDelayThread(20000); }
    sceKernelExitGame();
    return 0;
}
