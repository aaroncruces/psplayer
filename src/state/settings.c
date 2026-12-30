/**
 * @file settings.c
 * @brief Remember how Browse returns and what Now Playing opens on launch.
 *
 * HOLD has two independent choices. A bad delay still lets a listener
 * disable the sound keys. Main writes both choices together on exit.
 *
 * Suppose you quit one minute into song 3. On launch you can select
 * song 1, song 3 at zero, or no song. Main loads this
 * choice before searching for a bookmark. It saves only a changed choice
 * on exit, independently of the song order and time.
 *
 * Choose 15 seconds in Display. The screen changes the live value in
 * app_state. At exit main compares it with the number read at launch.
 * Only a changed choice needs a write. The next launch accepts the same
 * six choices that the screen offers and defaults to five seconds if
 * the file is missing or incomplete.
 *
 * The worker separately inspects saved files for missing keys and
 * unusable values. If Display says 5x, Settings names display.ini
 * while main keeps its default timer. The check writes nothing.
 *
 * Open Theme while listening. The cursor can visit any folder, but
 * only a complete set of replacement pictures changes settings_theme.
 * Keep the launch row separately so cancelling or switching back costs
 * no write. The names stay in RAM until exit, even during a rebuild.
 *
 * The delay has its own small file so saving it leaves existing themes,
 * comments and hand-edited preferences in settings.ini alone. The older
 * theme name "default" means "classic" in memory, so an older card
 * can use the same folder as a fresh copy. With active=schwarzwalder,
 * main checks its palette before drawing. The worker repeats that
 * check on a rebuild. Main and the worker close their own file handles.
 */
#include "app_state.h"
#include "settings.h"

#include <pspiofilemgr.h>
#include <stdio.h>
#include <errno.h>
#include <strings.h>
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

/* The settings getter lends this name to callers after initialization. */
static char activeThemeName[SETTINGS_ACTIVE_THEME_MAX] = DEFAULT_ACTIVE_THEME;
/* The first row is always usable. A failed optional installation can
 * still appear farther down so the listener can retry after a repair. */
char settings_themes[SETTINGS_THEME_LIMIT][SETTINGS_ACTIVE_THEME_MAX] = {DEFAULT_ACTIVE_THEME};
int settings_theme_count = 1, settings_theme;
static int original_theme; /* Visible row on entry, even after startup fallback. */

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
 * @brief Build a stable list of folders without opening any of their pictures.
 *
 * The order returned by a Memory Stick depends on when files were
 * copied. Insert each name alphabetically after Classic, reserving a
 * place for the current theme even if more than 32 are installed.
 * During startup no worker can yet borrow or change this table.
 * @param current Folder which supplied the initial display.
 */
void settings_list_themes(const char *current) {
    settings_theme_count = 1; /* Row zero already holds Classic. */
    /* Keep an active custom folder visible even if enumeration fails. */
    if (strcmp(current, DEFAULT_ACTIVE_THEME))
        strcpy(settings_themes[settings_theme_count++], current);
    int dir = sceIoDopen("themes");
    /* A failed listing still leaves the active design and Classic. */
    if (dir >= 0) {
        /* Read one directory entry per turn until EOF or the name budget. */
        while (settings_theme_count < SETTINGS_THEME_LIMIT) {
            SceIoDirent item = {0};
            /* An error or EOF leaves no further name to inspect. */
            if (sceIoDread(dir, &item) <= 0) break;
            item.d_name[sizeof(item.d_name) - 1] = 0;
            const char *name = item.d_name; /* Valid until the end of this iteration. */
            /* Ignore loose files, unsafe names, retired aliases and the
             * two folders already inserted. Never shorten a long name. */
            if ((!FIO_S_ISDIR(item.d_stat.st_mode) && !FIO_SO_ISDIR(item.d_stat.st_attr)) ||
                strlen(name) >= SETTINGS_ACTIVE_THEME_MAX || !isSafeThemeName(name) ||
                !strcasecmp(name, "default") || !strcasecmp(name, "temporal") ||
                !strcasecmp(name, DEFAULT_ACTIVE_THEME) || !strcasecmp(name, current)) continue;
            int row = settings_theme_count++;
            /* Slide larger names down one slot until this one fits.
             * Stop at one to leave the required Classic row first. */
            while (row > 1 && strcasecmp(name, settings_themes[row - 1]) < 0) {
                strcpy(settings_themes[row], settings_themes[row - 1]);
                --row;
            }
            strcpy(settings_themes[row], name);
        }
        sceIoDclose(dir);
    }
    settings_theme = 0;
    /* Sorting can move the selected name. Find its final row before
     * recording what counts as an unchanged selection at shutdown. */
    while (settings_theme + 1 < settings_theme_count &&
           strcmp(current, settings_themes[settings_theme])) ++settings_theme;
    original_theme = settings_theme;
}

