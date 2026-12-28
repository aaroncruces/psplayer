# First-run settings and INI parsing

[Function index](README.md)

Start with [initSettingsState](#initsettingsstate). It opens each settings
file at most once and asks [storeReadString](#storereadstring) for the
value of `active` under `[theme]`. The reader copies the name before the
caller closes the file. A name still has to pass the
[folder name check](#issafethemename) before it can become part of a path.

## Language

Open the fifth row, [Language](language.md), to choose System, English
or Español. The picker and Display share the same controls. The Current
marker stays on the last confirmed value until you apply a new one.
In Spanish, look for **Ajustes → Idioma** and **Actual**.

## Return to Now Playing

Press L from Now Playing. **Display** sits immediately below the tabs.
The arrows beside the footer hint show how to move through the list. Right opens
the delay choices. The first launch shows **Current** beside **5 seconds**.
Move Down to **10 seconds**. The blue highlight moves and Current stays
beside 5. Circle cancels. Open Display again and confirm 10 with Cross.
A visit to Browse now lasts ten idle seconds before the same brief fade.

| Control | Category list | Display |
| --- | --- | --- |
| Up or Down | Move one category | Preview Off, 5, 10, 15, 30 or 60 seconds |
| Right or Cross | Open Display | Apply the highlighted choice and go back |
| Left or Circle | Stay at the root | Cancel and return to the categories |
| L or R | Change tab | Change tab without applying the preview |
| SELECT | Save changes and exit | Save only the applied choice and exit |

Playback, Controls and Library show **Coming soon**. The cursor can visit
them but they have no actions. Settings uses the same row images as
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

Follow [the menu input](#settings_screen_update), [the two lists](#settings_screen_render)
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

### [`isSafeThemeName`](../../src/state/settings.c#L113)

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

### [`initSettingsState`](../../src/state/settings.c#L160)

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

### [`getActiveThemeName`](../../src/state/settings.c#L228)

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

### [`read_delay`](../../src/state/settings.c#L43)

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

### [`settings_save_display`](../../src/state/settings.c#L75)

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

### [`settings_screen_update`](../../src/screens/settings_screen.c#L43)

Suppose the live setting is 5. Enter Display and the cursor starts at
index 1. Down moves it to 2, which means 10. Circle discards that
preview while Cross copies 10 into the timer. Either choice returns to
Display. In Language, the same index 2 means Español. Remembering which
menu is open tells Confirm which choice to apply and which row to return to.

<details>
<summary>Read the full function</summary>

```c
int settings_screen_update(unsigned int action) {
    /* Up and Down stop at the ends. The three language rows, six delays
     * and five categories each have a different last row. */
    int count = menu == DELAY_MENU ? SETTINGS_DELAY_COUNT
              : menu == LANGUAGE_MENU ? LANGUAGE_COUNT : CATEGORY_COUNT;
    /* Row zero has no predecessor. Never let Up produce index -1. */
    if (action == ACTION_UP && cursor > 0) {
        --cursor;
    } else if (action == ACTION_DOWN && cursor + 1 < count) {
        /* The next row exists, so advancing cannot go beyond the array. */
        ++cursor;
    } else if (menu != ROOT && (action == ACTION_BACK || action == ACTION_CONFIRM)) {
        /* Only confirmation changes a preference. Back skips both assignments. */
        if (action == ACTION_CONFIRM) {
            /* The language rows use the same order as the saved choices. */
            if (menu == LANGUAGE_MENU) language_apply((Language)cursor);
            /* A delay row holds an index. Row two means ten seconds. */
            else app_state.return_seconds = settings_delays[cursor];
        }
        /* Return to the category that opened this list, even on cancel. */
        cursor = menu == LANGUAGE_MENU ? LANGUAGE_ROW : DISPLAY_ROW;
        menu = ROOT;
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
        /* A boundary, a reserved category or Back at the root does
         * nothing. Leave the previous frame and the playing song alone. */
        return 0;
    }
    /* A move or a change of menu needs one new picture. */
    return 1;
}
```

</details>

### [`settings_screen_render`](../../src/screens/settings_screen.c#L107)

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
    if (choosing) framebuffer_text(12, 35, menu == DELAY_MENU ? ui.delay_title : ui.language, ink);
    int arrows_y = choosing ? 39 : 230;
    framebuffer_icon(ICON_UP, 436, arrows_y);
    framebuffer_icon(ICON_DOWN, 456, arrows_y);

    /* Only fetch labels for rows present in the visible list. */
    int count = menu == DELAY_MENU ? SETTINGS_DELAY_COUNT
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
        int category = !choosing ? i : menu == DELAY_MENU ? DISPLAY_ROW : LANGUAGE_ROW;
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
        } else if (category == LANGUAGE_ROW) {
            /* The language list always includes the native names English
             * and Español so a listener can recover from a wrong choice. */
            value = languages[choosing ? i : (int)language_choice];
            current = i == (int)language_choice;
        } else {
            /* Reserved categories appear only at the root. They have
             * no opening arrow or Current marker. Finish this row now. */
            framebuffer_text(16, y + 6, categories[i], text);
            framebuffer_text(388, y + 6, ui.coming_soon, note);
            continue;
        }
        /* Keep the Current marker on the applied row during a preview. */
        if (choosing) {
            framebuffer_text(16, y + 6, value, text);
            /* A highlighted alternative must not claim to be active. */
            if (current) framebuffer_text(416, y + 6, ui.current, note);
        } else {
            /* Up to eleven cells from x=375 end at 452 before the arrow. */
            framebuffer_text(16, y + 6, categories[i], text);
            framebuffer_text(375, y + 6, value, note);
            framebuffer_text(460, y + 6, ui.arrow, text);
        }
    }

    /* Keep hints clear of Art at x = 352. Use the heading's meaning
     * while choosing and the highlighted category at the root. */
    const char *hint = menu == DELAY_MENU ? ui.delay_info
        : menu == LANGUAGE_MENU ? ui.system_hint
        : cursor == DISPLAY_ROW ? ui.delay_hint
        : cursor == LANGUAGE_ROW ? ui.language_hint : ui.reserved;
    framebuffer_text(12, 226, hint, ink);
    /* Only show actions that work on this row. */
    if (choosing || cursor == DISPLAY_ROW || cursor == LANGUAGE_ROW) {
        framebuffer_icon(ICON_CROSS, 21, 255);
        framebuffer_icon(ICON_RIGHT, 44, 255);
        framebuffer_text(59, 251, choosing ? ui.apply : ui.open, muted);
    }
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
