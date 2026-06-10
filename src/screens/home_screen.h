#pragma once

/*
 * Handles one input/update step for the home screen.
 *
 * CROSS navigates to the placeholder file browser screen. START returns 0 to
 * request app exit; otherwise the screen returns 1 to keep running.
 */
int home_screen_update(void);

/*
 * Draws one frame of the graphical home screen.
 *
 * The screen draws the active theme background when it is loaded, or a simple
 * HOME fallback when the theme file is unavailable.
 */
void home_screen_render(void);
