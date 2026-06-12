#pragma once

#include "lib/theme.h"

#define DEFAULT_THEME_ROOT "themes/default"

/*
 * Loads the current theme's files into memory.
 *
 * Returns 1 when the default theme background is available, or 0 when loading
 * failed. The app can still continue and draw a fallback screen.
 */
int initThemeState(void);

/*
 * Returns the active theme root path.
 */
const char *getThemeRoot(void);

/*
 * Returns the loaded home background texture, or NULL if it is unavailable.
 */
const ThemeTexture *getHomeBackgroundTexture(void);

/*
 * Returns the loaded home menu background texture, or NULL if it is unavailable.
 */
const ThemeTexture *getHomeMenuBackgroundTexture(void);

/*
 * Releases theme files loaded by initThemeState().
 */
void freeThemeState(void);
