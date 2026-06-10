// Code originally from https://psp-dev.org/doku.php?id=tutorial:hello_world
#include "psp_callbacks.h"

#include <pspkernel.h>

static int exit_callback(int arg1, int arg2, void *common) {
	(void)arg1;
	(void)arg2;
	(void)common;

	sceKernelExitGame();
	return 0;
}

static int callback_thread(SceSize args, void *argp) {
	(void)args;
	(void)argp;

	int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);
	sceKernelSleepThreadCB();

	return 0;
}

int psp_setup_callbacks(void) {
	int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
	if (thid >= 0) {
		sceKernelStartThread(thid, 0, 0);
	}
	return thid;
}
