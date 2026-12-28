/**
 * @file tab_bar.h
 * @brief Start each screen with the same four destinations.
 *
 * Main uses one screen number for input and drawing. For example,
 * L from Now Playing selects Settings. Call tab_bar_render() inside the
 * open frame before drawing the body, even when that body is empty.
 * The bar uses the images already loaded by the renderer. No screen
 * needs another tab index or a private copy of the images.
 */
#pragma once

/**
 * @brief Draw the current tab, all four labels and the L/R hints.
 *
 * Browse and Settings start their lists at y = 27. The others leave
 * four more rows of space before drawing at y = 31. On failure the
 * bar clears the screen and supplies a plain header. Fill the body
 * with solid colors in that case. L and R sit at opposite ends.
 * Main draws notifications after the body so they stay in the footer.
 *
 * @return 1 for available theme imagery, 0 for built-in backgrounds.
 */
int tab_bar_render(void);
