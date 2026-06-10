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
	while (*text == ' ' || *text == '\t') {
		text++;
	}

	return text;
}

/*
 * Removes trailing spaces, tabs, carriage returns, and newlines in-place.
 */
static void trimRight(char *text) {
	int length = strlen(text);

	while (length > 0) {
		char last = text[length - 1];
		if (last != ' ' && last != '\t' && last != '\r' && last != '\n') {
			break;
		}

		text[length - 1] = '\0';
		length--;
	}
}

/*
 * Trims both sides of a mutable string and returns the first meaningful byte.
 */
static char *trim(char *text) {
	char *start = skipWhitespace(text);

	trimRight(start);
	return start;
}

/*
 * Copies a parsed value into the caller's buffer only when it fits.
 */
static int copyValue(const char *value, char *output, size_t outputSize) {
	size_t valueLength;

	if (output == NULL || outputSize == 0) {
		return 0;
	}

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

	if (path == NULL || section == NULL || key == NULL || output == NULL || outputSize == 0) {
		return 0;
	}

	output[0] = '\0';

	file = fopen(path, "r");
	if (file == NULL) {
		return 0;
	}

	while (fgets(line, sizeof(line), file) != NULL) {
		char *text = trim(line);
		char *equals;

		if (text[0] == '\0' || text[0] == '#' || text[0] == ';') {
			continue;
		}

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

		if (!isInSection) {
			continue;
		}

		equals = strchr(text, '=');
		if (equals == NULL) {
			continue;
		}

		*equals = '\0';
		if (strcmp(trim(text), key) == 0) {
			int copied = copyValue(trim(equals + 1), output, outputSize);
			fclose(file);
			return copied;
		}
	}

	fclose(file);
	return 0;
}
