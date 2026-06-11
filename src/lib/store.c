#include "store.h"

#include <stdio.h>
#include <string.h>

/*
 * Moves a pointer past spaces and tabs.
 *
 * INI files are edited by hand, so allowing whitespace around names and values
 * keeps the file forgiving without complicating the parser.
 */
static char *skipWhitespace(char *text) {
	/* Advance until the first non-space indentation character. */
	while (*text == ' ' || *text == '\t') {
		text++;
	}

	/* Return the original string tail so callers can keep editing in-place. */
	return text;
}

/*
 * Removes trailing spaces, tabs, carriage returns, and newlines in-place.
 */
static void trimRight(char *text) {
	int length = strlen(text);

	/* Walk backward over whitespace that should not be part of names/values. */
	while (length > 0) {
		char last = text[length - 1];
		if (last != ' ' && last != '\t' && last != '\r' && last != '\n') {
			break;
		}

		/* Shorten the string by replacing the trailing byte with terminator. */
		text[length - 1] = '\0';
		length--;
	}
}

/*
 * Trims both sides of a mutable string and returns the first meaningful byte.
 */
static char *trim(char *text) {
	/* First skip leading whitespace, then clean the new string tail. */
	char *start = skipWhitespace(text);

	trimRight(start);
	return start;
}

/*
 * Copies a parsed value into the caller's buffer only when it fits.
 */
static int copyValue(const char *value, char *output, size_t outputSize) {
	size_t valueLength;

	/* The caller must provide writable space for at least the terminator. */
	if (output == NULL || outputSize == 0) {
		return 0;
	}

	/* Refuse oversized values instead of truncating settings silently. */
	valueLength = strlen(value);
	if (valueLength + 1 > outputSize) {
		output[0] = '\0';
		return 0;
	}

	strcpy(output, value);
	return 1;
}

/*
 * Reads one section/key pair from a small INI file.
 */
int storeReadString(
	const char *path,
	const char *section,
	const char *key,
	char *output,
	size_t outputSize
) {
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

	/* Parse the file one line at a time with a deliberately small INI grammar. */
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
			if (sectionEnd == NULL) {
				isInSection = 0;
				continue;
			}

			*sectionEnd = '\0';
			isInSection = strcmp(trim(text + 1), section) == 0;
			continue;
		}

		/* Skip key/value lines until the requested section is active. */
		if (!isInSection) {
			continue;
		}

		/* Only key=value lines participate in this tiny parser. */
		equals = strchr(text, '=');
		if (equals == NULL) {
			continue;
		}

		/* Split key and value in-place, then compare the trimmed key. */
		*equals = '\0';
		if (strcmp(trim(text), key) == 0) {
			int copied = copyValue(trim(equals + 1), output, outputSize);
			fclose(file);
			return copied;
		}
	}

	/* Reaching EOF without a match is not an error; the setting is absent. */
	fclose(file);
	return 0;
}
