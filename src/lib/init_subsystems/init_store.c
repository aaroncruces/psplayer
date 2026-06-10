#include "init_store.h"

#include <stdio.h>

#include <pspiofilemgr.h>

#define DEFAULT_STORE_DIR "store"
#define DEFAULT_SETTINGS_FILE "store/settings.ini"

static const char *settingsPathCandidates[] = {
	"store/settings.ini",
	"release/store/settings.ini",
	"src/store/settings.ini"
};

static const char defaultSettingsText[] =
	"[theme]\n"
	"active=default\n"
	"\n"
	"[audio]\n"
	"volume=80\n"
	"\n"
	"[file_browser]\n"
	"last_path=ms0:/\n";

/*
 * Checks whether a file can be opened for reading.
 */
static int fileExists(const char *path) {
	FILE *file = fopen(path, "r");

	if (file == NULL) {
		return 0;
	}

	fclose(file);
	return 1;
}

/*
 * Writes the default settings.ini content to one path.
 */
static int writeDefaultSettings(const char *path) {
	FILE *file = fopen(path, "w");

	if (file == NULL) {
		return 0;
	}

	if (fputs(defaultSettingsText, file) < 0) {
		fclose(file);
		return 0;
	}

	fclose(file);
	return 1;
}

/*
 * Creates the default runtime store only when no settings file is visible.
 */
int init_store(void) {
	int candidateCount = sizeof(settingsPathCandidates) / sizeof(settingsPathCandidates[0]);

	for (int index = 0; index < candidateCount; index++) {
		if (fileExists(settingsPathCandidates[index])) {
			return 1;
		}
	}

	sceIoMkdir(DEFAULT_STORE_DIR, 0777);
	return writeDefaultSettings(DEFAULT_SETTINGS_FILE);
}
