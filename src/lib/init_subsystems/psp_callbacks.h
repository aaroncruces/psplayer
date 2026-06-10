#pragma once

/*
 * Registers the PSP exit callback thread.
 *
 * This lets the PSP runtime notify the app when the user exits through the
 * system controls. Returns the callback thread id, or a negative value if
 * thread creation failed.
 */
int psp_setup_callbacks(void);
