/**
 * @file psp_callbacks.h
 * @brief Tell the main loop when the PSP sleeps, wakes or exits.
 *
 * Call psp_setup_callbacks() during startup. Then check psp_exit_requested()
 * even on turns when no buttons were pressed. When it becomes true, leave
 * the loop and follow the same cleanup path as SELECT. The request stays true
 * until the program ends. Check psp_take_power_events() separately on
 * each turn. Sleep and wake are temporary. A song playing at 00:25 can
 * close its file on sleep and restart at 00:00 on wake.
 * After handling PLAYER_SLEEP call psp_sleep_prepared() even when idle.
 * This lets the callback release any temporary power lock. Call
 * psp_sleep_finished() once when leaving the wake wait, including when
 * the PSP sent no wake notice and the fallback timer expired.
 */
#pragma once

/** Each bit records one kind of notification since the last check.
 * Several can arrive before main runs, so handle sleep before wake. */
enum {
    PLAYER_SLEEP = 1u, /**< The PSP is about to suspend. Release audio. */
    PLAYER_WAKE = 2u, /**< Wake has begun. Storage may still be unavailable. */
    PLAYER_WAKE_COMPLETE = 4u /**< Firmware reports wake finished. May arrive late. */
};

/**
 * @brief Collect and clear the power notifications for one main-loop turn.
 *
 * Read once and test the bits in that result. For instance, 5 means
 * sleep and completion arrived together. Close audio before considering
 * a restart. HOLD alone leaves this set empty.
 *
 * @return Zero if nothing changed, otherwise a combination of the bits above.
 */
unsigned int psp_take_power_events(void);

/**
 * @brief Tell the power callback that main finished its sleep preparation.
 *
 * Call once for each collected sleep bit after the audio stop attempt.
 * Even if the worker times out, main must let the callback finish. The
 * worker keeps its own resources until it really stops. A second sleep
 * notice during the same wait needs a reply but no second bookmark.
 */
void psp_sleep_prepared(void);

/**
 * @brief End the current sleep cycle so the next press can defer sleep.
 *
 * Call from main when the wake wait ends, before asking for audio again.
 * Do this even for a paused song or a missing wake event. Calling it at
 * the first stop reply would mistake a second notice for a new press.
 * Only the callback owns and releases the actual power lock.
 */
void psp_sleep_finished(void);

/**
 * @brief Start the small thread that listens for exit and power requests.
 *
 * Call once when starting the application. Check psp_exit_requested() for
 * the actual request to quit. A valid thread number by itself says only that
 * creation worked.
 *
 * @return The thread ID or a negative creation error. A positive ID alone
 *         does not confirm that startup or callback registration succeeded.
 */
int psp_setup_callbacks(void);

/**
 * @brief Check whether the PSP has asked us to quit.
 *
 * Use in the main loop condition. A nonzero result is the signal to start
 * cleanup. Keep doing normal work between checks so playback and drawing can
 * continue.
 *
 * @return Nonzero after the system exit callback runs, otherwise zero.
 */
int psp_exit_requested(void);
