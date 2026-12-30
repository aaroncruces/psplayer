// Code originally from https://psp-dev.org/doku.php?id=tutorial:hello_world
/**
 * @file psp_callbacks.c
 * @brief Tell the player when the PSP is about to sleep or leave the app.
 *
 * The PSP can request exit through its own system menu, independently of the
 * player's Exit menu. A callback is a function we give to the system so
 * it can call us later. Here the PSP calls exit_callback() and that function
 * sets one number to 1.
 *
 * On the next turn main sees the number and leaves its loop. Main can then
 * stop the audio and file threads and finish using the screen in the usual
 * order. The callback does not try to take those things away while they are
 * in use. Sleep is different. Keep the player alive and let main close
 * the current stream. Signal the audio worker directly as well, so a
 * paused song can close before the screen draws another frame.
 * If the system wakes before main checks again,
 * both notifications survive together until main collects them.
 * For an ordinary press, offer to defer one firmware query while the
 * player prepares. Only main may request the deferred sleep, after
 * cleanup. Without the guard use the older bounded power lock.
 * A brief POWER press after HOLD or during initialization can be ignored. Let
 * the guard check the switch. A protected press leaves audio running.
 * A real suspend notification always reaches main, even during grace.
 */
#include "psp_callbacks.h"

#include <pspkernel.h>
#include <psppower.h>
#include <stdatomic.h>
#include "lib/psp_status.h"
#include "audio/mp3_player.h"

/* The callback thread adds bits and main takes them away. An atomic
 * operation finishes the whole change even if the threads trade turns.
 * The song and queue stay with main. Three numbers coordinate sleep.
 *
 * callback                         main
 * offer to defer one query
 * send sleep                  -->  keep queue, close audio, wait for files
 * return to firmware               disarm, replay only a deferred request
 *                                  wait for wake or fallback
 *                                  allow the next POWER cycle
 */
static atomic_uint power_events;
static atomic_uint reply_due; /* Zero at launch and after main answers. */
/* One switch flick can produce a press and a later suspend notice.
 * Keep this set until main finishes recovery, even after we unlock.
 * Zero means idle, one means preparing audio, two means firmware
 * already announced suspend or wake. None of these owns a power lock. */
enum { PREPARING_SLEEP = 1, SYSTEM_TRANSITION = 2 };
static atomic_uint sleep_active;

