#include "theme.h"

#include <stdio.h>
#include <string.h>

#include "settings.h"

#define HOME_BACKGROUND_PATH "images/backgrounds/home_512x512.rgba8888"
#define HOME_BACKGROUND_WIDTH 512
#define HOME_BACKGROUND_HEIGHT 512
#define HOME_BACKGROUND_STRIDE 512

static char currentThemeRoot[THEME_PATH_MAX] = DEFAULT_THEME_ROOT;
static ThemeTexture homeBackgroundTexture = { 0, 0, 0, 0 };
static int isHomeBackgroundLoaded = 0;

/*
 * Tries to load the home background from one theme root.
 *
 * This keeps initThemeState() simple while still allowing PPSSPP and later
 * PSPLink to use different working directories.
 */
static int loadHomeBackgroundFromRoot(const char *themeRoot) {
	char path[THEME_PATH_MAX];

	if (!themeBuildPath(themeRoot, HOME_BACKGROUND_PATH, path, sizeof(path))) {
		return 0;
	}

	return themeLoadRgba8888Texture(
		path,
		HOME_BACKGROUND_WIDTH,
		HOME_BACKGROUND_HEIGHT,
		HOME_BACKGROUND_STRIDE,
		&homeBackgroundTexture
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

	if (prefix == NULL || themeName == NULL || output == NULL || outputSize <= 0) {
		return 0;
	}

	if (prefix[0] == '\0') {
		written = snprintf(output, outputSize, "themes/%s", themeName);
	} else {
		written = snprintf(output, outputSize, "%s/themes/%s", prefix, themeName);
	}

	if (written < 0 || written >= outputSize) {
		output[0] = '\0';
		return 0;
	}

	return 1;
}

/*
 * Loads the default theme files used by the current screens.
 *
 * For now the only theme asset is the home background. More files can be added
 * here one at a time as screens start needing them.
 */
int initThemeState(void) {
	const char *themeName = getActiveThemeName();
	const char *prefixCandidates[] = { "", "release", "src" };
	int candidateCount = sizeof(prefixCandidates) / sizeof(prefixCandidates[0]);

	freeThemeState();
	strcpy(currentThemeRoot, DEFAULT_THEME_ROOT);

	for (int index = 0; index < candidateCount; index++) {
		char candidateRoot[THEME_PATH_MAX];

		if (!buildThemeRoot(prefixCandidates[index], themeName, candidateRoot, sizeof(candidateRoot))) {
			continue;
		}

		if (loadHomeBackgroundFromRoot(candidateRoot)) {
			strcpy(currentThemeRoot, candidateRoot);
			isHomeBackgroundLoaded = 1;
			return 1;
		}
	}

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
	if (!isHomeBackgroundLoaded) {
		return NULL;
	}

	return &homeBackgroundTexture;
}

/*
 * Releases loaded theme memory.
 */
void freeThemeState(void) {
	themeFreeTexture(&homeBackgroundTexture);
	isHomeBackgroundLoaded = 0;
}
