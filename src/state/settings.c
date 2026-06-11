#include "settings.h"

#include <string.h>

#include "lib/store.h"

#define DEFAULT_SETTINGS_PATH "store/settings.ini"

static char activeThemeName[SETTINGS_ACTIVE_THEME_MAX] = DEFAULT_ACTIVE_THEME;
static const char *currentSettingsPath = DEFAULT_SETTINGS_PATH;

static const char *settingsPathCandidates[] = {
	DEFAULT_SETTINGS_PATH,
	"release/store/settings.ini",
	"src/store/settings.ini"
};

/*
 * Restores all setting values to their built-in defaults.
 */
static void resetSettingsToDefaults(void) {
	/* Restore the selected theme to the built-in default. */
	strcpy(activeThemeName, DEFAULT_ACTIVE_THEME);

	/* Reset the path label to the normal runtime settings location. */
	currentSettingsPath = DEFAULT_SETTINGS_PATH;
}

/*
 * Checks that a theme name is safe to use inside a relative path.
 *
 * For now theme names are restricted to letters, numbers, underscores, and
 * dashes. That keeps the settings file from accidentally becoming path logic.
 */
static int isSafeThemeName(const char *themeName) {
	int index = 0;

	/* Empty or missing names cannot be used as folder names. */
	if (themeName == NULL || themeName[0] == '\0') {
		return 0;
	}

	/* Check every byte so the name remains a simple relative folder segment. */
	while (themeName[index] != '\0') {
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

	return 1;
}

/*
 * Tries to load settings from one concrete INI file path.
 */
static int loadSettingsFromPath(const char *path) {
	char loadedThemeName[SETTINGS_ACTIVE_THEME_MAX];

	/* Read only the setting currently needed by app state. */
	if (!storeReadString(path, "theme", "active", loadedThemeName, sizeof(loadedThemeName))) {
		return 0;
	}

	/* Keep invalid theme names from becoming filesystem paths. */
	if (!isSafeThemeName(loadedThemeName)) {
		return 0;
	}

	/* Save the loaded value and remember which file supplied it. */
	strcpy(activeThemeName, loadedThemeName);
	currentSettingsPath = path;
	return 1;
}

/*
 * Loads settings from the first path visible in the current runtime context.
 */
int initSettingsState(void) {
	int candidateCount = sizeof(settingsPathCandidates) / sizeof(settingsPathCandidates[0]);

	/* Defaults stay active if no settings file can be read. */
	resetSettingsToDefaults();

	/* Try runtime/dev settings paths until one loads successfully. */
	for (int index = 0; index < candidateCount; index++) {
		if (loadSettingsFromPath(settingsPathCandidates[index])) {
			return 1;
		}
	}

	/* No file loaded; callers still get safe default settings. */
	return 0;
}

/*
 * Returns the selected theme name.
 */
const char *getActiveThemeName(void) {
	return activeThemeName;
}

/*
 * Returns the path used to load settings.
 */
const char *getSettingsPath(void) {
	return currentSettingsPath;
}

/*
 * Clears loaded settings values.
 */
void freeSettingsState(void) {
	resetSettingsToDefaults();
}
