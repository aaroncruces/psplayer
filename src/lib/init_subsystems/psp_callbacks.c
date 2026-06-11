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
	/* Mark unused SDK callback arguments intentionally ignored. */
	(void)arg1;
	(void)arg2;
	(void)common;

	/* Ask the PSP kernel to leave the game when the exit callback fires. */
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
	/* Mark unused thread startup arguments intentionally ignored. */
	(void)args;
	(void)argp;

	/* Create and register the callback the PSP shell can call on exit. */
	int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);

	/* Sleep in callback-aware mode so the callback thread stays alive. */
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
	/* Create a small PSP thread dedicated to callback registration and sleep. */
	int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);

	/* Start the callback thread only when creation succeeded. */
	if (thid >= 0) {
		sceKernelStartThread(thid, 0, 0);
	}

	/* Return the thread id so callers can inspect setup success if needed. */
	return thid;
}
