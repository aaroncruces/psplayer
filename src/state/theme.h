/**
 * @file
 * @brief Own the two Home textures on the UI thread. Load them at startup so
 *        drawing can borrow pixels without opening files.
 */
#pragma once

#include "lib/theme.h"

/**
 * @brief Release previous assets and search the runtime, release and source
 *        trees for the selected theme. Load the optional overlay only from
 *        the successful root.
 * @return 1 if a background loaded, 0 if Home should draw its fallback.
 */
int initThemeState(void);

/**
 * @brief Borrow the Home background without reading the filesystem.
 * @return Read-only record or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeTexture *getHomeBackgroundTexture(void);

/**
 * @brief Borrow the optional menu overlay without reading the filesystem.
 * @return Read-only record or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeTexture *getHomeMenuBackgroundTexture(void);

/**
 * @brief Release both images. Their getters then return NULL.
 */
void freeThemeState(void);
