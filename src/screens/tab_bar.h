/**
 * @file tab_bar.h
 * @brief Keep Browse and Now Playing in the same place on both screens.
 *
 * Press R before choosing a song. The underline moves to Now Playing
 * and the L and R hints stay where they were. Both screen renderers
 * call tab_bar_render() first, inside the main thread's open frame.
 * The function reads the current screen and uses the theme already
 * in memory. The screen owns the space below the tabs. No caller
 * needs to keep a separate tab index or request a file.
 */
#pragma once

/**
 * @brief Draw the active tab's background, both labels and both shoulder keys.
 *
 * Draw this before the rest of the screen. A missing tab file first
 * clears the visible screen and then draws the same tabs with rectangles.
 * In that case, supply the remaining background fills below the bar.
 * The result describes artwork availability, independent of song choice.
 *
 * @return 1 for available theme imagery, 0 for built-in backgrounds.
 */
int tab_bar_render(void);
