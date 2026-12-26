/**
 * @file
 * @brief Own the two Home textures on the UI thread. Load them at startup so
 *        drawing can borrow pixels without opening files.
 */
#include "theme.h"

#include <stdio.h>

#include "settings.h"

/* These raw files contain no size header. Keep the names and row sizes
 * in sync with the padded assets produced by scripts/runtime_assets.py. */
#define HOME_BACKGROUND_PATH "images/backgrounds/home_screen_background_512x512.rgb565"
#define GENERAL_BACKGROUND_PATH "images/backgrounds/generic_screen_background_512x512.rgb565"
#define HOME_MENU_BACKGROUND_PATH "images/backgrounds/home_menu_background_512x256.rgba4444"
/* Both images have 512 stored pixels per row. The background has
 * twice as many rows as the smaller menu overlay. */
#define HOME_STRIDE 512
#define BACKGROUND_HEIGHT 512
#define MENU_HEIGHT 256

/* A non-NULL pixel buffer signals a successful load. The two records are
 * independent because a working background can lack a menu overlay. */
static ThemeTexture homeBackgroundTexture;
static ThemeTexture homeMenuBackgroundTexture;

/**
 * @brief Resolve and load one fixed Home image during startup.
 * @param root Borrowed directory prefix ending with a slash.
 * @param theme Validated theme name borrowed from settings.
 * @param asset Relative filename including its background directory.
 * @param rows Stored height in pixels, including padding.
 * @param texture Destination owned by this module.
 * @return 1 after a complete read, 0 for a failed path or load.
 */
static int load_home_texture(
	const char *root,
	const char *theme,
	const char *asset,
	int rows,
	ThemeTexture *texture
) {
	/* This 256-byte path is needed only while opening the file.
	 * snprintf excludes the terminator, so equality means truncation. */
	char path[256];
	int length = snprintf(path, sizeof(path), "%s%s/%s", root, theme, asset);
	if (length < 0 || (size_t)length >= sizeof(path)) return 0;

	/* Each slot has a fixed pixel layout. Only the row count varies. */
	return themeLoadTexture(path, HOME_STRIDE, rows, texture);
}

/**
 * @brief Release previous assets and search the runtime, release and source
 *        trees for the selected theme. Load the optional overlay only from
 *        the successful root.
 * @return 1 if a background loaded, 0 if Home should draw its fallback.
 */
int initThemeState(void) {
	/* Search the installed folder first, then the two development trees.
	 * The validated theme name stays alive for the entire search. */
	static const char *const roots[] = {"themes/", "release/themes/", "src/themes/"};
	const char *theme = getActiveThemeName();
	freeThemeState();

	/* Prefer the Home image. Try the generic background in the same
	 * directory before moving on to the next root. */
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i) {
		if (!load_home_texture(roots[i], theme, HOME_BACKGROUND_PATH, BACKGROUND_HEIGHT, &homeBackgroundTexture) &&
		    !load_home_texture(roots[i], theme, GENERAL_BACKGROUND_PATH, BACKGROUND_HEIGHT, &homeBackgroundTexture)) {
			continue;
		}

		/* A missing panel is fine. Never mix files from different roots. */
		load_home_texture(roots[i], theme, HOME_MENU_BACKGROUND_PATH, MENU_HEIGHT, &homeMenuBackgroundTexture);
		return 1;
	}

	/* Home draws its original block letters when every candidate failed. */
	return 0;
}

/**
 * @brief Borrow the Home background without reading the filesystem.
 * @return Read-only record or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeTexture *getHomeBackgroundTexture(void) {
	/* The renderer skips this image if no complete pixel buffer exists. */
	return homeBackgroundTexture.pixels ? &homeBackgroundTexture : NULL;
}

/**
 * @brief Borrow the optional menu overlay without reading the filesystem.
 * @return Read-only record or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeTexture *getHomeMenuBackgroundTexture(void) {
	/* The renderer skips this image if no complete pixel buffer exists. */
	return homeMenuBackgroundTexture.pixels ? &homeMenuBackgroundTexture : NULL;
}

/**
 * @brief Release both images. Their getters then return NULL.
 */
void freeThemeState(void) {
	/* Either load can fail. Releasing an empty record is safe. */
	themeFreeTexture(&homeBackgroundTexture);
	themeFreeTexture(&homeMenuBackgroundTexture);
}
