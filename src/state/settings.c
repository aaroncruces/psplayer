/**
 * @file settings.c
 * @brief Remember how Browse returns and what Now Playing opens on launch.
 *
 * HOLD has two independent choices. A bad delay still lets a listener
 * disable the sound keys. Main writes both choices together on exit.
 *
 * Suppose you quit one minute into song 3. On launch you can select
 * song 1, song 3 at zero, song 3 at 01:00, or no song. Main loads this
 * choice before searching for a bookmark. It saves only a changed choice
 * on exit, independently of the song order and time.
 *
 * Choose 15 seconds in Display. The screen changes the live value in
 * app_state. At exit main compares it with the number read at launch.
 * Only a changed choice needs a write. The next launch accepts the same
 * six choices that the screen offers and defaults to five seconds if
 * the file is missing or incomplete.
 *
 * The delay has its own small file so saving it leaves existing themes,
 * comments and hand-edited preferences in settings.ini alone. The older
 * theme reader keeps a safe name in memory. Classic still supplies the
 * artwork. Main owns both preferences and closes each file here.
 */
#include "app_state.h"
#include "settings.h"

#include <pspiofilemgr.h>
#include <stdio.h>
#include <string.h>

#include "lib/store.h"

/* Keep the numeric value on disk, so changing row order cannot change
 * a saved delay. Zero disables the timer, even on an empty player. */
#define DISPLAY_PATH "store/display.ini"
const unsigned int settings_delays[SETTINGS_DELAY_COUNT] = {
    0, DEFAULT_RETURN_SECONDS, 10, 15, 30, 60
};
/* Main remembers the launch value separately to avoid redundant writes. */
static unsigned int saved_seconds = DEFAULT_RETURN_SECONDS;

/* These stable words survive translation. Only the on-screen text
 * changes when the listener chooses another language. */
#define PLAYBACK_PATH "store/playback.ini"
static const char *const startup_names[START_MODE_COUNT] = {
    [START_FIRST] = "first",
    [START_BEGINNING] = "beginning",
    [START_EMPTY] = "empty"
};
static PlaybackStart original_start; /* Last value known to be on the card. */

/**
 * @brief Choose which parts of the previous session to open.
 *
 * A missing file or a spelling mistake should still bring back the
 * selected track. Accept only a complete known word, so "empty2"
 * cannot hide a queue by accident. No audio starts in this function.
 * @return The stored mode, or the beginning of the selected song.
 */
static PlaybackStart read_startup(void) {
    FILE *file = fopen(PLAYBACK_PATH, "r");
    /* No file is needed for the default setting. */
    if (!file) return START_BEGINNING;
    char name[16]; /* Room for old words as well as the current choices. */
    int found = storeReadString(file, "playback", "startup", name, sizeof(name));
    fclose(file);
    /* Examine one disk word per row. A missing key skips the loop. */
    for (int i = 0; found && i < START_MODE_COUNT; ++i) {
        /* An exact match is enough. Later choices are distinct. */
        if (!strcmp(name, startup_names[i])) return (PlaybackStart)i;
    }
    /* Older saved_time settings now select the last song at 00:00. */
    return START_BEGINNING;
}

/**
 * @brief Save the startup preference once, after the listener exits.
 *
 * Changing from Beginning to Empty and back to Beginning costs no
 * writes. The menu never opens a file as the highlight moves. Keep
 * this file separate so a startup choice cannot erase the bookmark.
 * @return One if unchanged or written successfully, zero on failure.
 */
int settings_save_playback(void) {
    PlaybackStart mode = app_state.startup;
    /* A cancelled preview and an unchanged choice require no card access. */
    if (mode == original_start) return 1;
    sceIoMkdir("store", 0777); /* Already present is harmless. */
    FILE *file = fopen(PLAYBACK_PATH, "w");
    /* A locked card must not prevent shutdown. */
    if (!file) return 0;
    int written = fprintf(file, "[playback]\nstartup=%s\n", startup_names[mode]);
    /* Check close even on failure. Buffered bytes may still be pending. */
    if (fclose(file) || written < 0) return 0;
    original_start = mode;
    return 1;
}

/**
 * @brief Read one of the six delays from the display category.
 *
 * Compare the whole value with each offered number. For example, 10
 * matches the third row. A stray suffix such as 10s fails, and an
 * empty or negative value cannot accidentally turn off the timer.
 *
 * @return The saved number of seconds, or five for an unusable file.
 */
static unsigned int read_delay(void) {
    FILE *file = fopen(DISPLAY_PATH, "r");
    /* First launch is normal. Wait for a change before creating a file. */
    if (!file) return DEFAULT_RETURN_SECONDS;
    /* Two digits and the terminating zero fit even for 60. The reader
     * rejects a longer value before copying it into this local array. */
    char text[3];
    int found = storeReadString(file, "display", "return_seconds", text, sizeof(text));
    fclose(file);
    /* A missing key gives us no text to compare. */
    if (!found) return DEFAULT_RETURN_SECONDS;
    /* Convert each choice to decimal in turn. Stop at the first exact
     * match or fall back after checking all six rows. */
    for (int i = 0; i < SETTINGS_DELAY_COUNT; ++i) {
        char choice[12]; /* Even a full 32-bit number needs at most ten digits. */
        snprintf(choice, sizeof(choice), "%u", settings_delays[i]);
        /* strcmp returns zero when every character matches. */
        if (!strcmp(choice, text)) return settings_delays[i];
    }
    /* An unsupported delay should leave automatic return available. */
    return DEFAULT_RETURN_SECONDS;
}

