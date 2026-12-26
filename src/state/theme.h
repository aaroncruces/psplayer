/**
 * @file theme.h
 * @brief Give Home the pictures loaded at startup.
 *
 * Call initThemeState() after choosing the theme name. Home can then ask
 * separately for the background and the panel. Each picture has a top
 * and a bottom page. Draw the second immediately below the first and
 * stop at the visible height, even if a few padding rows remain.
 *
 * A NULL result means that picture is missing. Home can clear the screen
 * to white for a missing background and skip a missing panel. Call
 * freeThemeState() after the last frame.
 */
#pragma once

#include "lib/theme.h"

/**
 * @brief Find a usable background and then try its matching menu panel.
 *
 * Initialize after settings are available. Previous images are released
 * first, so finish drawing from them before calling again. A successful
 * result guarantees a background. The optional panel can still be missing.
 *
 * @return 1 if a background loaded, 0 if Home should draw its fallback.
 */
int initThemeState(void);

/**
 * @brief Find the background and both of its pages for Home.
 *
 * Use the returned picture until the theme is freed or reloaded. A result
 * of NULL means Home should draw its ordinary menu on a white background.
 *
 * @return Borrowed picture or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeImage *getHomeBackgroundTexture(void);

/**
 * @brief Find the optional picture that goes behind the menu.
 *
 * Check the panel separately from the background. Start the second part
 * 128 rows below the first and draw its first 62 rows. Drawing all 64
 * could leave a strip of padding visible under the panel.
 *
 * @return Borrowed picture or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeImage *getHomeMenuBackgroundTexture(void);

/**
 * @brief Give back the memory used by both Home pictures.
 *
 * Finish the last graphics frame first. Afterwards the earlier picture
 * addresses must no longer be used and both getters return NULL.
 */
void freeThemeState(void);
