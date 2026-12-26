// Code originally from https://psp-dev.org/doku.php?id=tutorial:hello_world
/**
 * @file psp_callbacks.c
 * @brief Let the PSP ask the player to close while music is playing.
 *
 * The PSP can request exit through its own system menu, independently of the
 * player's SELECT button. A callback is a function we give to the system so
 * it can call us later. Here the PSP calls exit_callback() and that function
 * sets one number to 1.
 *
 * On the next turn main sees the number and leaves its loop. Main can then
 * stop the audio and file threads and finish using the screen in the usual
 * order. The callback does not try to take those things away while they are
 * in use.
 */
#include "psp_callbacks.h"

#include <pspkernel.h>

/* The flag starts at zero and exists for the whole run. volatile tells
 * the compiler to look at the variable again when main checks it. It can
 * change inside the callback even if main never writes to it. */
static volatile int exit_requested;

/**
 * @brief Record the system's request to leave the player.
 *
 * The PSP may call us while the main loop is still drawing or while audio is
 * being sent to the speakers. Set the flag and return immediately. Main will
 * see the flag before it starts another turn and can close the player at a
 * safe point.
 *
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
 * @brief Give the PSP a place to deliver its exit message.
 *
 * We register the function we want the system to call, then let this thread
 * sleep. The CB at the end of sceKernelSleepThreadCB matters. This type of
 * sleep still lets the PSP run the callback. An ordinary loop looking for an
 * exit would keep the processor busy while nothing was happening.
 *
 * @param args Startup argument size in bytes, unused.
 * @param argp Unused startup data, passed as NULL.
 * @return Zero if the sleep returns. Registration failures are not
 *         propagated.
 */
static int callback_thread(SceSize args, void *argp) {
	/* Mark unused thread startup arguments intentionally ignored. */
	(void)args;
	(void)argp;

	/* cbid is the number the PSP gives to our exit function. Register that
	 * number so the PSP knows which function to call when the listener
	 * chooses to exit from the system menu. */
	int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);

	/* Sleep in callback-aware mode so the callback thread stays alive. */
	sceKernelSleepThreadCB();

	/* The callback-aware sleep can return. End the thread with status zero
	 * if it does. */
	return 0;
}

/**
 * @brief Create and start the small thread that listens for a system exit.
 *
 * Asking the PSP to create a thread gives us a number. Starting the thread
 * is a second step. Only a valid number can be started. This function
 * returns the creation result, so it cannot tell main whether the later
 * registration succeeded.
 *
 * @return Thread ID or negative creation error. Startup and registration are
 *         unchecked.
 */
int psp_setup_callbacks(void) {
	/* thid identifies the thread that will run callback_thread(). The
	 * numbers beginning with 0x are hexadecimal. Here 0x11 means priority 17
	 * and 0xFA0 reserves 4,000 bytes of working space for this thread. */
	int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);

	/* Start the callback thread only when creation succeeded. */
	if (thid >= 0) {
		sceKernelStartThread(thid, 0, 0);
	}

	/* Return the thread id so callers can detect thread creation errors. */
	return thid;
}

/**
 * @brief Check whether the PSP has asked us to quit.
 *
 * Reading the flag leaves it alone. If the request arrives just after one
 * check, the next trip around the main loop will still see it. That is all
 * main needs to decide whether to begin another frame.
 *
 * @return Zero until the callback requests exit, then one.
 */
int psp_exit_requested(void) {
	/* A nonzero result ends the loop at the next condition check. */
	return exit_requested;
}
