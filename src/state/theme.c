#include "theme.h"

#include <stdio.h>
#include <string.h>

#include "settings.h"

#define HOME_BACKGROUND_PATH "images/backgrounds/home_screen_background_512x512.rgb565"
#define GENERAL_BACKGROUND_PATH "images/backgrounds/generic_screen_background_512x512.rgb565"
#define HOME_MENU_BACKGROUND_PATH "images/backgrounds/home_menu_background_512x256.rgba4444"
#define BACKGROUND_WIDTH 512
#define BACKGROUND_HEIGHT 512
#define BACKGROUND_STRIDE 512
#define HOME_MENU_BACKGROUND_WIDTH 512
#define HOME_MENU_BACKGROUND_HEIGHT 256
#define HOME_MENU_BACKGROUND_STRIDE 512

static char currentThemeRoot[THEME_PATH_MAX] = DEFAULT_THEME_ROOT;
static ThemeTexture homeBackgroundTexture = { 0, 0, 0, 0 };
static ThemeTexture homeMenuBackgroundTexture = { 0, 0, 0, 0 };
static int isHomeBackgroundLoaded = 0;
static int isHomeMenuBackgroundLoaded = 0;

/*
 * Tries to load one background file from one theme root.
 *
 * The caller passes the relative path so screen-specific backgrounds can fall
 * back to shared theme backgrounds without duplicating file loading logic.
 */
static int loadBackgroundFromRoot(const char *themeRoot, const char *backgroundPath) {
	char path[THEME_PATH_MAX];

	/* Build the full file path for this theme root and relative background. */
	if (!themeBuildPath(themeRoot, backgroundPath, path, sizeof(path))) {
		return 0;
	}

	/* Load the raw texture bytes using the format implied by the file extension. */
	return themeLoadTexture(
		path,
		BACKGROUND_WIDTH,
		BACKGROUND_HEIGHT,
		BACKGROUND_STRIDE,
		&homeBackgroundTexture
	);
}

/*
 * Loads the best available home background for one theme root.
 *
 * The home-specific image wins. If it is missing, the general theme background
 * is used as a shared fallback for the screen.
 */
static int loadHomeBackgroundFromRoot(const char *themeRoot) {
	/* Prefer the screen-specific home background when the theme provides one. */
	if (loadBackgroundFromRoot(themeRoot, HOME_BACKGROUND_PATH)) {
		return 1;
	}

	/* Fall back to the general theme background shared by multiple screens. */
	return loadBackgroundFromRoot(themeRoot, GENERAL_BACKGROUND_PATH);
}

/*
 * Tries to load the optional home menu background from one theme root.
 */
static int loadHomeMenuBackgroundFromRoot(const char *themeRoot) {
	char path[THEME_PATH_MAX];

	/* Build the full file path for this theme root and menu texture. */
	if (!themeBuildPath(themeRoot, HOME_MENU_BACKGROUND_PATH, path, sizeof(path))) {
		return 0;
	}

	/* Load the menu texture using the format implied by the file extension. */
	return themeLoadTexture(
		path,
		HOME_MENU_BACKGROUND_WIDTH,
		HOME_MENU_BACKGROUND_HEIGHT,
		HOME_MENU_BACKGROUND_STRIDE,
		&homeMenuBackgroundTexture
	);
}

/*
 * Builds one candidate theme root for a runtime prefix and theme name.
 *
 * An empty prefix produces paths like themes/default. Non-empty prefixes
 * produce fallback paths like release/themes/default for PPSSPP/dev contexts.
 */
static int buildThemeRoot(
	const char *prefix,
	const char *themeName,
	char *output,
	int outputSize
) {
	int written;

	/* Reject invalid inputs before writing into the caller's output buffer. */
	if (prefix == NULL || themeName == NULL || output == NULL || outputSize <= 0) {
		return 0;
	}

	/* Build the root path for either the normal runtime path or a dev prefix. */
	if (prefix[0] == '\0') {
		written = snprintf(output, outputSize, "themes/%s", themeName);
	} else {
		written = snprintf(output, outputSize, "%s/themes/%s", prefix, themeName);
	}

	/* Treat truncated paths as a failure so later file loads do not use junk. */
	if (written < 0 || written >= outputSize) {
		output[0] = '\0';
		return 0;
	}

	/* The candidate root fit safely in the output buffer. */
	return 1;
}

/*
 * Loads the active theme files used by the current screens.
 *
 * The home screen uses its own background when available and falls back to the
 * general theme background if the screen-specific file is missing.
 */
int initThemeState(void) {
	const char *themeName = getActiveThemeName();
	const char *prefixCandidates[] = { "", "release", "src" };
	int candidateCount = sizeof(prefixCandidates) / sizeof(prefixCandidates[0]);

	/* Start from a clean theme state before trying to load new files. */
	freeThemeState();
	strcpy(currentThemeRoot, DEFAULT_THEME_ROOT);

	/* Try each runtime/dev root until one can load the active theme files. */
	for (int index = 0; index < candidateCount; index++) {
		char candidateRoot[THEME_PATH_MAX];

		/* Skip a candidate if its root path cannot be built safely. */
		if (!buildThemeRoot(prefixCandidates[index], themeName, candidateRoot, sizeof(candidateRoot))) {
			continue;
		}

		/* Keep the first candidate that can load the home background texture. */
		if (loadHomeBackgroundFromRoot(candidateRoot)) {
			strcpy(currentThemeRoot, candidateRoot);
			isHomeBackgroundLoaded = 1;
			isHomeMenuBackgroundLoaded = loadHomeMenuBackgroundFromRoot(candidateRoot);
			return 1;
		}
	}

	/* No theme root had a usable background, so screens should draw fallback UI. */
	return 0;
}

/*
 * Returns the root directory for the currently active theme.
 */
const char *getThemeRoot(void) {
	return currentThemeRoot;
}

/*
 * Returns the already loaded home background texture.
 *
 * The pointer stays owned by theme state, so screens should draw from it but
 * must not free or modify it.
 */
const ThemeTexture *getHomeBackgroundTexture(void) {
	/* Report no texture until initThemeState() successfully loads one. */
	if (!isHomeBackgroundLoaded) {
		return NULL;
	}

	/* The loaded texture is owned by theme state and reused by the home screen. */
	return &homeBackgroundTexture;
}

/*
 * Returns the already loaded home menu background texture.
 *
 * The menu background is optional, so screens should simply skip it when this
 * returns NULL.
 */
const ThemeTexture *getHomeMenuBackgroundTexture(void) {
	/* Report no texture until initThemeState() successfully loads one. */
	if (!isHomeMenuBackgroundLoaded) {
		return NULL;
	}

	/* The loaded texture is owned by theme state and reused by the home screen. */
	return &homeMenuBackgroundTexture;
}

/*
 * Releases loaded theme memory.
 */
void freeThemeState(void) {
	/* Free heap pixels and reset the loaded flag together. */
	themeFreeTexture(&homeBackgroundTexture);
	themeFreeTexture(&homeMenuBackgroundTexture);
	isHomeBackgroundLoaded = 0;
	isHomeMenuBackgroundLoaded = 0;
}
