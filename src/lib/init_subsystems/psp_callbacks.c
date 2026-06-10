// Code originally from https://psp-dev.org/doku.php?id=tutorial:hello_world
#include "psp_callbacks.h"

#include <pspkernel.h>

/*
 * Handles the PSP runtime exit callback.
 *
 * The callback asks the kernel to exit the game and ignores the callback
 * arguments because this app does not need extra exit context yet.
 */
static int exit_callback(int arg1, int arg2, void *common) {
	(void)arg1;
	(void)arg2;
	(void)common;

	sceKernelExitGame();
	return 0;
}

/*
 * Creates and waits inside the PSP callback thread.
 *
 * The PSP SDK expects callbacks to be registered from a thread that then sleeps
 * in callback-aware mode. sceKernelSleepThreadCB() keeps the thread alive so the
 * exit callback can be invoked later.
 */
static int callback_thread(SceSize args, void *argp) {
	(void)args;
	(void)argp;

	int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);
	sceKernelSleepThreadCB();

	return 0;
}

/*
 * Starts the callback thread used by PSP homebrew exit handling.
 *
 * The thread creates the exit callback, registers it with the kernel, and then
 * sleeps. The returned thread id can be inspected by callers that care whether
 * setup succeeded.
 */
int psp_setup_callbacks(void) {
	int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
	if (thid >= 0) {
		sceKernelStartThread(thid, 0, 0);
	}
	return thid;
}
