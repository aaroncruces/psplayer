#pragma once

#include "state/app_state.h"

/*
 * Handles one input/update step for the home screen.
 *
 * CROSS navigates to the placeholder file browser screen. START returns 0 to
 * request app exit; otherwise the screen returns 1 to keep running.
 */
int home_screen_update(PsplayerAppState *app_state);

/*
 * Draws one frame of the graphical home screen.
 *
 * The screen draws a white background and a black HOME title.
 */
void home_screen_render(void);