/**
 * @brief Record sleep and wake without taking the decoder away from its owner.
 *
 * The power service can combine several flags in one call. An ordinary
 * change to the battery or HOLD must leave the current stream alone.
 * A wake can arrive in two stages. Keep them distinct so main can
 * wait for the second. At suspend, even 150 ms of audio cleanup would
 * outlast a fixed 100 ms delay. Let main tell us when it has tried.
 * With a working guard the callback can return immediately. Main
 * takes responsibility for the request. Only the fallback uses the
 * old bounded wait and optional power lock.
 *
 * A rapid flick can report POWER and wake together. Strip only the
 * switch bit. Otherwise main would stop the same song twice and forget
 * that storage was already waking. Keep the firmware's wake bits.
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
	/* The first push owns this cycle. Once the PSP reports a transition,
	 * an extra push must never start a second shutdown. Preserve all other
	 * bits, especially a simultaneous wake or low battery warning. */
	unsigned int phase = atomic_load(&sleep_active);
	int transition = flags & (PSP_POWER_CB_SUSPENDING | PSP_POWER_CB_RESUMING |
	                          PSP_POWER_CB_RESUME_COMPLETE);
	int repeat = (flags & PSP_POWER_CB_POWER_SWITCH) &&
	             (phase || (flags & (PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)));
	/* A wake push is already doing its job even if the sleep was missed. */
	if (repeat) flags &= ~PSP_POWER_CB_POWER_SWITCH;
	/* A protected press after HOLD or during initialization leaves audio alone. A real suspend notification
	 * always comes through, even if the earlier switch press was guarded. */
	if (psp_status_guard(flags, GUARD_REPORT)) return 0;
	/* Never give a low battery a reason to wait. Before the PSP announces
	 * sleep, allow the first request through if cleanup is already done.
	 * Later, protect only an actual repeated push until controls return. */
	if (repeat && phase && !(flags & PSP_POWER_CB_BATTERY_LOW)) {
		int recovering = transition || phase == SYSTEM_TRANSITION;
		psp_status_guard(0, recovering ? GUARD_RECOVERING : GUARD_REPEATED);
	}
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
	 * start a new lock. The comparison succeeds only for an idle
	 * player. A wake alone can advance an existing cycle but never start one. */
	unsigned int idle = 0;
	int first = (events & PLAYER_SLEEP) &&
	            atomic_compare_exchange_strong(&sleep_active, &idle, PREPARING_SLEEP);
	/* A late completion after recovery must never reopen a finished cycle.
	 * Upgrade only a still-active preparation to the firmware phase. */
	if (transition) {
		unsigned int preparing = PREPARING_SLEEP;
		atomic_compare_exchange_strong(&sleep_active, &preparing, SYSTEM_TRANSITION);
	}
	int locked = 0; /* Only this callback can release a lock it obtained. */
	/* The switch press is our early opportunity. SUSPENDING alone or
	 * together with the press means shutdown is already under way. Low
	 * battery and combined wake were excluded by the wait test above. */
	if (first && wait && (flags & PSP_POWER_CB_POWER_SWITCH) &&
	    !(flags & (PSP_POWER_CB_SUSPENDING | PSP_POWER_CB_STANDBY | PSP_POWER_CB_HOLD_SWITCH))) {
		/* A managed press uses no power lock. Unlocking one could issue
		 * its own sleep request even after the guard declined a query. */
		if (psp_status_guard(0, GUARD_ARM)) {
			/* Let the PSP ask its question while the audio worker closes. */
			wait = 0;
		} else {
			/* Older packages may have no handoff. The SDK requires zero.
			 * Only a successful lock needs a matching unlock. */
			locked = scePowerLock(0) == 0;
		}
	}
	/* A second notice may be caused by main's own suspend call. Never
	 * wait for main while main may be waiting for that call to return. */
	if (!first) wait = 0;
	/* Only a real sleep request reaches this point with PLAYER_SLEEP.
	 * Signal audio before publishing the request to main. Even when a
	 * screen refresh stalls, the worker can finish its last block and
	 * give back the decoder. Main alone remembers what was playing. */
	if (events & PLAYER_SLEEP) mp3_prepare_sleep();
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
 * @brief Give the PSP one chance to sleep after the player is ready.
 *
 * Suppose POWER arrives at 0 ms and the PSP asks about sleep at 40 ms.
 * If cleanup finishes at 80 ms the guard has declined the first query,
 * so main must request sleep. If cleanup finishes at 20 ms the original
 * query can go through. FINISH disarms the guard in both cases.
 *
 * @param ready Nonzero when audio and file work finished without a timeout.
 */
void psp_sleep_prepared(int ready) {
	/* A fallback callback still needs its reply on timeout. */
	atomic_store(&reply_due, 0);
	/* A slow worker keeps its resources. Cancel instead of forcing sleep
	 * over a busy device. Never schedule a new sleep during exit or wake. */
	if (!ready || psp_exit_requested() || atomic_load(&power_events) ||
	    scePowerIsLowBattery() != 0) {
		psp_status_guard(0, GUARD_CANCEL);
		return;
	}
	/* A second FINISH returns zero. Even a rejected suspend request
	 * must not start a retry loop. Main already has a wake timeout. */
	if (psp_status_guard(0, GUARD_FINISH)) scePowerRequestSuspend();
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
	/* A repeated press that had no query must not affect normal input. */
	psp_status_guard(0, GUARD_END);
	/* The next sleep notification will see zero and begin its own cycle. */
	atomic_store(&sleep_active, 0);
}

/* Zero at startup. The PSP callback and the menu can both write this
 * flag. An atomic store makes either request visible to the main loop. */
static atomic_int exit_requested;

/**
 * @brief Finish the player at the next safe point in the main loop.
 *
 * A second confirmation, even from HOME on another thread, writes the
 * same one. Only main closes files, so two requests still save just once.
 */
void psp_request_exit(void) {
    atomic_store(&exit_requested, 1);
}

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
	psp_request_exit();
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
 * @brief Check whether either exit route has been confirmed.
 *
 * Reading the flag leaves it alone. If the request arrives just after one
 * check, the next trip around the main loop will still see it. That is all
 * main needs to decide whether to begin another frame.
 *
 * @return Zero until the menu or callback requests exit, then one.
 */
int psp_exit_requested(void) {
	/* A nonzero result ends the loop at the next condition check. */
	return atomic_load(&exit_requested);
}
