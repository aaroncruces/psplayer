/**
 * @file
 * @brief Home screen for launches without the optional demo.
 */
#pragma once

/**
 * @brief Draw the themed menu and playback summary on the UI thread.
 *
 * Borrows the loaded theme textures for this frame. Missing textures fall
 * back to a plain background and menu. The main loop presents the result.
 */
void home_screen_render(void);
