# First-run settings and INI parsing

[Function index](README.md)

Start with [initSettingsState](#initsettingsstate). It opens each settings
file at most once and asks [storeReadString](#storereadstring) for the
value of `active` under `[theme]`. The reader copies the name before the
caller closes the file. A name still has to pass the
[folder name check](#issafethemename) before it can become part of a path.

## v0.1 on the PSP

Press L from Now Playing. Two Down presses move from Display to Language.
Try one more. The cursor stays at Language, because the [input function](#settings_screen_update)
accepts only indices 0, 1 and 2. The [renderer](#settings_screen_render)
draws the remaining slots blank to clear the longer list after closing Display.
There are no inactive categories or leftover placeholder strings.

* PPSSPP passed all nine `--settings` launches using the staged EBOOT,
  including delay changes, both languages and all four launch choices.
  The [language test](../003-playback-tests.md#checklanguage) compares
  the third row before and after trying to move past it.
* On the PSP-3000 the USB test opened all three categories. A third Down
  stopped at Language. Selecting Español redrew the rows in Spanish.
  SELECT saved `choice=es` in the isolated test profile.
* The [standalone package](../../README.md#installing-v01) has 32 files.
  The PSP received those and eight personal files, four preference and
  session files and four cover caches. All 40 matched on readback from
  `ms0:/PSP/GAME/TOOLS/YAPMP`. The archive excludes the personal files.
* Standalone listening verdict pending.

## Playback on startup

Press L from Now Playing and open **Playback** with × or Right. In Spanish
the path is **Ajustes → Reproducción → Al iniciar**. Up and Down preview a
choice. Circle or Left cancels. × or Right applies it for the next launch.
The song you are hearing continues. All four options open Now Playing
silently. Press × to hear a selected song.

Suppose you left song 3 at 01:58. That is 60 + 58 = 118 seconds.

| On startup | Value of `startup` under `[playback]` | Next launch |
| --- | --- | --- |
| Restart playlist from the first song | `first` | Song 1 at 00:00, using the saved order. |
| Restart the last song at 00:00 (default) | `beginning` | Song 3 at 00:00. |
| Resume last song where I left off | `saved_time` | Song 3 at 01:58. |
| Open without a playlist | `empty` | No song selected and no Now Playing shortcut. |

[read_startup](#read_startup) treats a missing or unknown value as
`beginning`. [session_scan](../003-now-playing.md#session_scan) skips the
bookmark for `empty`. Otherwise [session_restore](../003-now-playing.md#session_restore)
chooses a row. For a folder with two subfolders the first song is row
2 in C, because rows 0 and 1 are directories. For an edited queue it uses
the first playable entry in the saved copy, even if the original file
changed. If the folder disappeared, the player must not start an unrelated
song from the music root. Finishing the queue clears the selection.

[settings_save_playback](#settings_save_playback) writes `store/playback.ini`
only on normal exit and only for a changed choice. The queue lives in
`store/session.ini`. Change modes without playing and the original 118 seconds
remain available when you choose to resume. Waking from sleep does
not run the startup picker.

**First listener review.** The original short labels depended on the footer.
The listener requested separate options to restart the whole playlist or
only the last song. Each row now explains the action on its own.

**PPSSPP.** The nine Settings launches passed on retry after a debugger
memory read timed out. Song 2 opened at 00:00 and 01:58. Restarting the
playlist selected song 1. An empty launch showed no song. All four kept
the original bookmark unchanged and waited for input. The English and
Spanish rows fit beside Current and Actual.

**PSPLink.** With a private copy of the 75-song queue, restarting the list
showed Lazy Cat at 1/75 with its own cover. The two last-song choices
showed the YOASOBI track at 19/75 with 00:00 or 02:54. Opening without a
playlist left no song and no queue shortcut. The saved M3U8 and the
four albums remained available. Each normal exit saved the changed choice
and the original queue file stayed byte-identical.

**Listener review on PSP-3000.** The four explicit choices were accepted
in the regular build with physical controls. Normal exit saved
`startup=empty` in the listening profile. The next launch will have
no active queue. No standalone XMB installation was tested this time.

## Language

Open the third row, [Language](language.md), to choose System, English
or Español. The picker and Display share the same controls. The Current
marker stays on the last confirmed value until you apply a new one.
In Spanish, look for **Ajustes → Idioma** and **Actual**.

## Return to Now Playing

Press L from Now Playing. **Display** sits immediately below the tabs.
The arrows beside the footer hint show how to move through the list. Right opens
the delay choices. The first launch shows **Current** beside **5 seconds**.
Move Down to **10 seconds**. The blue highlight moves and Current stays
beside 5. Circle cancels. Open Display again and confirm 10 with Cross.
During playback Browse now waits ten idle seconds before the same brief fade.
Pause holds the current tab open until playback resumes.

| Control | Category list | Display |
| --- | --- | --- |
| Up or Down | Move one category | Preview Off, 5, 10, 15, 30 or 60 seconds |
| Right or Cross | Open Display | Apply the highlighted choice and go back |
| Left or Circle | Stay at the root | Cancel and return to the categories |
| L or R | Change tab | Change tab without applying the preview |
| SELECT | Save changes and exit | Save only the applied choice and exit |

v0.1 offers Display, Playback and Language. From Display, press Down twice
to reach Language. Down again leaves the highlight there. Cross opens
a picker on every row. Settings uses the same row images as
Browse. The [footer indicator](../003-now-playing.md#render_art_status)
leaves the buttons and the explanation visible.

```mermaid
flowchart TD
    A[Read display.ini] --> B[Applied seconds in memory]
    B --> C[Open Display on that row]
    C --> D[Move the highlight]
    D -->|Back| B
    D -->|Confirm| E[Update the timer immediately]
    E --> F{Changed on normal exit?}
    F -->|Yes| G[Write display.ini once]
    F -->|No| H[Leave the file alone]
```

Follow [the menu input](#settings_screen_update), [the choice lists](#settings_screen_render)
and [the timer](../003-now-playing.md#app_state_idle). Off is stored as
zero. The [reader](#read_delay) accepts the six choices and falls back to
five seconds for a missing or invalid value. The [exit writer](#settings_save_display)
owns `store/display.ini`. It rewrites this small category file only when
needed and never rewrites hand-edited `store/settings.ini` or a bookmark.
A failed write cannot prevent exit. The next launch uses whatever valid
value it can read. The [delay test](../003-playback-tests.md#checksettings)
covers saving, restarting, and cancelling.

```ini
[display]
return_seconds=10
```

## `src/lib/store.c`

### [`skipWhitespace`](../../src/lib/store.c#L34)

For a line starting with two spaces and the word active, start at the first
space. Advancing the pointer twice reaches the letter a. The two spaces are
still in the array. Returning the new address makes the next reader start
after them.

<details>
<summary>Read the full function</summary>

```c
static char *skipWhitespace(char *text) {
	/* Read *text as "the character here". text++ moves to the next one. Stop
	 * on the first ordinary character or the zero that ends a line
	 * consisting entirely of blanks. */
	while (*text == ' ' || *text == '\t') {
		text++;
	}

	/* Return the original string tail so callers can keep editing in-place. */
	return text;
}
```

</details>

### [`trimRight`](../../src/lib/store.c#L56)

Reading a line from a file can bring the newline along with it. Starting at
the last character lets us remove that newline and any spaces immediately
before it. Stop at the first ordinary character so a space in the middle of
a name is left alone.

<details>
<summary>Read the full function</summary>

```c
static void trimRight(char *text) {
	/* strlen counts the characters before the final zero. For "blue" the
	 * count is four but the last letter sits at position three. */
	int length = strlen(text);

	/* Check that at least one character remains before taking one away from
	 * length. Otherwise an empty line would make us look before the start of
	 * the array. */
	while (length > 0) {
		char last = text[length - 1];
		/* The first non-whitespace byte from the right is the last one to
		 * keep. break leaves the rest of the string intact. */
		if (last != ' ' && last != '\t' && last != '\r' && last != '\n') {
			/* This character belongs to the value. Stop before erasing it
			 * or any embedded spaces farther left. */
			break;
		}

		/* Write the end marker over this trailing blank. Subtract one so the
		 * next turn inspects the preceding character. */
		text[length - 1] = '\0';
		length--;
	}
}
```

</details>

### [`trim`](../../src/lib/store.c#L92)

Two different things happen to the same array. We step over the spaces at
the front and write an earlier end marker at the back. For the line " blue "
the returned pointer starts at b and the new zero byte follows e. Use the
returned address to see just "blue".

<details>
<summary>Read the full function</summary>

```c
static char *trim(char *text) {
	/* start may point inside text. The caller must use this returned
	 * address because trimming does not move the first meaningful byte. */
	char *start = skipWhitespace(text);

	trimRight(start);
	/* start still points into the original line. Read it before that array
	 * gets reused. */
	return start;
}
```

</details>

### [`storeReadString`](../../src/lib/store.c#L124)

Think of isInSection as the answer to "are we reading [theme] right now?"
Each header changes that answer. While it is true we look for an equals sign
on each ordinary line.

For active=blue, replacing the equals sign with a zero turns the first part
of the array into the string active. The address one place past that zero is
the start of blue. We can compare one and copy the other without allocating
a separate array for each half.

For a bookmark like `path=ms0:/MUSIC/A=B/Song.mp3`, the second equals
sign stays in the name. The temporary line has 1,312 bytes. If a line
would overflow or contains a zero byte, the lookup fails before it can
give the caller a shortened filename.

<details>
<summary>Read the full function</summary>

```c
int storeReadString(
	FILE *file,
	const char *section,
	const char *key,
	char *output,
	size_t outputSize
) {
	/* Keep the stream open for one scan. line is reused for each read.
	 * isInSection stays false until a matching header is seen. */
	char line[STORE_LINE_MAX];
	int isInSection = 0;

	/* Validate the caller-owned buffers before touching them. */
	if (file == NULL || section == NULL || key == NULL || output == NULL || outputSize == 0) {
		return 0;
	}

	/* Default to an empty result so callers never read stale output. */
	output[0] = '\0';

	/* Each pass consumes a whole line. A match, malformed input or
	 * the end of the file finishes the search. The file stays open
	 * so the caller can rewind it to ask for another key. */
	for (;;) {
		/* Read bytes from the buffered stream up to newline or EOF.
		 * A final line without a newline is valid. Keep one byte free
		 * for the zero that makes this array a C string. */
		size_t used = 0;
		int byte;
		while ((byte = fgetc(file)) != EOF && byte != '\n') {
			/* A zero inside a file could hide part of the name. An
			 * oversized line could make its tail look like a new key.
			 * Reject both before using any part of this line. */
			if (!byte || used == sizeof(line) - 1) return 0;
			line[used++] = (char)byte;
		}
		/* An I/O failure may have cut a song name in half. A clean
		 * EOF with no remaining bytes means the key was absent. */
		if (ferror(file) || (byte == EOF && !used)) return 0;
		line[used] = 0;
		char *text = trim(line);
		char *equals;

		/* Ignore blank lines and simple INI comments. */
		if (text[0] == '\0' || text[0] == '#' || text[0] == ';') {
			continue;
		}

		/* Section headers decide whether following keys are interesting. */
		if (text[0] == '[') {
			char *sectionEnd = strchr(text, ']');
			/* An unterminated header ends the previous section. Ignore keys
			 * until a well-formed matching header appears. */
			if (sectionEnd == NULL) {
				isInSection = 0;
				continue;
			}

			/* Turn the closing bracket into a zero and advance one place past the
			 * opening bracket. Now [theme] can be compared to "theme". strcmp
			 * returns zero when the words are equal. */
			*sectionEnd = '\0';
			isInSection = strcmp(trim(text + 1), section) == 0;
			/* Header processing has already updated the search state. Only
			 * a later line can supply a key. */
			continue;
		}

		/* Skip key/value lines until the requested section is active. */
		if (!isInSection) {
			continue;
		}

		/* Without an equals sign there is no value to copy. Continue at the
		 * next read before dereferencing the separator pointer. */
		equals = strchr(text, '=');
		/* A line can contain text but no separator. Skip it before trying
		 * to split the buffer. */
		if (equals == NULL) {
			continue;
		}

		/* Split key and value in-place, then compare the trimmed key. */
		*equals = '\0';
		/* strcmp returns zero for equality. A different key falls through
		 * to the next read, leaving the current section active. */
		if (strcmp(trim(text), key) == 0) {
			/* Skip the separator and remove spaces around the first match.
			 * The resulting address still points inside line. */
			const char *value = trim(equals + 1);
			/* strlen counts four letters in "blue". A four-byte array
			 * leaves no room for the final zero. Reject even an exact
			 * tie so we never select a folder using a shortened name. */
			if (strlen(value) >= outputSize) return 0;

			/* Copy while line is still alive. The caller now has the full
			 * name and can close the file before checking its characters. */
			strcpy(output, value);
			return 1;
		}
	}
}
```

</details>

## `src/state/settings.c`

### [`isSafeThemeName`](../../src/state/settings.c#L176)

A name like blue_2 fits between themes/ and the image filename. A slash
would introduce another folder and two dots could point to a parent. Allow
only letters, digits, underscores and dashes. If a single character fails,
reject the entire name.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`initSettingsState`](../../src/state/settings.c#L223)

Try following a file that says `active=../blue`. Opening it sets `opened`
to one. Reading the text succeeds, but the dots and slash fail the folder
name check. We can still use a valid name from a later location. If none
works, `if (opened) return;` keeps the original file safe and the player
uses `default`. Only a first launch with no readable file reaches creation.

<details>
<summary>Read the full function</summary>

```c
void initSettingsState(void) {
	/* Load before the theme search. Finding a theme can return early
	 * and must never prevent a saved Off or longer delay from applying. */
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
```

</details>

### [`getActiveThemeName`](../../src/state/settings.c#L292)

This array lives outside any function. Returning the address of its first
character is enough to let the theme loader read the name after this call
ends. A later initialization can replace the letters at that same address.

<details>
<summary>Read the full function</summary>

```c
const char *getActiveThemeName(void) {
	/* Borrow the shared name buffer. Reinitializing settings overwrites it. */
	return activeThemeName;
}
```

</details>

### [`read_delay`](../../src/state/settings.c#L106)

Read the decimal text from the display file. A value of 15 matches
the fourth choice. A missing value, 14 or a long string leaves the
five-second default available.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`settings_save_display`](../../src/state/settings.c#L138)

Apply Off and exit. The live value is zero, so a previous value
of five causes one save. Starting with Off and cancelling a preview
produces no write at all. A failed open or close reports zero to
main, which still allows exit.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`settings_screen_update`](../../src/screens/settings_screen.c#L58)

At the root, index 2 means Language. Adding one would give 3, equal to
CATEGORY_COUNT. The strict less-than check rejects the move before any
array access. Inside Display, index 3 is valid because there are six delays.

Suppose the live setting is 5. Enter Display and the cursor starts at
index 1. Down moves it to 2, which means 10. Circle discards that
preview while Cross copies 10 into the timer. Either choice returns to
Display. In Language, the same index 2 means Español. Remembering which
menu is open tells Confirm which choice to apply and which row to return to.

<details>
<summary>Read the full function</summary>

```c
int settings_screen_update(unsigned int action) {
    /* Stop at the last real choice. The root and Language both have
     * three rows today, but adding a translation changes only Language. */
    int count = menu == DELAY_MENU ? SETTINGS_DELAY_COUNT
              : menu == PLAYBACK_MENU ? START_MODE_COUNT
              : menu == LANGUAGE_MENU ? LANGUAGE_COUNT : CATEGORY_COUNT;
    /* Row zero has no predecessor. Never let Up produce index -1. */
    if (action == ACTION_UP && cursor > 0) {
        --cursor;
    } else if (action == ACTION_DOWN && cursor + 1 < count) {
        /* The next row exists, so advancing cannot go beyond the array. */
        ++cursor;
    } else if (menu != ROOT && (action == ACTION_BACK || action == ACTION_CONFIRM)) {
        /* Only confirmation changes a preference. Back leaves all preferences alone. */
        if (action == ACTION_CONFIRM) {
            /* The language rows use the same order as the saved choices. */
            if (menu == LANGUAGE_MENU) language_apply((Language)cursor);
            /* Rows use the same numbers as the four launch modes. */
            else if (menu == PLAYBACK_MENU) app_state.startup = (PlaybackStart)cursor;
            /* A delay row holds an index. Row two means ten seconds. */
            else app_state.return_seconds = settings_delays[cursor];
        }
        /* Return to the category that opened this list, even on cancel. */
        cursor = menu == LANGUAGE_MENU ? LANGUAGE_ROW : menu == PLAYBACK_MENU ? PLAYBACK_ROW : DISPLAY_ROW;
        menu = ROOT;
    } else if (cursor == PLAYBACK_ROW && action == ACTION_CONFIRM) {
        /* The current choice starts highlighted even after cancelling. */
        menu = PLAYBACK_MENU;
        cursor = app_state.startup;
    } else if (cursor == LANGUAGE_ROW && action == ACTION_CONFIRM) {
        /* Show the applied row. System remains distinct from an explicit
         * English or Spanish choice on a console using that language. */
        menu = LANGUAGE_MENU;
        cursor = language_choice;
    } else if (cursor == DISPLAY_ROW && action == ACTION_CONFIRM) {
        /* Only a confirmation at the root reaches this branch. Opening
         * Display starts at Off unless a delay below matches. */
        menu = DELAY_MENU;
        /* Each step compares one delay, ending after the 60-second row. */
        for (int i = 0; i < SETTINGS_DELAY_COUNT; ++i) {
            /* Return immediately once the visible cursor is ready. */
            if (settings_delays[i] == app_state.return_seconds) {
                cursor = i;
                return 1;
            }
        }
    } else {
        /* A boundary or Back at the root does
         * nothing. Leave the previous frame and the playing song alone. */
        return 0;
    }
    /* A move or a change of menu needs one new picture. */
    return 1;
}
```

</details>

### [`settings_screen_render`](../../src/screens/settings_screen.c#L129)

The shared bar chooses the page of list images. Notice the difference
between a highlighted row and the Current label. One follows the cursor
and the other follows the applied language or delay. Even the six-choice list
paints all eight background rows to erase old labels.

<details>
<summary>Read the full function</summary>

```c
void settings_screen_render(void) {
    /* The shared bar selects the Browse page for Settings. If loading
     * fails it clears the screen, leaving plain white for normal rows. */
    int themed = tab_bar_render();
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    unsigned int muted = theme_colors[COLOR_BROWSE_MUTED];
    /* Only a submenu needs a heading. At the root put its 24-pixel
     * background below the eight rows to keep Display next to the tabs. */
    int choosing = menu != ROOT;
    int first_y = choosing ? 51 : 27;
    /* The footer starts at 211 in either layout. */
    if (themed) {
        framebuffer_background(BACKGROUND_BROWSE_FOLDER, 0, choosing ? 27 : 187);
        framebuffer_background(BACKGROUND_BROWSE_FOOTER, 0, 211);
    } else {
        /* Keep the controls visually separate even without a theme. */
        framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    }
    /* The heading identifies the current set of choices. Keep
     * the arrows beside this title or the root's footer hint, so they
     * never overlap a category name or its current value. */
    if (choosing) framebuffer_text(12, 35, menu == DELAY_MENU ? ui.delay_title :
                                   menu == PLAYBACK_MENU ? ui.startup_title : ui.language, ink);
    int arrows_y = choosing ? 39 : 230;
    framebuffer_icon(ICON_UP, 436, arrows_y);
    framebuffer_icon(ICON_DOWN, 456, arrows_y);

    /* Only fetch labels for rows present in the visible list. */
    int count = menu == DELAY_MENU ? SETTINGS_DELAY_COUNT
              : menu == PLAYBACK_MENU ? START_MODE_COUNT
              : menu == LANGUAGE_MENU ? LANGUAGE_COUNT : CATEGORY_COUNT;
    /* Advance 20 pixels per row. Paint all eight slots, even empty ones. */
    for (int i = 0; i < 8; ++i) {
        int y = first_y + i * 20;
        int selected = cursor == i;
        /* Each row uses its own theme image. A solid blue rectangle
         * keeps the selected text readable if the image is missing. */
        if (themed) {
            framebuffer_background(selected ? BACKGROUND_BROWSE_SELECTION : BACKGROUND_BROWSE_NORMAL, 0, y);
        } else if (selected) {
            /* Only the highlight needs a fill over the white fallback. */
            framebuffer_fill_rect(0, y, 480, 20, theme_colors[COLOR_BROWSE_ACCENT]);
        }
        /* Blank rows have no label or corresponding value to read. */
        if (i >= count) continue;
        unsigned int text = selected ? theme_colors[COLOR_BROWSE_SELECTED] : ink;
        unsigned int note = selected ? text : muted;
        /* At the root the row number names the category. Inside a
         * submenu the row describes one possible value for that category. */
        int category = !choosing ? i : menu == DELAY_MENU ? DISPLAY_ROW :
                       menu == PLAYBACK_MENU ? PLAYBACK_ROW : LANGUAGE_ROW;
        const char *value;
        int current;
        /* Even a ten-digit number, space, eight letters and zero fit. */
        char delay[20];
        /* The root shows the live setting. A submenu shows every choice. */
        if (category == DISPLAY_ROW) {
            unsigned int seconds = choosing ? settings_delays[i] : app_state.return_seconds;
            value = ui.off;
            /* Leave zero as Off. Translations are ordinary data for %s,
             * so punctuation in an edited INI cannot change the format. */
            if (seconds) {
                snprintf(delay, sizeof(delay), "%u %s", seconds, ui.seconds);
                value = delay;
            }
            current = seconds == app_state.return_seconds;
        } else if (category == PLAYBACK_ROW) {
            /* The root summarizes the confirmed mode. Inside Playback
             * each row names a choice, even while previewing another. */
            value = startup[choosing ? i : (int)app_state.startup];
            current = i == (int)app_state.startup;
        } else {
            /* Language is the third and last category. Its list always includes the native names English
             * and Español so a listener can recover from a wrong choice. */
            value = languages[choosing ? i : (int)language_choice];
            current = i == (int)language_choice;
        }
        /* Keep the Current marker on the applied row during a preview. */
        if (choosing) {
            framebuffer_text(16, y + 6, value, text);
            /* A highlighted alternative must not claim to be active. */
            if (current) framebuffer_text(416, y + 6, ui.current, note);
        } else {
            /* Playback needs a whole phrase. The dictionary converts each
             * letter to one font byte, so 36 letters take 36 x 7 = 252
             * pixels. Starting at 200 leaves room for a 24-letter category
             * at x=16 and ends before the arrow at 460. Short settings
             * keep their existing column at 375. */
            int value_x = category == PLAYBACK_ROW ? 452 - 7 * (int)strlen(value) : 375;
            framebuffer_text(16, y + 6, categories[i], text);
            framebuffer_text(value_x, y + 6, value, note);
            framebuffer_text(460, y + 6, ui.arrow, text);
        }
    }

    /* Keep hints clear of Art at x = 352. Use the heading's meaning
     * while choosing and the highlighted category at the root. */
    const char *hint = menu == DELAY_MENU ? ui.delay_info
        : menu == PLAYBACK_MENU ? hints[cursor]
        : menu == LANGUAGE_MENU ? ui.system_hint
        : cursor == PLAYBACK_ROW ? ui.startup_title
        : cursor == DISPLAY_ROW ? ui.delay_hint
        : ui.language_hint;
    framebuffer_text(12, 226, hint, ink);
    /* Every row now accepts either key. On the root they open a picker.
     * Inside the picker they apply the highlighted value. */
    framebuffer_icon(ICON_CROSS, 21, 255);
    framebuffer_icon(ICON_RIGHT, 44, 255);
    framebuffer_text(59, 251, choosing ? ui.apply : ui.open, muted);
    /* Back cancels a pending change and has no job at the root. */
    if (choosing) {
        framebuffer_icon(ICON_CIRCLE, 140, 255);
        framebuffer_icon(ICON_LEFT, 163, 255);
        framebuffer_text(178, 251, ui.back, muted);
    }
    framebuffer_icon(ICON_SELECT, 422, 255);
    framebuffer_text(442, 251, ui.exit, muted);
}
```

</details>

### [`read_startup`](../../src/state/settings.c#L58)

Try startup=empty and then startup=empty2. The second name is unknown, so the selected track opens at zero.

<details>
<summary>Read the full function</summary>

```c
static PlaybackStart read_startup(void) {
    FILE *file = fopen(PLAYBACK_PATH, "r");
    /* No file is needed for the default setting. */
    if (!file) return START_BEGINNING;
    char name[16]; /* The longest valid value uses ten bytes plus a zero. */
    int found = storeReadString(file, "playback", "startup", name, sizeof(name));
    fclose(file);
    /* Examine one disk word per row. A missing key skips the loop. */
    for (int i = 0; found && i < START_MODE_COUNT; ++i) {
        /* An exact match is enough. Later choices are distinct. */
        if (!strcmp(name, startup_names[i])) return (PlaybackStart)i;
    }
    /* Unknown modes from another version get the same safe default. */
    return START_BEGINNING;
}
```

</details>

### [`settings_save_playback`](../../src/state/settings.c#L82)

Choose Open without a playlist and then restart the last song instead before exit. The comparison skips the write. Leave the empty option confirmed instead and only playback.ini changes.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`checkStartup`](../../tests/ppsspp-navigation.mjs#L1859)

The same 118-second bookmark is reused across four launches. A quiet visit to change the preference must leave that clock intact.

<details>
<summary>Read the full function</summary>

```js
async function checkStartup() {
    const mode = process.argv[3];
    const store = process.argv[2] + '/store/';
    const file = store + 'playback.ini';
    const before = readFileSync(store + 'session.ini', 'utf8');
    assert.match(before, /seconds=118/);
    const states = {
        'settings-begin': ['b291febb485b2566d6795b9936e8d5e0898cd7ec65cdcae55dd27c58ae6516a2', 'empty', ['down','down']],
        'settings-empty': [emptyPlayer, 'saved_time', ['up']],
        'settings-time': ['858936f028639b5c89736cd39e1078745520f991af6fa5465a4160e4d2a644c1', 'first', ['up', 'up']],
        'settings-first': ['3d5f0e405c0a47008f38c3506e7b207691d75a70ee75050f9edfbdbf6dd43dbf', 'beginning', ['down']],
    };
    const [expected, choice, steps] = states[mode];
    await capture(mode, expected);
    for (const key of ['ltrigger', 'down', 'cross', ...steps, 'cross']) await press(key);
    // After confirmation, the full phrase must also fit on the root row.
    const applied = {
        first: '02ab533499a3e8b6cb67e3449754f04ca82b9920fedb72436d11d13bd04c0103',
        beginning: 'cc8790970ee52268a9811309b1a755ed7af5c835977e28b1866aef71d14c2c92',
        saved_time: 'e67faf949e54165cb127f93efcfc431a0f2c89bc1ea2f8032f0dd835d6a4dea3',
        empty: 'd48543a3dfc4fbb203d21b012fe3b06182cf3d458702f0f682d49c9b6bdf1b2a',
    };
    await capture('applied-' + choice, applied[choice]);
    assert.equal(outputs().length, 0);
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(file, 'utf8'), '[playback]\nstartup=' + choice + '\n');
    assert.equal(readFileSync(store + 'session.ini', 'utf8'), before);
    console.log('PASS', mode, 'to', choice);
}
```

</details>
