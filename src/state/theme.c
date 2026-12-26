/**
 * @file theme.c
 * @brief Choose the pictures for Home and remember where their visible parts
 *        are.
 *
 * There are two theme.c files. This one decides which files to try for the
 * chosen theme and owns the pictures until shutdown. lib/theme.c knows how
 * to read the bytes for any one of them. The screen itself only asks us for
 * the finished pictures. Each picture keeps two pages in one allocation.
 *
 * Start at initThemeState(). A Home picture is preferred, with the generic
 * background as a second choice. A menu panel can sit on top. The background
 * is enough to use a theme even if its panel is missing.
 */
#include "theme.h"

#include <stdio.h>

#include "settings.h"

/* These raw files contain no size header. Keep the names and row sizes
 * in sync with the padded assets produced by scripts/runtime_assets.py. */
#define HOME_BACKGROUND_PATH "images/backgrounds/home_screen_background_512x512.rgb565"
#define GENERAL_BACKGROUND_PATH "images/backgrounds/generic_screen_background_512x512.rgb565"
#define HOME_MENU_BACKGROUND_PATH "images/backgrounds/home_menu_background_512x256.rgba4444"
/* The file has 512 columns and 512 rows. The LCD needs the first
 * 480 columns of 272 rows. Keeping 256 + 16 rows lets the graphics chip
 * draw both parts directly. Unspecified fields start at zero, including
 * the two pixel addresses. The loader fills them together. */
static ThemeImage background = {
	.top = {NULL, 512, 256, TEXTURE_RGB565},
	.bottom = {.height = 16},
	.width = 480, .height = 272
};

/* The translucent panel uses the same 512-column row length. Of its 256
 * file rows, keep 128 + 64. Draw 128 + 62 so the last two padding rows
 * never cover the background. The lower page inherits the top format. */
static ThemeImage panel = {
	.top = {NULL, 512, 128, TEXTURE_RGBA4444},
	.bottom = {.height = 64},
	.width = 320, .height = 190
};

/**
 * @brief Build a path to one picture and ask the file loader to read it.
 *
 * There are three pieces to the path. For the default theme the root might
 * be themes/, the folder name default, and the rest images/backgrounds/... .
 * Joining them gives the file to open. Only the picture needs to live beyond
 * this call, so the path can be a local array.
 *
 * @param root Borrowed directory prefix ending with a slash.
 * @param theme Validated theme name borrowed from settings.
 * @param asset Relative filename including its background directory.
 * @param texture Destination owned by this module.
 * @return 1 after a complete read, 0 for a failed path or load.
 */
static int load_home_texture(
	const char *root,
	const char *theme,
	const char *asset,
	ThemeImage *texture
) {
	/* This 256-byte path is needed only while opening the file.
	 * snprintf excludes the terminator, so equality means truncation. */
	char path[256];
	int length = snprintf(path, sizeof(path), "%s%s/%s", root, theme, asset);
	/* A negative count signals a formatting failure. A count reaching the
	 * capacity indicates a truncated path. Neither identifies the intended
	 * file. */
	if (length < 0 || (size_t)length >= sizeof(path)) return 0;

	/* Only the text of the path is temporary. themeLoadTexture reads the
	 * useful rows once and keeps both page addresses in the image. */
	return themeLoadTexture(path, texture);
}

/**
 * @brief Find a usable background and then try its matching menu panel.
 *
 * Try the installed location before the two development locations. At each
 * location try Home first. The && operator only evaluates its right side
 * when the left side is true, so the generic file is opened only if the Home
 * file failed. If both failed, continue moves on to the next location.
 *
 * Once a background works, stick to that location for the panel too. A
 * missing panel should never bring in pieces of a different copy of the
 * theme.
 *
 * @return 1 if a background loaded, 0 if Home should draw its fallback.
 */
int initThemeState(void) {
	/* Search the installed folder first, then the two development trees.
	 * The validated theme name stays alive for the entire search. */
	static const char *const roots[] = {"themes/", "release/themes/", "src/themes/"};
	const char *theme = getActiveThemeName();
	freeThemeState();

	/* Prefer the Home image. Try the generic background in the same
	 * directory before moving on to the next root.
	 * sizeof counts bytes here. Dividing by the size of one pointer gives
	 * the number of roots. Increment i only when this root lacks both
	 * backgrounds. */
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i) {
		/* The second half of && runs only if the first load failed. Two
		 * failures mean the next root gets a turn. */
		if (!load_home_texture(roots[i], theme, HOME_BACKGROUND_PATH, &background) &&
		    !load_home_texture(roots[i], theme, GENERAL_BACKGROUND_PATH, &background)) {
			continue;
		}

		/* A missing panel is fine. Never mix files from different roots. */
		load_home_texture(roots[i], theme, HOME_MENU_BACKGROUND_PATH, &panel);
		/* Keep this background even if its optional overlay was absent.
		 * End the search before a later root can replace it. */
		return 1;
	}

	/* No background loaded. Home can still draw the whole menu on white. */
	return 0;
}

/**
 * @brief Find the background and both of its pages for Home.
 *
 * The dimensions exist even when loading fails. The loader sets both
 * addresses together, so checking the first tells us if the whole image
 * is ready. NULL tells Home to clear the screen to white under the menu.
 *
 * @return Read-only record or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeImage *getHomeBackgroundTexture(void) {
	/* Only a successful load gives the top page an address. */
	return background.top.pixels ? &background : NULL;
}

/**
 * @brief Find the optional picture that goes behind the menu.
 *
 * The background can load on its own, so its presence tells us nothing about
 * the panel. Look at the panel's own pixels. If they are absent there is no
 * rectangle to draw and the background remains visible.
 *
 * @return Read-only record or NULL if unavailable. Stop using the record and
 *         its pixels before reloading or freeing the theme.
 */
const ThemeImage *getHomeMenuBackgroundTexture(void) {
	/* Only a successful load gives the top page an address. */
	return panel.top.pixels ? &panel : NULL;
}

/**
 * @brief Give back the memory used by both Home pictures.
 *
 * A partial load may have left one picture empty. The lower-level free
 * function accepts that case and clears any address it releases. That lets
 * this cleanup use the same two calls after a successful or a failed load.
 */
void freeThemeState(void) {
	/* Either load can fail. Releasing an empty record is safe. */
	themeFreeTexture(&background);
	themeFreeTexture(&panel);
}
