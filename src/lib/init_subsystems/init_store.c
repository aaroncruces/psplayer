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
	/* Opening for read is enough to prove the settings file is visible. */
	FILE *file = fopen(path, "r");

	if (file == NULL) {
		return 0;
	}

	/* Close immediately; this helper only checks presence. */
	fclose(file);
	return 1;
}

/*
 * Writes the default settings.ini content to one path.
 */
static int writeDefaultSettings(const char *path) {
	/* Create or replace the runtime default settings file. */
	FILE *file = fopen(path, "w");

	if (file == NULL) {
		return 0;
	}

	/* Write the whole default INI in one small operation. */
	if (fputs(defaultSettingsText, file) < 0) {
		fclose(file);
		return 0;
	}

	/* Close before reporting success so data is flushed to the filesystem. */
	fclose(file);
	return 1;
}

/*
 * Creates the default runtime store only when no settings file is visible.
 */
int init_store(void) {
	int candidateCount = sizeof(settingsPathCandidates) / sizeof(settingsPathCandidates[0]);

	/* Preserve whichever settings file is already visible in this runtime. */
	for (int index = 0; index < candidateCount; index++) {
		if (fileExists(settingsPathCandidates[index])) {
			return 1;
		}
	}

	/* No settings file exists, so create the default runtime store. */
	sceIoMkdir(DEFAULT_STORE_DIR, 0777);
	return writeDefaultSettings(DEFAULT_SETTINGS_FILE);
}
