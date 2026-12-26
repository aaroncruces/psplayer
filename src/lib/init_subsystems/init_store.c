/**
 * @file
 * @brief Check for existing settings before writing first-run defaults. The
 *        settings module reads the chosen file separately.
 */
#include "init_store.h"

#include <stdio.h>

#include <pspiofilemgr.h>

/* Use these relative paths only for creation beside the application. The
 * other candidates below are read-only probes. */
#define DEFAULT_STORE_DIR "store"
#define DEFAULT_SETTINGS_FILE "store/settings.ini"

/* Check the installed location first, then development trees in the same
 * order as the settings loader. */
static const char *settingsPathCandidates[] = {
	"store/settings.ini",
	"release/store/settings.ini",
	"src/store/settings.ini"
};

/* The theme is the only setting read by the current player. Adjacent
 * literals form one terminated string, matching the installed template. */
static const char defaultSettingsText[] = "[theme]\n" "active=default\n";

/**
 * @brief Probe a candidate by opening it for reading.
 * @param path Borrowed, zero-terminated settings file path.
 * @return 1 if readable, 0 for any open failure, including missing files.
 */
static int fileExists(const char *path) {
	/* Opening for read is enough to prove the settings file is visible. */
	FILE *file = fopen(path, "r");

	/* An open failure only means unreadable. Let the caller try another
	 * candidate before creating defaults. */
	if (file == NULL) {
		return 0;
	}

	/* Close immediately; this helper only checks presence. */
	fclose(file);
	return 1;
}

/**
 * @brief Open a file in write mode and write the built-in INI text. Opening
 *        an existing file truncates it.
 * @param path Borrowed, zero-terminated settings file path.
 * @return 1 if open and fputs succeeded, 0 otherwise. Close errors are
 *         ignored.
 */
static int writeDefaultSettings(const char *path) {
	/* Create or replace the runtime default settings file. */
	FILE *file = fopen(path, "w");

	/* No stream was acquired, so failure here needs no close. */
	if (file == NULL) {
		return 0;
	}

	/* A negative fputs result means the write failed. The open stream still
	 * belongs to this function on both paths. */
	if (fputs(defaultSettingsText, file) < 0) {
		fclose(file);
		return 0;
	}

	/* Request a flush on close. This return value reports success of fputs
	 * only, since the close result is ignored. */
	fclose(file);
	return 1;
}

/**
 * @brief Preserve the first readable settings file, or try creating
 *        store/settings.ini.
 * @return 1 for a readable candidate or successful default write, 0 on open
 *         or write failure. File contents are checked later.
 */
int init_store(void) {
	/* Divide total array bytes by one pointer's size to count paths. This
	 * works here because the full array is in scope. */
	int candidateCount = sizeof(settingsPathCandidates) / sizeof(settingsPathCandidates[0]);

	/* Preserve whichever settings file is already visible in this runtime. */
	for (int index = 0; index < candidateCount; index++) {
		if (fileExists(settingsPathCandidates[index])) {
			return 1;
		}
	}

	/* The octal mode 0777 requests all permission bits. The directory may
	 * already exist. Try opening the file either way and pass its write
	 * result back to startup. */
	sceIoMkdir(DEFAULT_STORE_DIR, 0777);
	return writeDefaultSettings(DEFAULT_SETTINGS_FILE);
}
