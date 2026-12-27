/**
 * @file psp_callbacks.h
 * @brief Tell the main loop when the PSP sleeps, wakes or exits.
 *
 * Call psp_setup_callbacks() during startup. Then check psp_exit_requested()
 * even on turns when no buttons were pressed. When it becomes true, leave
 * the loop and follow the same cleanup path as SELECT. The request stays true
 * until the program ends. Check psp_take_power_events() separately on
 * each turn. Sleep and wake are temporary. A song playing at 00:25 can
 * close on sleep and reopen at 00:25 after wake, without saving to disk.
 */
#pragma once

/** Each bit records one kind of notification since the last check.
 * Both can arrive before main runs, so handle sleep before wake. */
enum {
    PLAYER_SLEEP = 1u, /**< The PSP is about to suspend. Release audio. */
    PLAYER_WAKE = 2u   /**< The PSP is returning. Reopen only active playback. */
};

/**
 * @brief Collect and clear the power notifications for one main-loop turn.
 *
 * Read once, then test both bits in the same result. A second call only
 * sees newer notifications. HOLD by itself produces neither of these bits.
 *
 * @return Zero if nothing changed, otherwise PLAYER_SLEEP, PLAYER_WAKE or both.
 */
unsigned int psp_take_power_events(void);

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
