// Code originally from https://psp-dev.org/doku.php?id=tutorial:hello_world
/**
 * @file
 * @brief Turn a system exit callback into a request polled by the UI.
 *
 * Only the main loop joins the audio worker and releases the theme.
 * The callback thread can return promptly after setting its flag.
 */
#include "psp_callbacks.h"

#include <pspkernel.h>

/* Static storage starts at zero. The callback sets the flag once and the
 * main loop reads it each frame. volatile keeps the reads visible to the
 * compiler. */
static volatile int exit_requested;

/**
 * @brief Signal the main loop to shut down after it regains control. Only the
 *        UI joins the audio worker.
 * @param arg1 Unused SDK callback argument.
 * @param arg2 Unused SDK callback argument.
 * @param common Unused context registered as NULL.
 * @return Zero after setting the shared exit flag.
 */
static int exit_callback(int arg1, int arg2, void *common) {
	/* Mark unused SDK callback arguments intentionally ignored. */
	(void)arg1;
	(void)arg2;
	(void)common;

	/* Leave resource cleanup to main. Returning zero completes this
	 * notification without exiting from inside the callback. */
	exit_requested = 1;
	return 0;
}

/**
 * @brief Register the exit callback and sleep in callback-aware mode so the
 *        kernel can deliver it.
 * @param args Startup argument size in bytes, unused.
 * @param argp Unused startup data, passed as NULL.
 * @return Zero if the sleep returns. Registration failures are not
 *         propagated.
 */
static int callback_thread(SceSize args, void *argp) {
	/* Mark unused thread startup arguments intentionally ignored. */
	(void)args;
	(void)argp;

	/* cbid identifies the callback, separate from the thread ID. Pass that
	 * ID to the kernel as the handler for system exit requests. */
	int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);

	/* Sleep in callback-aware mode so the callback thread stays alive. */
	sceKernelSleepThreadCB();

	/* The callback-aware sleep can return. End the thread with status zero
	 * if it does. */
	return 0;
}

/**
 * @brief Create the callback thread and request startup only for a valid ID.
 * @return Thread ID or negative creation error. Startup and registration are
 *         unchecked.
 */
int psp_setup_callbacks(void) {
	/* thid identifies the new thread. The SDK arguments specify priority
	 * 0x11 and a 0xFA0-byte (4,000-byte) stack for registration and sleep. */
	int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);

	/* Start the callback thread only when creation succeeded. */
	if (thid >= 0) {
		sceKernelStartThread(thid, 0, 0);
	}

	/* Return the thread id so callers can detect thread creation errors. */
	return thid;
}

/**
 * @brief Poll the shared flag without clearing it.
 * @return Zero until the callback requests exit, then one.
 */
int psp_exit_requested(void) {
	/* A nonzero result ends the loop at the next condition check. */
	return exit_requested;
}
