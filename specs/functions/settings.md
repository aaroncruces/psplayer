# First-run settings and INI parsing

[Function index](README.md)

Start with [initSettingsState](#initsettingsstate). It opens each settings
file at most once and asks [storeReadString](#storereadstring) for the
value of `active` under `[theme]`. The reader copies the name before the
caller closes the file. A name still has to pass the
[folder name check](#issafethemename) before it can become part of a path.

## `src/lib/store.c`

### [`skipWhitespace`](../../src/lib/store.c#L32)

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

### [`trimRight`](../../src/lib/store.c#L54)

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

### [`trim`](../../src/lib/store.c#L90)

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

### [`storeReadString`](../../src/lib/store.c#L122)

Think of isInSection as the answer to "are we reading [theme] right now?"
Each header changes that answer. While it is true we look for an equals sign
on each ordinary line.

For active=blue, replacing the equals sign with a zero turns the first part
of the array into the string active. The address one place past that zero is
the start of blue. We can compare one and copy the other without allocating
a separate array for each half.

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

	/* fgets reads until it finds a newline, fills the available space or
	 * reaches the end. Each successful read replaces line. A very long line
	 * can therefore arrive in pieces. A continue in this loop means read
	 * again. End of file or a read error ends the search. */
	while (fgets(line, sizeof(line), file) != NULL) {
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

	/* No match before the file ended or a read failed. The caller closes
	 * this file and can try the next path. */
	return 0;
}
```

</details>

## `src/state/settings.c`

### [`isSafeThemeName`](../../src/state/settings.c#L42)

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

### [`initSettingsState`](../../src/state/settings.c#L89)

Try following a file that says `active=../blue`. Opening it sets `opened`
to one. Reading the text succeeds, but the dots and slash fail the folder
name check. We can still use a valid name from a later location. If none
works, `if (opened) return;` keeps the original file safe and the player
uses `default`. Only a first launch with no readable file reaches creation.

<details>
<summary>Read the full function</summary>

```c
void initSettingsState(void) {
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

### [`getActiveThemeName`](../../src/state/settings.c#L153)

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
