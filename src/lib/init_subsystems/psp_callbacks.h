/**
 * @file psp_callbacks.h
 * @brief Receive a system exit request and let the main loop handle it.
 *
 * Call psp_setup_callbacks() during startup. Then check psp_exit_requested()
 * even on turns when no buttons were pressed. When it becomes true, leave
 * the loop and follow the same cleanup path as SELECT. The request stays true
 * until the program ends.
 */
#pragma once

/**
 * @brief Create and start the small thread that listens for a system exit.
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
