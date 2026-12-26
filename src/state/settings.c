/**
 * @file
 * @brief Keep the validated theme name in main-thread storage.
 */
#include "settings.h"

#include <string.h>

#include "lib/store.h"

/* Search beside the executable first. */
#define DEFAULT_SETTINGS_PATH "store/settings.ini"

/* A static buffer keeps the validated name alive after initialization. */
static char activeThemeName[SETTINGS_ACTIVE_THEME_MAX] = DEFAULT_ACTIVE_THEME;

/* Probe installed files before the two development locations. The first
 * valid setting wins. */
static const char *settingsPathCandidates[] = {
	DEFAULT_SETTINGS_PATH,
	"release/store/settings.ini",
	"src/store/settings.ini"
};

/**
 * @brief Check that the setting names a single directory component.
 * @param themeName Terminated candidate name or NULL.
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

	/* Check every byte so the name remains a simple relative folder segment. */
	while (themeName[index] != '\0') {
		/* Classify this byte using four ASCII tests. One match suffices, so
		 * reject only when all four flags are false. */
		char value = themeName[index];
		int isLower = value >= 'a' && value <= 'z';
		int isUpper = value >= 'A' && value <= 'Z';
		int isDigit = value >= '0' && value <= '9';
		int isAllowedSymbol = value == '_' || value == '-';

		/* Reject slashes, dots, spaces, and other path-shaping characters. */
		if (!isLower && !isUpper && !isDigit && !isAllowedSymbol) {
			return 0;
		}

		index++;
	}

	/* Reaching the terminator means every byte passed the name check. */
	return 1;
}

/**
 * @brief Validate a candidate before replacing the active theme.
 * @param path Borrowed settings path used only during this read.
 * @return 1 on success, 0 if the setting is missing, oversized or invalid.
 */
static int loadSettingsFromPath(const char *path) {
	/* Validate a temporary candidate so neither a failed read nor an unsafe
	 * name can overwrite the active choice. */
	char loadedThemeName[SETTINGS_ACTIVE_THEME_MAX];

	/* Read only the setting currently needed by app state. */
	if (!storeReadString(path, "theme", "active", loadedThemeName, sizeof(loadedThemeName))) {
		return 0;
	}

	/* Keep invalid theme names from becoming filesystem paths. */
	if (!isSafeThemeName(loadedThemeName)) {
		return 0;
	}

	/* Copy the validated name before the local buffer leaves scope. */
	strcpy(activeThemeName, loadedThemeName);
	return 1;
}

/**
 * @brief Restore defaults, then try the runtime, release and source settings
 *        in order.
 * @return 1 if a valid theme name was loaded, 0 if defaults remain active.
 */
int initSettingsState(void) {
	/* Divide array storage by one element's size to bound the search even
	 * if another candidate is added. */
	int candidateCount = sizeof(settingsPathCandidates) / sizeof(settingsPathCandidates[0]);

	/* Defaults stay active if no settings file can be read. */
	strcpy(activeThemeName, DEFAULT_ACTIVE_THEME);

	/* Try the next location after a missing or malformed setting. Return
	 * immediately on the first valid name. */
	for (int index = 0; index < candidateCount; index++) {
		if (loadSettingsFromPath(settingsPathCandidates[index])) {
			return 1;
		}
	}

	/* No file loaded; callers still get safe default settings. */
	return 0;
}

/**
 * @brief Borrow the current theme directory name.
 * @return Static string whose contents can change on settings initialization.
 */
const char *getActiveThemeName(void) {
	/* Borrow the shared name buffer. Reinitializing settings overwrites it. */
	return activeThemeName;
}
