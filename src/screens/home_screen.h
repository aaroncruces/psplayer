/**
 * @file home_screen.h
 * @brief Draw Home using the current theme and playback state.
 *
 * Call from main while drawing a frame. The function reads the pictures
 * owned by theme.c. Keep the pictures available until main has finished the
 * frame. If no theme loads, the listener sees the same menu on white
 * and can still press Cross to open Files.
 */
#pragma once

/**
 * @brief Put the Home pictures and text on screen in the order they should
 *        overlap.
 *
 * Use this for a complete Home frame, including when returning during a
 * song. Main still needs to present that frame. Missing theme images do not
 * prevent browsing.
 */
void home_screen_render(void);
