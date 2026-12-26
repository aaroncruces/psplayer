/**
 * @file settings.c
 * @brief Choose which theme folder the player should try at startup.
 *
 * Main calls initSettingsState() once before loading any pictures.
 * A typical settings file contains the line active=default under [theme].
 * The file reader gives us the word default. We check that the word is safe
 * to use as one directory name and keep a copy for the theme loader.
 *
 * This file chooses a name. state/theme.c checks whether it actually
 * contains the pictures we need. Keeping those steps separate lets the
 * player start even if a setting is missing or an image cannot be read.
 * We close each file here. Only the chosen name needs to survive startup.
 */
#include "settings.h"

#include <pspiofilemgr.h>
#include <stdio.h>
#include <string.h>

#include "lib/store.h"

/* The installed file is also the only place we create new settings.
 * The other two paths below let a development build find existing files. */
#define DEFAULT_SETTINGS_PATH "store/settings.ini"

/* The theme loader borrows this array after the search has finished. */
static char activeThemeName[SETTINGS_ACTIVE_THEME_MAX] = DEFAULT_ACTIVE_THEME;

/**
 * @brief Check that the setting names just one folder.
 *
 * A name like blue_2 fits between themes/ and the image filename. A slash
 * would introduce another folder and two dots could point to a parent. Allow
 * only letters, digits, underscores and dashes. If a single character fails,
 * reject the entire name.
 *
 * @param themeName Name from the settings file or NULL if there was no name.
 * @return 1 for a nonempty string of ASCII letters, digits, dashes or
 *         underscores, 0 otherwise.
 */
static int isSafeThemeName(const char *themeName) {
	/* index walks bytes until the terminating zero. Check for a missing or
	 * empty string before accessing its first byte. */
	int index = 0;

	/* Empty or missing names cannot be used as folder names. */
	if (themeName == NULL || themeName[0] == '\0') {
		return 0;
	}

	/* index advances by one accepted byte. A forbidden byte returns
	 * immediately. Reaching the zero terminator means all preceding
	 * characters passed. */
	while (themeName[index] != '\0') {
		/* Each comparison makes a yes or no answer about one character. For
		 * example, '7' is between '0' and '9' so isDigit becomes 1 while the
		 * other three answers are zero. */
		char value = themeName[index];
		int isLower = value >= 'a' && value <= 'z';
		int isUpper = value >= 'A' && value <= 'Z';
		int isDigit = value >= '0' && value <= '9';
		int isAllowedSymbol = value == '_' || value == '-';

		/* The ! signs mean "is not". All four have to be true together to
		 * reject the character. A slash, for example, passes none of the four
		 * allowed tests. */
		if (!isLower && !isUpper && !isDigit && !isAllowedSymbol) {
			/* A single disallowed character invalidates the whole name. Do
			 * not use the valid prefix as a different directory. */
			return 0;
		}

		index++;
	}

	/* Reaching the terminator means every byte passed the name check. */
	return 1;
}

/**
 * @brief Choose a theme in one pass through the settings files.
 *
 * Suppose the installed file says active=../blue. We could read the file,
 * so we must leave it alone. The name contains a slash, so we keep looking
 * for a usable setting. If no other copy supplies one, Home uses default.
 * Only a search that could not open any file calls for a new template.
 */
void initSettingsState(void) {
	/* Try the installed file first. Dividing the size of the whole array
	 * by the size of one path pointer gives three places to look. */
	static const char *const paths[] = {
		DEFAULT_SETTINGS_PATH, "release/store/settings.ini", "src/store/settings.ini"
	};
	const size_t count = sizeof(paths) / sizeof(paths[0]);
	/* Keep a possible name separate until it passes the folder name check.
	 * Even an empty file counts as an existing file we should preserve. */
	char candidate[SETTINGS_ACTIVE_THEME_MAX];
	int opened = 0;
	strcpy(activeThemeName, DEFAULT_ACTIVE_THEME);

	/* Move to the next path after each missing or invalid setting. The
	 * first usable name ends the search before a later copy can replace it. */
	for (size_t i = 0; i < count; ++i) {
		FILE *file = fopen(paths[i], "r");
		/* A failed open gives us nothing to read or close at this path. */
		if (!file) continue;

		opened = 1;
		/* Read from this same file while it is open. The parser copies
		 * the text into candidate, so closing the file cannot erase it. */
		int found = storeReadString(file, "theme", "active", candidate, sizeof(candidate));
		fclose(file);
		/* Check the letters only when we received a complete value. Copy
		 * the approved name before the temporary array goes out of scope. */
		if (found && isSafeThemeName(candidate)) {
			strcpy(activeThemeName, candidate);
			return;
		}
	}

	/* Leave existing files untouched even if all their names failed.
	 * The built-in name is already available to the theme loader. */
	if (opened) return;

	/* First launch. The directory may already exist, so try the file
	 * either way. The octal modes request directory access (0777) and
	 * file read/write access (0666). EXCL with CREAT asks for a new file
	 * only, in case an existing file was impossible to read. */
	sceIoMkdir("store", 0777);
	SceUID file = sceIoOpen(DEFAULT_SETTINGS_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL, 0666);
	/* A negative handle means creation failed. Startup can carry on using
	 * the same default name, even on a read-only Memory Stick. */
	if (file < 0) return;

	/* Adjacent strings form the two lines of settings.ini. Leave the last
	 * zero byte in memory. Even a short write must be followed by a close.
	 * We already have the name, so startup never needs to read it back. */
	static const char settings[] = "[theme]\nactive=" DEFAULT_ACTIVE_THEME "\n";
	sceIoWrite(file, settings, sizeof(settings) - 1);
	sceIoClose(file);
}

/**
 * @brief Return the folder name chosen during startup.
 *
 * This array lives outside any function. Returning the address of its first
 * character is enough to let the theme loader read the name after this call
 * ends. A later initialization can replace the letters at that same address.
 *
 * @return Static string whose contents can change on settings initialization.
 */
const char *getActiveThemeName(void) {
	/* Borrow the shared name buffer. Reinitializing settings overwrites it. */
	return activeThemeName;
}
