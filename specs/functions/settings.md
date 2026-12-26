# First-run settings and INI parsing

[Function index](README.md)

Follow [init_store](#init_store) to see when a file is written. Next,
[initSettingsState](#initsettingsstate) tries candidate paths until
[storeReadString](#storereadstring) returns a usable name. The current reader uses
only the active theme.

## `src/lib/init_subsystems/init_store.c`

### [`fileExists`](../../src/lib/init_subsystems/init_store.c#L34)

Opening the file tests readability under the current working directory. The FILE
pointer belongs to this function, which closes it before returning the answer.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`writeDefaultSettings`](../../src/lib/init_subsystems/init_store.c#L56)

Opening with mode "w" can erase an existing file. This is why init_store checks
candidates first. The return value covers fputs but misses errors reported only
when closing.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`init_store`](../../src/lib/init_subsystems/init_store.c#L84)

The first readable file prevents a write. Parsing happens later in
initSettingsState, so even an invalid but readable file stays available for the
user to edit.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

## `src/lib/store.c`

### [`skipWhitespace`](../../src/lib/store.c#L16)

Incrementing a char pointer advances one byte. The parser can ignore indentation
without shifting the rest of the line or allocating another string.

<details>
<summary>Read the full function</summary>

```c
static char *skipWhitespace(char *text) {
	/* Dereferencing text reads one byte. Incrementing the pointer skips
	 * indentation in place. A zero byte fails both tests and ends the loop. */
	while (*text == ' ' || *text == '\t') {
		text++;
	}

	/* Return the original string tail so callers can keep editing in-place. */
	return text;
}
```

</details>

### [`trimRight`](../../src/lib/store.c#L31)

Check length before looking at length minus one. This keeps the loop inside the
array even if the entire value consists of spaces.

<details>
<summary>Read the full function</summary>

```c
static void trimRight(char *text) {
	/* strlen excludes the final zero. The last text byte is therefore at
	 * length - 1, which is safe only while length is positive. */
	int length = strlen(text);

	/* Walk backward over whitespace that should not be part of names/values. */
	while (length > 0) {
		char last = text[length - 1];
		/* The first non-whitespace byte from the right is the last one to
		 * keep. break leaves the rest of the string intact. */
		if (last != ' ' && last != '\t' && last != '\r' && last != '\n') {
			break;
		}

		/* Shorten the string by replacing the trailing byte with terminator. */
		text[length - 1] = '\0';
		length--;
	}
}
```

</details>

### [`trim`](../../src/lib/store.c#L57)

The pointer from skipWhitespace moves the start. Passing that pointer to trimRight
changes where the string ends. Both operations use the same line buffer.

<details>
<summary>Read the full function</summary>

```c
static char *trim(char *text) {
	/* start may point inside text. The caller must use this returned
	 * address because trimming does not move the first meaningful byte. */
	char *start = skipWhitespace(text);

	trimRight(start);
	return start;
}
```

</details>

### [`copyValue`](../../src/lib/store.c#L74)

A seven-byte name such as "default" needs eight bytes in a C string. The last byte
stores the zero that tells functions like strcpy where to stop.

<details>
<summary>Read the full function</summary>

```c
static int copyValue(const char *value, char *output, size_t outputSize) {
	/* Count bytes before the terminator. For example, "default" needs seven
	 * bytes of text and an eighth byte for zero. */
	size_t valueLength;

	/* The caller must provide writable space for at least the terminator. */
	if (output == NULL || outputSize == 0) {
		return 0;
	}

	/* Refuse oversized values instead of truncating settings silently. */
	valueLength = strlen(value);
	if (valueLength + 1 > outputSize) {
		/* A truncated theme name could select a different folder. Leave an
		 * empty result and report failure instead. */
		output[0] = '\0';
		return 0;
	}

	strcpy(output, value);
	/* Success means the entire string, including its terminator, was
	 * copied. */
	return 1;
}
```

</details>

### [`storeReadString`](../../src/lib/store.c#L112)

Replacing the first equals sign with a zero turns one buffer into two strings. The
value must be copied before the next fgets reuses that buffer. Each read can hold
255 bytes plus its terminator, so a longer line can be parsed in pieces.

<details>
<summary>Read the full function</summary>

```c
int storeReadString(
	const char *path,
	const char *section,
	const char *key,
	char *output,
	size_t outputSize
) {
	/* Keep the stream open for one scan. line is reused for each read.
	 * isInSection stays false until a matching header is seen. */
	FILE *file;
	char line[STORE_LINE_MAX];
	int isInSection = 0;

	/* Validate the caller-owned buffers before touching them. */
	if (path == NULL || section == NULL || key == NULL || output == NULL || outputSize == 0) {
		return 0;
	}

	/* Default to an empty result so callers never read stale output. */
	output[0] = '\0';

	/* Missing settings files are allowed; callers can keep their defaults. */
	file = fopen(path, "r");
	if (file == NULL) {
		return 0;
	}

	/* Each successful fgets fills at most one buffer. Pointers into line
	 * are valid only until the next read. A long physical line may take
	 * several reads. */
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

			/* Replace the closing bracket with a zero and skip the opening
			 * one. strcmp returns zero for equality. A header can never be
			 * a key. */
			*sectionEnd = '\0';
			isInSection = strcmp(trim(text + 1), section) == 0;
			continue;
		}

		/* Skip key/value lines until the requested section is active. */
		if (!isInSection) {
			continue;
		}

		/* Without an equals sign there is no value to copy. Continue at the
		 * next read before dereferencing the separator pointer. */
		equals = strchr(text, '=');
		if (equals == NULL) {
			continue;
		}

		/* Split key and value in-place, then compare the trimmed key. */
		*equals = '\0';
		if (strcmp(trim(text), key) == 0) {
			/* The first matching key ends the scan even if the value is too
			 * large. Save the copy result so the file can be closed before
			 * returning. */
			int copied = copyValue(trim(equals + 1), output, outputSize);
			fclose(file);
			return copied;
		}
	}

	/* EOF and read failure both end the loop without a match. Close the
	 * stream and let the caller keep its default. */
	fclose(file);
	return 0;
}
```

</details>

## `src/state/settings.c`

### [`isSafeThemeName`](../../src/state/settings.c#L31)

The theme name becomes part of a path. Checking every byte excludes directory
separators and dot components before the loader sees the name.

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

	/* Check every byte so the name remains a simple relative folder segment. */
	while (themeName[index] != '\0') {
		/* Classify this byte using four ASCII tests. One match suffices, so
		 * reject only when all four flags are false. */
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

	/* Reaching the terminator means every byte passed the name check. */
	return 1;
}
```

</details>

### [`loadSettingsFromPath`](../../src/state/settings.c#L68)

Only a successful parse and validation replace the active theme. The
local array expires on return, so the code copies its name into static storage.

<details>
<summary>Read the full function</summary>

```c
static int loadSettingsFromPath(const char *path) {
	/* Validate a temporary candidate so neither a failed read nor an unsafe
	 * name can overwrite the active choice. */
	char loadedThemeName[SETTINGS_ACTIVE_THEME_MAX];

	/* Read only the setting currently needed by app state. */
	if (!storeReadString(path, "theme", "active", loadedThemeName, sizeof(loadedThemeName))) {
		return 0;
	}

	/* Keep invalid theme names from becoming filesystem paths. */
	if (!isSafeThemeName(loadedThemeName)) {
		return 0;
	}

	/* Copy the validated name before the local buffer leaves scope. */
	strcpy(activeThemeName, loadedThemeName);
	return 1;
}
```

</details>

### [`initSettingsState`](../../src/state/settings.c#L93)

Dividing the size of the whole array by the size of one element gives the number
of candidate paths. This works here because the array itself is in scope.

<details>
<summary>Read the full function</summary>

```c
int initSettingsState(void) {
	/* Divide array storage by one element's size to bound the search even
	 * if another candidate is added. */
	int candidateCount = sizeof(settingsPathCandidates) / sizeof(settingsPathCandidates[0]);

	/* Defaults stay active if no settings file can be read. */
	strcpy(activeThemeName, DEFAULT_ACTIVE_THEME);

	/* Try the next location after a missing or malformed setting. Return
	 * immediately on the first valid name. */
	for (int index = 0; index < candidateCount; index++) {
		if (loadSettingsFromPath(settingsPathCandidates[index])) {
			return 1;
		}
	}

	/* No file loaded; callers still get safe default settings. */
	return 0;
}
```

</details>

### [`getActiveThemeName`](../../src/state/settings.c#L117)

The returned pointer refers to the same array on every call. Copy the name if it
must survive a later settings reload unchanged.

<details>
<summary>Read the full function</summary>

```c
const char *getActiveThemeName(void) {
	/* Borrow the shared name buffer. Reinitializing settings overwrites it. */
	return activeThemeName;
}
```

</details>