/**
 * @brief Write the selected folder only after a successful visual change.
 *
 * The file uses the folder name so adding another theme ahead of it
 * cannot change the choice. Store the stable spelling even if the
 * listener picked the theme while the interface was in Spanish.
 * @return One if unchanged or written, zero if storage refused the save.
 */
int settings_save_theme(void) {
    /* Keep even a missing theme's saved preference on an unchanged run. */
    if (settings_theme == original_theme) return 1;
    sceIoMkdir("store", 0777);
    FILE *file = fopen(DEFAULT_SETTINGS_PATH, "w");
    /* A read-only Memory Stick must still let the player exit. */
    if (!file) return 0;
    int written = fprintf(file, "[theme]\nactive=%s\n", settings_themes[settings_theme]);
    /* Check close too, since buffered writes can fail at the last step. */
    if (fclose(file) || written < 0) return 0;
    original_theme = settings_theme;
    return 1; /* A second call now leaves the file alone. */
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
		/* Preserve a safe explicit preference for the theme getter.
		 * Older cards used "default" for the theme now called Classic. */
		if (found && isSafeThemeName(candidate)) {
			/* The initial value already resolves the legacy spelling. */
			if (strcmp(candidate, "default")) strcpy(activeThemeName, candidate);
			return; /* Keep the first readable choice without rewriting the INI. */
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

/* For example, the Display file accepts just one key. HOLD permits
 * either or both keys in any order. Older settings.ini files may also
 * have unused audio and browser sections. Keep their contents intact. */
typedef enum preference {
    THEME_NAME, DELAY, STARTUP, POWER_MS, VOLUME_KEYS, LANGUAGE, EDGES, INK, OVERLAY
} Preference;
typedef struct preference_rule {
    const char *section, *name; /* Both strings live for the entire run. */
    Preference kind; /* Selects the menu values allowed for this key. */
} PreferenceRule;

/**
 * @brief Check one saved word against the corresponding Settings choices.
 *
 * Comparing the exact printed text rejects "5x" as well as "05". The
 * ordinary loader can then keep its usual five-second default without
 * implying that the saved value passed inspection.
 * @param kind Which list of menu options or theme values applies.
 * @param value Trimmed, nonempty text borrowed for this comparison.
 * @return One for a value the player understands, zero for a warning.
 */
static int valid_preference(Preference kind, const char *value) {
    /* These short lists cover every allowed word. A match ends the
     * lookup immediately. The numeric choices below share the menu arrays. */
    switch (kind) {
    case THEME_NAME:
        /* Match the loader's 31-byte limit. A safe folder may still
         * be incomplete, so the separate theme check opens its files. */
        return strlen(value) < SETTINGS_ACTIVE_THEME_MAX && isSafeThemeName(value);
    case VOLUME_KEYS:
        return !strcmp(value, "accept") || !strcmp(value, "ignore");
    case LANGUAGE:
        return !strcmp(value, "system") || !strcmp(value, "en") || !strcmp(value, "es");
    case EDGES:
        return !strcmp(value, "smooth") || !strcmp(value, "sharp") || !strcmp(value, "crisp");
    case OVERLAY:
        /* Menu shadows and HOLD include a final opacity byte. For example
         * 00000080 darkens the screen without hiding the selection. */
        return strlen(value) == 8 && strspn(value, "0123456789abcdefABCDEF") == 8;
    case INK:
        /* All six digits must be present, including leading zeros. */
        return strlen(value) == 6 && strspn(value, "0123456789abcdefABCDEF") == 6;
    case STARTUP:
        /* Try each current disk spelling before rejecting an old mode. */
        for (int i = 0; i < START_MODE_COUNT; ++i) {
            /* One exact word identifies a complete menu choice. */
            if (!strcmp(value, startup_names[i])) return 1;
        }
        return 0; /* The opening song will use the default mode. */
    case DELAY:
    case POWER_MS:
        break; /* Both timers are stored as decimal numbers. */
    }
    const unsigned int *choices = kind == DELAY ? settings_delays : settings_power_ms;
    int count = kind == DELAY ? SETTINGS_DELAY_COUNT : SETTINGS_POWER_COUNT;
    /* Format each permitted number once, stopping at a match or the end. */
    for (int i = 0; i < count; ++i) {
        char text[12]; /* Enough for an unsigned 32-bit value and its final zero. */
        snprintf(text, sizeof(text), "%u", choices[i]);
        /* Whole-string comparison keeps units such as "ms" out of the file. */
        if (!strcmp(value, text)) return 1;
    }
    return 0; /* No menu row represents this number. */
}

/**
 * @brief Inspect a small INI without applying it to the running player.
 *
 * The file worker uses its own buffer, including the section name.
 * Reading whole lines catches a duplicate key that a single lookup
 * would miss. A legacy audio section in settings.ini may contain old
 * volume values, but it cannot supply the active theme name.
 * @param file File at byte zero, closed by the caller.
 * @param rules Allowed section and key pairs for this file.
 * @param count Number of rules, at most 32 for the seen mask.
 * @return One if the explicit overrides are well formed.
 */
static int check_preferences(FILE *file, const PreferenceRule *rules, size_t count) {
    char section[32] = ""; /* An assignment before any header has no owner. */
    unsigned int seen = 0; /* One bit per accepted rule. */
    int legacy = 0; /* Set only for the two retired sections below. */
    /* Each turn consumes one line. EOF can follow its final value directly. */
    for (;;) {
        char line[STORE_LINE_MAX];
        size_t used = 0;
        int ch;
        /* Check every byte before making a C string. A hidden zero could
         * otherwise turn "15 followed by garbage" into a valid 15. */
        while ((ch = fgetc(file)) != EOF && ch != '\n') {
            /* Reject a broken line as a unit. The caller closes the file. */
            if (!ch || used + 1 >= sizeof(line)) return 0;
            line[used++] = (char)ch;
        }
        /* A copied file containing no assignments may be a truncated
         * transfer. A single edge preference or color still suffices
         * for Classic because all omitted colors have built-in values. */
        if (ch == EOF && !used) return !ferror(file) && seen;
        line[used] = 0;
        char *text = line + strspn(line, " \t\r");
        /* Whole-line comments and blank lines cannot supply a key. */
        if (!*text || *text == '#' || *text == ';') continue;
        size_t end = strlen(text);
        /* Remove trailing spaces including the CR of a Windows line ending. */
        while (end && strchr(" \t\r", text[end - 1])) text[--end] = 0;
        /* A section name lasts until the next bracketed line. */
        if (*text == '[') {
            /* At least one character must fit between the two brackets. */
            if (end < 3 || text[end - 1] != ']' || end - 2 >= sizeof(section)) return 0;
            text[end - 1] = 0;
            strcpy(section, text + 1);
            legacy = rules[0].kind == THEME_NAME &&
                     (!strcmp(section, "audio") || !strcmp(section, "file_browser"));
            size_t i = 0;
            /* At least one rule must recognize a current section. */
            while (i < count && strcmp(section, rules[i].section)) ++i;
            /* A misspelled header must not discard an entire group silently. */
            if (i == count && !legacy) return 0;
            continue; /* The value must be on a later line. */
        }
        char *equals = strchr(text, '=');
        /* Only key=value pairs belong inside a section. */
        if (!equals || equals == text) return 0;
        *equals = 0;
        /* Retired options remain readable to older builds and have no effect here. */
        if (legacy) continue;
        char *value = equals + 1;
        value += strspn(value, " \t");
        /* Walk back over spaces between the key and the equals sign. */
        while (equals > text && strchr(" \t", equals[-1])) *--equals = 0;
        size_t i = 0;
        /* Color constants are uppercase in C but the INI reader uses
         * lowercase letters. Accept only names the reader will find. */
        if (!strcmp(section, "colors") && strpbrk(text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ")) return 0;
        /* Compare one rule at a time. Both section and spelling must match. */
        for (; i < count; ++i) {
            /* A key in a different section cannot supply this value. */
            if (strcmp(section, rules[i].section)) continue;
            /* C color names are uppercase, while the INI uses lowercase.
             * Both opaque colors and overlays follow the same spelling rule. */
            int color = rules[i].kind == INK || rules[i].kind == OVERLAY;
            int match = color ? !strcasecmp(text, rules[i].name) :
                                               !strcmp(text, rules[i].name);
            /* Keep this rule number to detect duplicates below. */
            if (match) break;
        }
        /* An absent or duplicated key has no unambiguous interpretation. */
        if (i == count || (seen & (1u << i)) || !valid_preference(rules[i].kind, value)) return 0;
        seen |= 1u << i;
    }
}

/**
 * @brief Check preferences or the required and selected theme definitions.
 *
 * The ordinary startup loader still chooses the live values. This
 * independent pass examines even a second copy of a key after a valid
 * value. It never saves over an error or changes a pending menu edit.
 * Before settings load the requested name is Classic. Afterward a
 * custom theme also needs its own readable theme.ini. A missing
 * file can leave Classic visible without changing the saved name.
 * @param theme Safe folder to check alongside Classic, NULL for preferences.
 * @return First problematic path, valid until the next check, or NULL on success.
 */
const char *settings_check(const char *theme) {
    /* Main checks before the worker starts. Later the worker alone
     * checks folders. Copy any failing path before asking again. */
    static char optionalDefinition[sizeof("themes//theme.ini") + SETTINGS_ACTIVE_THEME_MAX];
    /* The validated name fits in 31 bytes. No folder is needed when
     * inspecting the ordinary preferences. */
    if (theme) snprintf(optionalDefinition, sizeof(optionalDefinition), "themes/%s/theme.ini", theme);
    static const PreferenceRule rules[] = {
        {"theme", "active", THEME_NAME}, {"display", "return_seconds", DELAY},
        {"playback", "startup", STARTUP}, {"hold", "power_ms", POWER_MS},
        {"hold", "volume_keys", VOLUME_KEYS}, {"language", "choice", LANGUAGE},
        {"icons", "edges", EDGES},
#define COLOR(name, value, digits) {"colors", #name, digits == 8 ? OVERLAY : INK},
#include "themes/classic/colors.def"
#undef COLOR
    };
    /* Each file owns a contiguous slice above. The shared theme slice extends
     * through all colors, even when a future theme adds another one. */
    static const struct { const char *path; size_t first, count; } files[] = {
        {DEFAULT_SETTINGS_PATH, 0, 1}, {DISPLAY_PATH, 1, 1}, {PLAYBACK_PATH, 2, 1},
        {HOLD_PATH, 3, 2}, {"store/language.ini", 5, 1},
        {"themes/classic/theme.ini", 6, sizeof(rules) / sizeof(*rules) - 6},
        {optionalDefinition, 6, sizeof(rules) / sizeof(*rules) - 6}
    };
    _Static_assert(sizeof(rules) / sizeof(*rules) <= 32, "Check the seen mask width");
    const char *issue = NULL; /* Show the first failure, but inspect every file. */
    /* Rows [0,5) are preferences. Always inspect Classic at row 5 for
     * a theme check. Row 6 checks only the requested alternative. */
    int end = theme ? 6 + (strcmp(theme, DEFAULT_ACTIVE_THEME) != 0) : 5;
    /* Advance one file per turn. Stop before the first unrelated row. */
    for (int i = theme ? 5 : 0; i < end; ++i) {
        FILE *file = fopen(files[i].path, "rb");
        /* No setting needs to be written just to select a default. */
        if (!file && !theme && errno == ENOENT) continue;
        int valid = file && check_preferences(file, rules + files[i].first, files[i].count);
        /* A bad line may have stopped the scan before EOF. */
        if (file) fclose(file);
        /* Keep the earliest actionable filename stable until the next check. */
        if (!valid && !issue) issue = files[i].path;
    }
    return issue; /* NULL means all required data was readable. */
}
