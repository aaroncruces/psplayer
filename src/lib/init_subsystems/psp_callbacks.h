/**
 * @file
 * @brief Relay PSP system exit requests to the main loop.
 */
#pragma once

/**
 * @brief Create and start the callback thread during application startup.
 * @return The thread ID or a negative creation error. A positive ID alone
 *         does not confirm that startup or callback registration succeeded.
 */
int psp_setup_callbacks(void);

/**
 * @brief Check the exit request before beginning another UI update.
 * @return Nonzero after the system exit callback runs, otherwise zero.
 */
int psp_exit_requested(void);
