# First-run settings and INI parsing

[Function index](README.md)

Start with [initSettingsState](#initsettingsstate). It opens each settings
file for the listener's preferences and asks [storeReadString](#storereadstring) for the
value of `active` under `[theme]`. The reader copies the name before the
caller closes the file. A name still has to pass the
[folder name check](#issafethemename) before it can become part of a path.

A valid folder name alone cannot select arbitrary files. At startup
[theme_cache_select](../theme-design.md#theme_cache_select) checks
the requested folder before using it. With `active=schwarzwalder`, the
theme check visits both palette files. The preference check still visits
only the five settings files.

## Live Theme picker

[Theme](../theme-design.md#change-the-theme-during-playback) appears below
Force rebuild cache when at least two designs are installed. A selection
changes after the worker has prepared a complete replacement. Only then
does the main thread acknowledge the new choice. The display timer has
its own file, independent of the selected theme.

## Controls and feedback

Open the fifth category, Controls. Right enters Navigation and Left
returns. [The input reader](controls.md#capture_button) accepts a fresh
single press in the prompt before translating any normal command. The
current key cancels. A swap redraws two names in bold. Follow the
[worked example](../controls.md#remapping-buttons) or the
[comparison on entry](#settings_screen_reset_feedback).

The footer uses the current language for the change notice. Confirming
English from Spanish shows **Setting changed** immediately. Pick the
same row again to see the ordinary hint. The notice describes a change
in memory. It does not promise a successful write on a removable card.

## HOLD behavior

Open the fourth row. Right opens either setting and Left cancels a preview.
Confirm a value and the same setting stays highlighted. Left again returns
to HOLD behavior on the main list. These are the same themed rows as Browse.

- **Ignore POWER after HOLD** offers Off, 0.5, 1, 2 or 3 seconds. The default
  gives you one second to reach POWER. [The guard](../hold-guard.md) then
  allows up to three seconds from the first press for the PSP to ask about sleep.
- **Volume and mute during HOLD** starts on Accept. Ignore skips all sound
  key reads by the player. Normal controls return on unlock in either mode.

[Startup](#read_hold) accepts this example in either key order. Main
[saves changes](#settings_save_hold) only when leaving the app normally.

```ini
[hold]
power_ms=1000
volume_keys=accept
```

See the [emulator and PSP results](../hold-guard.md#configurable-hold-checks).
The PSPLink checks used a separate profile from the listening player.

## v0.3 on the PSP

Imagine playing track 3 of an album. Switch to Dark Mode, then press
the PS logo button. Choosing No should return to the same queue.
Choosing Yes should save track 3 and Dark Mode. With the default
startup preference the next launch is silent at 00:00 on track 3.
Use a different song or design if you prefer.

The [launcher title and Information version](../../makefile#L16)
identify v0.3 in the Game menu. The [module label](../../src/main.c#L82)
keeps the name `psplayer` for PSPLink. Only its minor version changes.
The [new installation](../../README.md#installing-v03) starts with
its own store. It reads the same music as v0.2.

Follow the [HOME callback](../playback-review.md#exit_callback) to the
[shutdown request](../playback-review.md#psp_request_exit) and the end
of [main](../003-now-playing.md#main). Once the workers have stopped,
the player writes the queue and changed settings. A forced power-off
can skip this step. This release changes version labels only and keeps
the [known sleep limitation](../003-device-status.md#wake-8--half-a-second-after-each-initialization).

* PPSSPP passed eight settings cases on the first package. The only
  change to the final EBOOT was one byte in the module version. The
  extracted final player passed playback, SELECT, Exit and Back, live
  switching across four themes and restoring the theme in Spanish.
* The PSPLink button build used a private copy of the packaged assets.
  SELECT left playback running. Pause showed 00:07 on track 3, UNDEAD.
  Circle restored the Settings row. Exit saved Dark Mode and the track.
  Reopening showed both at 00:00. START also exited cleanly.
  The track showed a filename, Unknown artist and no duration. Check
  its tags before drawing conclusions about the reader.
* All 422 files read back from `ms0:/PSP/GAME/TOOLS/YAPMP03/` matched
  the extracted ZIP byte for byte. The launcher went on the card last.
  Neither the existing YAPMP folder nor YAPMPWake was changed.
* With PSPLink closed, the listener reported that the standalone test
  worked. This covered cancelling the PS logo prompt, confirming exit
  and reopening to check the saved song and theme. The optional volume
  bar check was not reported separately. Sleep was outside this test.

## v0.2 on the PSP

In [v0.2](../../release/YAPMP-v0.2.zip), press L from Now Playing and
move down three times to reach HOLD. Open it with Confirm. With the
Japanese mapping this is Circle. Cross takes you back to the four
categories, with HOLD still highlighted. On a fresh installation the
default buttons are reversed. The version change updates the module
label in [main.c](../../src/main.c#L67) and the [PSP Information
version](../../makefile#L16). The executable uses the same HOLD and
volume services as the development player.

* PPSSPP passed eight Settings cases and three button layouts with the
  executable from the extracted archive. Both PPSSPP and the PSP-3000
  handled 31 simulated switch glitches without flicker in the recorded
  state, including one after the picture turned black. A fresh R press
  reached Playlist on both.
* PSPLink screenshots showed the Spanish empty player, a one-second
  guard and Aceptar for the sound keys. Circle opened HOLD and Cross
  returned to Ajustes. This replay does not exercise physical sound keys.
* The ZIP has 35 files. The upgrade retained four personal INIs and four
  covers, and supplied the Japanese mapping in the new controls file.
  All 43 files matched on readback. The previous installation was
  upgraded in place. The separate Wake Test folder was removed after
  verification. The [sleep failure](../003-device-status.md#wake-3--restart-from-zero)
  remains open.

## v0.1 on the PSP

The following checks describe the earlier three-row release.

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
* The v0.1 standalone package had 32 files.
  The PSP received those and eight personal files, four preference and
  session files and four cover caches. All 40 matched on readback from
  `ms0:/PSP/GAME/TOOLS/YAPMP`. The archive excludes the personal files.
* Standalone listening verdict pending.

## Playback on startup

Press L from Now Playing and open **Playback** with × or Right. In Spanish
the path is **Ajustes → Reproducción → Al iniciar**. Up and Down preview a
choice. Circle or Left cancels. × or Right applies it for the next launch.
The song you are hearing continues. All three options open Now Playing
silently. Press × to hear a selected song.

Suppose you left song 3 at 01:58. That is 60 + 58 = 118 seconds.

| On startup | Value of `startup` under `[playback]` | Next launch |
| --- | --- | --- |
| Restart playlist from the first song | `first` | Song 1 at 00:00, using the saved order. |
| Restart the last song at 00:00 (default) | `beginning` | Song 3 at 00:00. |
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
`store/session.ini`. An old `saved_time` preference falls back to `beginning`.
An old `seconds=118` entry has no effect. Sleep keeps the selected song,
independently of the startup choice. Playback restarts at zero only if
the song was playing. An ordinary pause still resumes at the same point.

**First listener review.** The original short labels depended on the footer.
The listener requested separate options to restart the whole playlist or
only the last song. Each row now explains the action on its own.

**Previous four-choice version.** The nine Settings launches passed on retry after a debugger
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
| START → Exit → Exit | Save changes and exit | Save only the applied choice and exit |
| SELECT | Unassigned by default | Unassigned by default |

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

### [`isSafeThemeName`](../../src/state/settings.c#L271)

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

### [`initSettingsState`](../../src/state/settings.c#L389)

Try following a file that says `active=../blue`. Opening it sets `opened`
to one. Reading the text succeeds, but the dots and slash fail the folder
name check. We can still use a valid name from a later location. If none
works, `if (opened) return;` keeps the original file safe and the player
uses `classic`. An older file naming `default` also selects Classic in
memory. Only a first launch with no readable file reaches creation.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`getActiveThemeName`](../../src/state/settings.c#L460)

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

### [`read_delay`](../../src/state/settings.c#L121)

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

### [`settings_save_display`](../../src/state/settings.c#L153)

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

### [`settings_screen_update`](../../src/screens/settings_screen.c#L211)

Up on Display selects Exit. No confirmation opens until the listener
presses Confirm or Right. A theme picker uses its own size, so the
same motion reaches the last installed theme inside that picker.

At the root, index 5 opens [Force rebuild cache](../cache-rebuild.md).
It starts on Cancel. Only confirming the second row queues the work.
The screen goes back immediately, so the listener can leave Settings.

At the root, index 4 opens Controls. Only a real button change produces
ACTION_REMAPPED. The old key closes the prompt with ACTION_KEPT. In the
other categories, compare the applied row with the final selection.

Index 2 means Language. Index 3 opens HOLD behavior.
That list has just two rows. Confirm its second row and the next index
zero means Accept. Back moves up one level each time.

Suppose the live setting is 5. Enter Display and the cursor starts at
index 1. Down moves it to 2, which means 10. Circle discards that
preview while Cross copies 10 into the timer. Either choice returns to
Display. In Language, the same index 2 means Español. Remembering which
menu is open tells Confirm which choice to apply and which row to return to.

<details>
<summary>Read the full function</summary>

```c
int settings_screen_update(unsigned int action) {
    /* Rendering uses the same lengths, so Down cannot select a blank row. */
    int count = row_count();
    /* Keep a notification until the listener moves, cancels or confirms.
     * Moving to another row should restore the ordinary help text. */
    int clear_hint = changed || switch_failed;
    changed = switch_failed = 0;
    /* Wrap inside the open category. Moving onto Exit or a different
     * theme only changes the highlight until the listener confirms. */
    if (action == ACTION_UP || action == ACTION_DOWN) {
        cursor = controls_list_row(action, cursor, 0, count);
    } else if (menu == NAV_MENU || menu == PLAYER_MENU) {
        /* The input reader has already handled the next single press.
         * Closing with the old button redraws the list without a notice. */
        if (action == ACTION_REMAPPED || action == ACTION_KEPT) {
            changed = action == ACTION_REMAPPED;
        } else if (action == ACTION_CONFIRM) {
            /* Choose the row before the prompt opens. Key capture takes
             * priority over even a tab switch or menu command until it closes. */
            int base = menu == NAV_MENU ? NAV_CONFIRM : PLAYER_PLAY_PAUSE;
            controls_listen(rows[base + cursor]);
        } else if (action == ACTION_BACK) {
            /* Return to the exact group that opened this action list. */
            cursor = menu == NAV_MENU ? NAV_GROUP : PLAYER_GROUP;
            menu = CONTROLS_MENU;
        } else {
            /* Other commands leave the current button assignment alone. */
            return clear_hint;
        }
    } else if (menu == DESIGN_MENU && action == ACTION_CONFIRM) {
        /* A second tap must not start another read. The applied row
         * already has its own pictures so selecting it is also free. */
        if (switching || cursor == settings_theme) return clear_hint;
        switching = file_worker_theme(cursor);
        switch_failed = !switching; /* Busy reader or no worker available. */
    } else if (menu == CACHE_MENU && (action == ACTION_CONFIRM || action == ACTION_BACK)) {
        /* Row zero is Cancel. Even on the second row, Back must leave
         * the old files alone. Confirming never changes a preference. */
        if (action == ACTION_CONFIRM && cursor == 1) file_worker_rebuild();
        menu = ROOT;
        cursor = CACHE_ROW;
    } else if (menu == CONTROLS_MENU && action == ACTION_CONFIRM) {
        /* Start on the first action. Compare against today's bindings,
         * including anything the listener already edited on another visit. */
        menu = cursor == NAV_GROUP ? NAV_MENU : PLAYER_MENU;
        cursor = 0;
        settings_screen_reset_feedback();
    } else if (menu == HOLD_MENU && action == ACTION_CONFIRM) {
        /* Open the relevant picker at its applied choice. The first
         * sound row means Accept, so a true preference selects zero. */
        if (cursor == SOUND_ROW) {
            menu = SOUND_MENU;
            cursor = !app_state.hold_volume;
        } else {
            /* Look up milliseconds so a file value of 500 selects row 1. */
            menu = POWER_MENU;
            unsigned int ms = atomic_load(&app_state.power_ms);
            cursor = 0;
            /* Stop on the matching delay, keeping the index in bounds. */
            while (cursor + 1 < counts[menu] && settings_power_ms[cursor] != ms)
                ++cursor;
        }
        /* Remember the row selected by the stored HOLD preference. */
        applied = cursor;
    } else if (menu != ROOT && (action == ACTION_BACK || action == ACTION_CONFIRM)) {
        /* Back skips the write, even when leaving the HOLD category itself. */
        if (action == ACTION_CONFIRM) {
            /* Show a confirmation only for a real change of value. */
            changed = cursor != applied;
            /* The picker decides what a row number means. For example
             * row 1 is Ignore in Sound and half a second in POWER. */
            if (menu == POWER_MENU) atomic_store(&app_state.power_ms, settings_power_ms[cursor]);
            /* Only row zero permits any locked sound reads. */
            else if (menu == SOUND_MENU) app_state.hold_volume = cursor == 0;
            /* Load the selected dictionary before drawing the parent. */
            else if (menu == LANGUAGE_MENU) language_apply((Language)cursor);
            /* Launch modes already have the same numbers as their rows. */
            else if (menu == PLAYBACK_MENU) app_state.startup = (PlaybackStart)cursor;
            /* Display uses seconds, so index 2 becomes 10. */
            else app_state.return_seconds = settings_delays[cursor];
        }
        /* A nested choice belongs to HOLD. All other lists belong to
         * the root, where Display (menu 1) corresponds to row zero. */
        if (menu == POWER_MENU || menu == SOUND_MENU) {
            cursor = menu == POWER_MENU ? POWER_ROW : SOUND_ROW;
            menu = HOLD_MENU;
        } else {
            /* Restore the category that opened this list. */
            cursor = menu - 1;
            menu = ROOT;
        }
    } else if (action == ACTION_CONFIRM) {
        /* Leave the current progress message visible on a second press.
         * Do not open another confirmation for the same work. */
        if (cursor == CACHE_ROW && file_worker_cache_status() == CACHE_BUSY) return clear_hint;
        /* Exit follows Theme, or Cache when Classic is the only design.
         * Keep the cursor here so Back from confirmation returns to Exit. */
        if (cursor == count - 1) {
            playlist_menu_exit();
            return 1;
        }
        /* Only the root remains. Its direct choices start at menu 1. */
        menu = cursor + 1;
        /* HOLD opens on its first setting. Each direct picker instead
         * highlights the confirmed value, even after a cancelled preview. */
        if (menu == HOLD_MENU) cursor = POWER_ROW;
        /* A second quick press on the new screen must cancel safely. */
        else if (menu == CACHE_MENU) cursor = 0;
        /* Start beside Current so a quick second tap is harmless. */
        else if (menu == DESIGN_MENU) cursor = settings_theme;
        /* Navigation comes before the dedicated player controls. */
        else if (menu == CONTROLS_MENU) cursor = NAV_GROUP;
        /* The startup choice is independent of the current song. */
        else if (menu == PLAYBACK_MENU) cursor = app_state.startup;
        /* System stays distinct from the language it selected. */
        else if (menu == LANGUAGE_MENU) cursor = language_choice;
        else {
            /* A stored number of seconds belongs to the matching row.
             * Advance only while another choice remains. */
            cursor = 0;
            /* Each step skips one shorter delay. Stop at the saved number. */
            while (cursor + 1 < counts[menu] && settings_delays[cursor] != app_state.return_seconds)
                ++cursor;
        }
        /* A changed cursor alone is a preview until Confirm arrives. */
        applied = cursor;
    } else {
        /* An unused command needs a frame only to clear an old message. */
        return clear_hint;
    }
    /* A move or a change of menu needs one new picture. */
    return 1;
}
```

</details>

### [`settings_screen_render`](../../src/screens/settings_screen.c#L398)

In Navigation, row 11 is the twelfth assignment. Its visible slot is
seven, the last on screen. Subtract seven to find the first displayed
row, four. Changing the highlight keeps each bold name attached to its
action as the rows scroll.

For Theme, the summary passes the applied index to
[theme_label](../theme-design.md#theme_label). The open picker passes
each visible row's index instead. Both show **Dark Mode** for
`dark_mode` even in Spanish. A failed load leaves the old summary intact.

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
    if (choosing) framebuffer_text(12, 35, titles[menu], ink);
    int arrows_y = choosing ? 39 : 230;
    framebuffer_button(NAV_UP, 436, arrows_y);
    framebuffer_button(NAV_DOWN, 456, arrows_y);

    /* Only fetch labels for rows present in the visible list. */
    int count = row_count();
    /* Navigation exceeds eight rows. Slide the first row forward
     * as the cursor moves beyond slot seven, keeping it visible. */
    int binding = menu == NAV_MENU || menu == PLAYER_MENU;
    int base = menu == PLAYER_MENU ? PLAYER_PLAY_PAUSE : NAV_CONFIRM;
    int first = cursor > 7 ? cursor - 7 : 0;
    int picking = choosing && menu != HOLD_MENU && menu != CONTROLS_MENU && !binding;
    /* A count tells the listener that more assignments are below the fold. */
    if (binding) {
        char position[16]; /* At most two two-digit numbers and a slash. */
        snprintf(position, sizeof(position), "%d/%d", cursor + 1, count);
        framebuffer_text(378, 35, position, muted);
    }
    /* Advance 20 pixels per row. Paint all eight slots, even empty ones. */
    for (int slot = 0; slot < 8; ++slot) {
        int i = first + slot; /* Logical row, including any scrolled past. */
        int y = first_y + slot * 20;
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
        /* The final visible row always says Exit, even when its position
         * would normally belong to Theme. It has no setting to display. */
        if (menu == ROOT && i == count - 1) {
            framebuffer_text(16, y + 6, categories[EXIT_ROW], text);
            continue;
        }
        /* Key assignments have a picture in place of a value or arrow. */
        if (binding) {
            ControlRole role = rows[base + i];
            framebuffer_text(16, y + 6, actions[role], text);
            /* A swap changes two rows. Swapping back removes both strokes. */
            if (controls_button(role) != original[role])
                framebuffer_text(17, y + 6, actions[role], text);
            framebuffer_binding(role, 444, y + 10, text);
            continue; /* A binding has no Current marker. */
        }
        /* This is a command, so neither choice gets a Current marker. */
        if (menu == CACHE_MENU) {
            framebuffer_text(16, y + 6, i ? ui.rebuild : ui.cancel, text);
            continue; /* There is no stored value to put in the right column. */
        }
        /* Both commands and control groups lead to a deeper list. */
        if (menu == CONTROLS_MENU || (menu == ROOT && (i == CONTROLS_ROW || i == CACHE_ROW))) {
            framebuffer_text(16, y + 6, choosing ? titles[NAV_MENU + i] : categories[i], text);
            framebuffer_text(460, y + 6, ui.arrow, text);
            /* Keep the filename in the wider footer. The short warning
             * fits to the right of even the longest translated category. */
            if (menu == ROOT && i == CACHE_ROW && file_worker_problem())
                framebuffer_text(452 - 7 * (int)strlen(ui.check_file), y + 6, ui.check_file, note);
            continue; /* No single button summarizes a whole group. */
        }
        /* At the root the row number names the category. Inside a
         * submenu the row describes one possible value for that category. */
        int category = !choosing ? i : menu == DELAY_MENU ? DISPLAY_ROW :
                       menu == PLAYBACK_MENU ? PLAYBACK_ROW :
                       menu == LANGUAGE_MENU ? LANGUAGE_ROW :
                       menu == DESIGN_MENU ? THEME_ROW : HOLD_ROW;
        const char *value;
        int current;
        /* Each row draws one value before the next iteration reuses
         * this space. A 31-letter folder plus zero also fits any delay. */
        char formatted[SETTINGS_ACTIVE_THEME_MAX];
        /* The root shows the live setting. A submenu shows every choice. */
        if (category == DISPLAY_ROW) {
            unsigned int seconds = choosing ? settings_delays[i] : app_state.return_seconds;
            value = ui.off;
            /* Leave zero as Off. Translations are ordinary data for %s,
             * so punctuation in an edited INI cannot change the format. */
            if (seconds) {
                snprintf(formatted, sizeof(formatted), "%u %s", seconds, ui.seconds);
                value = formatted;
            }
            current = seconds == app_state.return_seconds;
        } else if (category == PLAYBACK_ROW) {
            /* The root summarizes the confirmed mode. Inside Playback
             * each row names a choice, even while previewing another. */
            value = startup[choosing ? i : (int)app_state.startup];
            current = i == (int)app_state.startup;
        } else if (category == THEME_ROW) {
            /* Current moves only after every new sheet is installed.
             * The root always summarizes the design the listener sees. */
            theme_label(choosing ? i : settings_theme, formatted);
            value = formatted;
            current = i == settings_theme;
        } else if (category == HOLD_ROW) {
            /* The root has one arrow for two preferences. Inside HOLD
             * show both applied values, then alternatives inside a picker. */
            current = 0;
            /* A single value here would hide the second option. */
            if (menu == ROOT) value = "";
            /* Both the Sound picker and the second HOLD row use Accept or Ignore. */
            else if (menu == SOUND_MENU || (menu == HOLD_MENU && i == SOUND_ROW)) {
                /* Accept lives at row zero, Ignore at row one. */
                value = sound[picking ? i : !app_state.hold_volume];
                current = i == !app_state.hold_volume;
            } else {
                /* Store milliseconds but print seconds. Half a second
                 * uses the dictionary's decimal separator in each language. */
                unsigned int applied = atomic_load(&app_state.power_ms);
                unsigned int ms = picking ? settings_power_ms[i] : applied;
                value = ms ? ui.half_second : ui.off;
                /* Every remaining choice is a whole number of seconds. */
                if (ms >= 1000) {
                    snprintf(formatted, sizeof(formatted), "%u %s", ms / 1000, ui.second_unit);
                    value = formatted;
                }
                current = ms == applied;
            }
        } else {
            /* Language always includes the native names English
             * and Español so a listener can recover from a wrong choice. */
            value = languages[choosing ? i : (int)language_choice];
            current = i == (int)language_choice;
        }
        /* Keep the Current marker on the applied row during a preview. */
        if (picking) {
            framebuffer_text(16, y + 6, value, text);
            /* A highlighted alternative must not claim to be active. */
            if (current) framebuffer_text(416, y + 6, ui.current, note);
        } else {
            /* Playback needs a whole phrase. The dictionary converts each
             * letter to one font byte, so 36 letters take 36 x 7 = 252
             * pixels. Starting at 200 leaves room for a 24-letter category
             * at x=16 and ends before the arrow at 460. Short settings
             * keep their existing column at 375. */
            int value_x = category == PLAYBACK_ROW || category == THEME_ROW ? 452 - 7 * (int)strlen(value) : 375;
            /* The two HOLD rows reuse the titles of their pickers. */
            const char *label = menu == HOLD_MENU ? titles[POWER_MENU + i] : categories[i];
            framebuffer_text(16, y + 6, label, text);
            framebuffer_text(value_x, y + 6, value, note);
            framebuffer_text(460, y + 6, ui.arrow, text);
        }
    }

    /* Keep hints clear of Art at x = 352. Use the heading's meaning
     * while choosing and the highlighted category at the root. */
    /* A manual pass takes priority while busy. Afterward keep the
     * exact source path visible until the user can repair it. */
    CacheStatus status = file_worker_cache_status();
    const char *cache_hint = status == CACHE_BUSY ? ui.cache_busy :
                             file_worker_problem() ? file_worker_problem() :
                             status == CACHE_COMPLETE ? ui.cache_done :
                             status == CACHE_INCOMPLETE ? ui.cache_failed : ui.cache_hint;
    /* Show progress only on Theme. Moving the cursor during a read
     * cannot announce success before the reply reaches main. */
    const char *hint = changed ? ui.setting_changed
        : menu == ROOT && cursor == count - 1 ? ui.exit_hint
        : menu == DESIGN_MENU && switch_failed ? ui.theme_failed
        : menu == DESIGN_MENU || (menu == ROOT && cursor == THEME_ROW)
            ? (switching ? ui.theme_loading : ui.theme_hint)
        : menu == CACHE_MENU ? ui.cache_safe
        : menu == ROOT && cursor == CACHE_ROW ? cache_hint
        : binding ? ui.swap_hint
        : menu == CONTROLS_MENU ? (cursor == NAV_GROUP ? ui.nav_hint : ui.player_hint)
        : menu == ROOT && cursor == CONTROLS_ROW ? ui.controls_hint
        : menu == DELAY_MENU ? ui.delay_info
        : menu == PLAYBACK_MENU ? hints[cursor]
        : menu == LANGUAGE_MENU ? ui.system_hint
        : menu == SOUND_MENU || (menu == HOLD_MENU && cursor == SOUND_ROW) ? ui.sound_hint
        : menu == POWER_MENU || menu == HOLD_MENU ? ui.power_hint
        : cursor == HOLD_ROW ? ui.hold_hint
        : cursor == PLAYBACK_ROW ? ui.startup_title
        : cursor == DISPLAY_ROW ? ui.delay_hint
        : ui.language_hint;
    framebuffer_text(12, 226, hint, ink);
    /* Every row now accepts either key. On the root they open a picker.
     * Inside the picker they apply the highlighted value. */
    framebuffer_button(NAV_CONFIRM, 21, 255);
    framebuffer_button(NAV_OPEN_FOLDER, 44, 255);
    framebuffer_text(59, 251, binding ? ui.bind_action : picking ? ui.apply : ui.open, muted);
    /* Back cancels a pending change and has no job at the root. */
    if (choosing) {
        framebuffer_button(NAV_BACK, 140, 255);
        framebuffer_button(NAV_PARENT, 163, 255);
        framebuffer_text(178, 251, ui.back, muted);
    }
    framebuffer_binding(NAV_CONTEXT, 422, 255, muted);
    framebuffer_text(442, 251, ui.menu, muted);
    /* The modal owns the next button. Keep its action visible over the dimmed list. */
    if (binding && controls_listening()) draw_button_prompt(rows[base + cursor], ink, muted);
}
```

</details>

### [`read_startup`](../../src/state/settings.c#L73)

Try startup=empty and then startup=empty2. The second name is unknown, so the selected track opens at zero.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`settings_save_playback`](../../src/state/settings.c#L97)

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

### [`checkStartup`](../../tests/ppsspp-navigation.mjs#L2167)

A saved queue names song 2 and includes seconds=118. All three startup choices ignore that clock. Visit each choice and verify the selection stays silent and changing preferences leaves the song file alone.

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
        'settings-begin': ['a8adfbc87d7caf022deccf384787e1604483becc007998b912a0da26307f0896', 'empty', ['down']],
        'settings-empty': [emptyPlayer, 'first', ['up', 'up']],
        'settings-first': ['4b0b234fa8012d38dae023a33840173409095710c923004faedfc2326a91f2d9', 'beginning', ['down']],
    };
    const [expected, choice, steps] = states[mode];
    await capture(mode, expected);
    for (const key of ['ltrigger', 'down', 'cross', ...steps, 'cross']) await press(key);
    // After confirmation, the full phrase must also fit on the root row.
    const applied = {
        first: 'a196e965693ef36ccb069acb849deb0c5f15bf11d613deca23584dcdb0b29c7d',
        beginning: '4f5f03b1394d93955419cabcc65724b3e38b168f5268b8497c56ad288bfa057e',
        empty: '19ffefd180ddd047f00c43be39de992f30d7375f6ddc82c4a6750683f6a785ad',
    };
    await capture('applied-' + choice, applied[choice]);
    assert.equal(outputs().length, 0);
    await exitFromMenu();
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(file, 'utf8'), '[playback]\nstartup=' + choice + '\n');
    assert.equal(readFileSync(store + 'session.ini', 'utf8'), before);
    console.log('PASS', mode, 'to', choice);
}
```

</details>

### [`read_hold`](../../src/state/settings.c#L188)

Try putting volume_keys=ignore first and power_ms=500x last. The complete number fails validation. Rewinding lets the reader find Ignore regardless of line order. The result is one second with sound keys ignored.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`settings_save_hold`](../../src/state/settings.c#L228)

Choose 2 seconds, then switch back to 1 before quitting. When the saved pair still matches the live pair, main never opens the file for writing. A failed close keeps the old comparison values.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`settings_screen_reset_feedback`](../../src/screens/settings_screen.c#L188)

Compare current buttons with this small snapshot only while the list is open. A later visit starts with the new assignments in ordinary type. The independent launch snapshot still tells the player to save on exit.

<details>
<summary>Read the full function</summary>

```c
void settings_screen_reset_feedback(void) {
    changed = switch_failed = 0;
    /* A binding list can remain open across a tab change. All other
     * pages have no bold assignments to reset. */
    if (menu == NAV_MENU || menu == PLAYER_MENU) {
        /* Visit each live assignment once, including the other half of a swap. */
        for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) original[i] = controls_button(i);
    }
}
```

</details>

### [`draw_button_prompt`](../../src/screens/settings_screen.c#L355)

The modal has a 28-pixel title, 24-pixel question and 28-pixel footer. Its top is (272 minus 80) divided by two. The current binding in the footer is always a safe way back.

<details>
<summary>Read the full function</summary>

```c
static void draw_button_prompt(ControlRole role, unsigned int ink, unsigned int muted) {
    /* The title begins at (76,96). Follow it with a 24-pixel detail
     * strip and a 28-pixel footer so the three backgrounds touch. */
    /* The whole tab dims first. The smaller shadow starts two pixels
     * to the right and three below the panel. Each theme supplies both
     * the color and opacity for these two layers in its palette. */
    framebuffer_fill_rect(0, 0, 480, 272, theme_colors[COLOR_MENU_DIM]);
    framebuffer_fill_rect(78, 99, 328, 80, theme_colors[COLOR_MENU_SHADOW]);
    /* A missing menu sheet still needs opaque paper behind the text. */
    if (framebuffer_background(BACKGROUND_MENU_HEADER, 76, 96)) {
        framebuffer_background(BACKGROUND_MENU_DETAIL, 76, 124);
        framebuffer_background(BACKGROUND_MENU_FOOTER, 76, 148);
    } else {
        /* Borrow the same fallback colors used for playlist prompts. */
        framebuffer_fill_rect(76, 96, 328, 80, theme_colors[COLOR_PLAYER_EMPTY]);
        framebuffer_fill_rect(76, 96, 328, 2, theme_colors[COLOR_BROWSE_ACCENT]);
    }
    framebuffer_text(90, 107, actions[role], ink);
    framebuffer_text(90, 132, ui.bind_prompt, ink);
    framebuffer_binding(role, 110, 162, muted);
    framebuffer_text(144, 158, ui.bind_keep, muted);
}
```

</details>
