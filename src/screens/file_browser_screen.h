#pragma once

#include "state/app_state.h"

/*
 * Handles one input/update step for the placeholder file browser screen.
 *
 * CIRCLE returns to HOME. START returns 0 to request app exit; otherwise the
 * screen returns 1 to keep running.
 */
int file_browser_screen_update(PsplayerAppState *app_state);

/*
 * Draws one frame of the placeholder file browser screen.
 *
 * The screen currently draws a white background and the black word FILE.
 */
void file_browser_screen_render(void);
