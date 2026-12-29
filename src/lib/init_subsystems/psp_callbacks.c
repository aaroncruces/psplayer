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
 * On the first ordinary POWER press, ask the PSP to defer sleep while
 * main tries to stop playback. Give the switch back when main replies
 * or the wait runs out. The listener still gets the requested sleep.
 * If the PSP declines the lock, main still tries to close the file.
 * A brief POWER press when leaving HOLD is the exception. First let
 * the guard check the switch. A protected press leaves audio running.
 * A real suspend notification always reaches main, even during grace.
 */
#include "psp_callbacks.h"

#include <pspkernel.h>
#include <psppower.h>
#include <stdatomic.h>
#include "lib/psp_status.h"

/* The callback thread adds bits and main takes them away. An atomic
 * operation finishes the whole change even if the threads trade turns.
 * The song and queue stay with main. Three numbers coordinate sleep.
 *
 * callback                         main
 * ask for power lock, if eligible
 * mark reply due, send sleep  -->  keep selection, close song file
 * wait in short sleeps        <--  clear reply due after stop attempt
 * release any lock                 wait for wake or fallback
 *                                  allow the next POWER cycle
 */
static atomic_uint power_events;
static atomic_uint reply_due; /* Zero at launch and after main answers. */
/* One switch flick can produce a press and a later suspend notice.
 * Keep this set until main finishes recovery, even after we unlock.
 * It records the cycle, never ownership of a firmware lock. */
static atomic_uint sleep_active;

/**
 * @brief Record sleep and wake without taking the decoder away from its owner.
 *
 * The power service can combine several flags in one call. An ordinary
 * change to the battery or HOLD must leave the current stream alone.
 * A wake can arrive in two stages. Keep them distinct so main can
 * wait for the second. At suspend, even 150 ms of audio cleanup would
 * outlast a fixed 100 ms delay. Let main tell us when it has tried.
 * Waiting only pauses this thread. The separate power lock asks the
 * PSP to postpone the switch request during that same bounded wait.
 *
 * @param count Number of notifications combined by the PSP, unused.
 * @param flags System power bits supplied by the SDK.
 * @param common Unused callback data, registered as NULL.
 * @return Zero to remain registered for the next power change.
 */
static int power_callback(int count, int flags, void *common) {
	(void)count;
	(void)common;
	/* The PSP can request sleep when the slider springs back. Check
	 * battery safety on the earlier press. Even an unknown reading
	 * must cancel any permission to decline that request. */
	if ((flags & PSP_POWER_CB_POWER_SWITCH) && scePowerIsLowBattery() != 0) {
		flags |= PSP_POWER_CB_BATTERY_LOW;
	}
	/* An accidental press leaves audio alone. A real suspend notification
	 * always comes through, even if the earlier switch press was guarded. */
	if (psp_status_guard(flags)) return 0;
	/* Start empty. The physical switch and automatic suspend both
	 * invalidate a live audio stream. HOLD has its own unrelated bit. */
	unsigned int events = 0;
	if (flags & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING)) {
		/* Ask main to keep the song before collecting any audio error. */
		events |= PLAYER_SLEEP;
	}
	/* Either stage can arrive alone. In particular, completion alone
	 * must still allow a waiting player to recover. */
	if (flags & PSP_POWER_CB_RESUMING) events |= PLAYER_WAKE;
	/* Keep this bit even when the earlier notice is still pending. */
	if (flags & PSP_POWER_CB_RESUME_COMPLETE) events |= PLAYER_WAKE_COMPLETE;

	/* Only wait on the way into sleep. A combined wake means the PSP
	 * already came back. Never delay a low battery notification. */
	int wait = events == PLAYER_SLEEP && !(flags & PSP_POWER_CB_BATTERY_LOW);
	/* Claim the first sleep notice before publishing it to main. A second
	 * notification can arrive when we give the switch back. It must not
	 * start a new lock. The exchange returns the previous value, so zero
	 * means we just began a cycle. Wake alone leaves this flag untouched. */
	int first = (events & PLAYER_SLEEP) && !atomic_exchange(&sleep_active, 1);
	int locked = 0; /* Only this callback can release a lock it obtained. */
	/* The switch press is our early opportunity. SUSPENDING alone or
	 * together with the press means shutdown is already under way. Low
	 * battery and combined wake were excluded by the wait test above. */
	if (first && wait && (flags & PSP_POWER_CB_POWER_SWITCH) &&
	    !(flags & PSP_POWER_CB_SUSPENDING)) {
		/* The SDK requires argument zero. A zero result means success.
		 * On failure continue normal cleanup without owing an unlock. */
		locked = scePowerLock(0) == 0;
	}
	/* Mark the reply due first or a fast main loop could answer before
	 * we start waiting and have its answer overwritten here. */
	if (wait) atomic_store(&reply_due, 1);
	/* OR keeps an earlier sleep bit if wake arrives before main runs. */
	if (events) atomic_fetch_or(&power_events, events);
	/* Yield in 5 ms slices. Stop at the first reply or after 110 slices
	 * (550 ms requested, allowing 50 ms beyond the worker's 500 ms wait).
	 * The callback never frees audio resources, even on timeout. */
	if (wait) {
		/* Each sleep allows lower priority main and audio to make progress. */
		for (int left = 110; left > 0 && atomic_load(&reply_due); --left) {
			sceKernelDelayThread(5000);
		}
	}
	/* A pending switch request may take effect immediately on unlock.
	 * Both the reply and timeout paths reach this single release. Never
	 * unlock after a failed request or retry against someone else's lock. */
	if (locked) scePowerUnlock(0);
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

/**
 * @brief Release the callback once main has attempted to close audio.
 *
 * An idle player can answer immediately. If a slow driver outlasted
 * the callback's wait, clearing this flag still leaves any pending wake
 * bits untouched. Only the audio code decides when a worker is gone.
 */
void psp_sleep_prepared(void) {
	/* The callback sees zero on its next check and returns to firmware. */
	atomic_store(&reply_due, 0);
}

/**
 * @brief Allow the next switch press to protect a fresh audio shutdown.
 *
 * Main calls this when it leaves the wake wait, including the fallback
 * for a missing wake notice. Waiting until now keeps two messages from
 * one press from requesting two locks. The callback already handles
 * the actual unlock, even if the player never receives a wake message.
 */
void psp_sleep_finished(void) {
	/* The next sleep notification will see zero and begin its own cycle. */
	atomic_store(&sleep_active, 0);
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
