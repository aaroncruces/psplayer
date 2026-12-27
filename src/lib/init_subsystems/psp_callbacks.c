// Code originally from https://psp-dev.org/doku.php?id=tutorial:hello_world
/**
 * @file psp_callbacks.c
 * @brief Tell the player when the PSP is about to sleep or leave the app.
 *
 * The PSP can request exit through its own system menu, independently of the
 * player's SELECT button. A callback is a function we give to the system so
 * it can call us later. Here the PSP calls exit_callback() and that function
 * sets one number to 1.
 *
 * On the next turn main sees the number and leaves its loop. Main can then
 * stop the audio and file threads and finish using the screen in the usual
 * order. The callback does not try to take those things away while they are
 * in use. Sleep is different. Keep the player alive and let main close
 * the current stream. If the system wakes before main checks again,
 * both notifications survive together until main collects them.
 */
#include "psp_callbacks.h"

#include <pspkernel.h>
#include <psppower.h>
#include <stdatomic.h>
#ifdef PSPLAYER_POWER_GUARD
#include "power_guard.h"
#endif

/* The callback thread adds bits and main takes them away. An atomic
 * operation finishes the whole change even if the threads trade turns.
 * Only these bits cross threads. The song and queue stay with main. */
static atomic_uint power_events;

/**
 * @brief Record sleep and wake without taking the decoder away from its owner.
 *
 * The power service can combine several flags in one call. An ordinary
 * change to the battery or HOLD must leave the current stream alone.
 * A wake can arrive in two stages. Main accepts only one per sleep.
 *
 * @param count Number of notifications combined by the PSP, unused.
 * @param flags System power bits supplied by the SDK.
 * @param common Unused callback data, registered as NULL.
 * @return Zero to remain registered for the next power change.
 */
static int power_callback(int count, int flags, void *common) {
	(void)count;
	(void)common;
#ifdef PSPLAYER_POWER_GUARD
	/* Only the temporary PSPLink build has a say in whether to sleep.
	 * If the battery check fails, treat it as low and let POWER through. */
	if ((flags & PSP_POWER_CB_POWER_SWITCH) && scePowerIsLowBattery() != 0) {
		flags |= PSP_POWER_CB_BATTERY_LOW;
	}
	/* An accidental press leaves audio alone. A real suspend notification
	 * always comes through, even if the earlier switch press was guarded. */
	if (psplayer_guard_switch(flags)) return 0;
#endif
	/* Start empty. The physical switch and automatic suspend both
	 * invalidate a live audio stream. HOLD has its own unrelated bit. */
	unsigned int events = 0;
	if (flags & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING)) {
		/* Ask main to save the clock before collecting any audio error. */
		events |= PLAYER_SLEEP;
	}
	/* Some systems deliver the completion flag later with another event.
	 * Let main start its short wait for storage at the first wake notice. */
	if (flags & (PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)) {
		events |= PLAYER_WAKE;
	}
	/* OR preserves an earlier sleep request if main has not seen it yet. */
	if (events) atomic_fetch_or(&power_events, events);
	/* Give the UI and audio threads up to a tenth of a second to start
	 * closing before this callback returns. Never wait for a busy driver. */
	if (events == PLAYER_SLEEP) sceKernelDelayThread(100000);
	/* Keep receiving notifications for the rest of the session. */
	return 0;
}

/**
 * @brief Take the pending power flags without losing an arriving wake.
 *
 * Suppose the flags contain 1 for sleep. Reading 1 and later writing
 * zero could erase a wake that arrived in between. Exchange does both
 * in a single operation so a later wake stays pending for the next turn.
 *
 * @return The previous bit mask, or zero when main has already handled it.
 */
unsigned int psp_take_power_events(void) {
	/* The returned bits now belong to main. New arrivals start at zero. */
	return atomic_exchange(&power_events, 0);
}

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
 * @brief Give the PSP a place to deliver exit and power messages.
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

	/* A separate callback keeps sleep from being mistaken for exit.
	 * Slot -1 asks for a free power slot, leaving other modules alone.
	 * A failed registration leaves ordinary exit handling available. */
	int power = sceKernelCreateCallback("Player power", power_callback, NULL);
	/* A negative ID means creation failed. Never register an invalid ID. */
	if (power >= 0) scePowerRegisterCallback(-1, power);

	/* Sleep in callback-aware mode so the callback thread stays alive. */
	sceKernelSleepThreadCB();

	/* The callback-aware sleep can return. End the thread with status zero
	 * if it does. */
	return 0;
}

/**
 * @brief Start one thread to receive both exit and power notifications.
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