/**
 * @brief Write a changed timer once, after the listener exits.
 *
 * The selection lives in app_state. Compare it with the launch value
 * so opening Display or cancelling a preview never touches the card.
 * Check close too because the last buffered bytes can fail there.
 *
 * @return 1 for no change or a complete write, 0 on a storage error.
 */
int settings_save_display(void) {
    unsigned int seconds = app_state.return_seconds;
    /* Avoid even opening the file if the chosen value is unchanged. */
    if (seconds == saved_seconds) return 1;
    /* The directory can already exist. fopen tells us whether this
     * particular file is writable. It contains only this preference. */
    sceIoMkdir("store", 0777);
    FILE *file = fopen(DISPLAY_PATH, "w");
    /* A read-only card still allows the player to exit normally. */
    if (!file) return 0;
    int written = fprintf(file, "[display]\nreturn_seconds=%u\n", seconds);
    /* Close first, even if fprintf failed. A failed save is never
     * counted as a successful change to the stored value. */
    if (fclose(file) != 0 || written < 0) return 0;
    saved_seconds = seconds;
    /* Another call with the same value can now skip the write. */
    return 1;
}

/* Store milliseconds, so half a second stays exact in either language. */
#define HOLD_PATH "store/hold.ini"
const unsigned int settings_power_ms[SETTINGS_POWER_COUNT] = {
    0, 500, DEFAULT_POWER_MS, 2000, 3000
};
/* Main keeps the last saved pair for comparison on exit. */
static unsigned int saved_power = DEFAULT_POWER_MS;
static int saved_volume = 1;

/**
 * @brief Restore the two HOLD preferences before the first button read.
 *
 * For example, power_ms=500 accepts a slip after 400 ms. A typo such
 * as 500x leaves the one-second default. Compare whole words so a
 * malformed number cannot silently disable protection.
 */
static void read_hold(void) {
    FILE *file = fopen(HOLD_PATH, "r");
    /* Start each load with independent defaults, even after a retry. */
    saved_power = DEFAULT_POWER_MS;
    saved_volume = 1;
    /* A missing file is normal until the listener changes a choice. */
    if (file) {
        char text[12]; /* Ten decimal digits or a short word and its final zero. */
        /* A missing delay leaves the default and still allows Ignore below. */
        if (storeReadString(file, "hold", "power_ms", text, sizeof(text))) {
            /* Compare one menu value per step until the first match or the end. */
            for (int i = 0; i < SETTINGS_POWER_COUNT; ++i) {
                char number[12];
                snprintf(number, sizeof(number), "%u", settings_power_ms[i]);
                /* An exact match identifies a unique row. Skip later choices. */
                if (!strcmp(text, number)) {
                    saved_power = settings_power_ms[i];
                    break;
                }
            }
        }
        /* A hand-edited file can list the keys in either order. */
        rewind(file);
        /* Only a complete Ignore disables sound buttons. */
        if (storeReadString(file, "hold", "volume_keys", text, sizeof(text)))
            saved_volume = strcmp(text, "ignore") != 0;
        fclose(file);
    }
    /* The power callback reads this one word. Main alone reads the key choice. */
    atomic_store(&app_state.power_ms, saved_power);
    app_state.hold_volume = saved_volume;
}

/**
 * @brief Save both HOLD choices in one small file at normal exit.
 *
 * Changing only the delay still writes the key choice, so a later launch
 * reads the same pair. Opening a picker or undoing a change costs no write.
 * @return One for success or no change, zero on a storage error.
 */
int settings_save_hold(void) {
    unsigned int ms = atomic_load(&app_state.power_ms);
    int volume = app_state.hold_volume;
    /* Leave an unchanged file, including any personal comments, intact. */
    if (ms == saved_power && volume == saved_volume) return 1;
    sceIoMkdir("store", 0777); /* Harmless if another preference created it. */
    FILE *file = fopen(HOLD_PATH, "w");
    /* Other exit saves can still proceed on a failed open. */
    if (!file) return 0;
    int written = fprintf(file, "[hold]\npower_ms=%u\nvolume_keys=%s\n",
                          ms, volume ? "accept" : "ignore");
    /* Flush buffered characters even when the earlier write failed. */
    if (fclose(file) || written < 0) return 0;
    saved_power = ms;
    saved_volume = volume;
    /* A second save can now skip both values. */
    return 1;
}

/* Create theme settings only beside the installed player.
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
 * @brief Restore playback and display preferences before searching for a usable theme name.
 *
 * Suppose the installed file says active=../blue. We could read the file,
 * so we must leave it alone. The name contains a slash, so we keep looking
 * for a usable setting. If no copy supplies one, keep the default name.
 * Only a search that could not open any file calls for a new template.
 */
void initSettingsState(void) {
	/* Load before the theme search. Finding a theme can return early
	 * and must never prevent a saved Off or longer delay from applying. */
	read_hold();
	original_start = app_state.startup = read_startup();
	saved_seconds = read_delay();
	app_state.return_seconds = saved_seconds;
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
