/**
 * @file
 * @brief Read one INI value with a fixed line buffer. The caller owns the
 *        result and the reader closes its file before returning.
 */
#include "store.h"

#include <stdio.h>
#include <string.h>

/**
 * @brief Walk past leading spaces and tabs without moving the bytes.
 * @param text Non-null, terminated line in the parser buffer.
 * @return A pointer into text, possibly to its terminating zero.
 */
static char *skipWhitespace(char *text) {
	/* Dereferencing text reads one byte. Incrementing the pointer skips
	 * indentation in place. A zero byte fails both tests and ends the loop. */
	while (*text == ' ' || *text == '\t') {
		text++;
	}

	/* Return the original string tail so callers can keep editing in-place. */
	return text;
}

/**
 * @brief Replace trailing spaces, tabs and line endings with zero bytes.
 * @param text Writable, terminated string, shortened in place.
 */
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

/**
 * @brief Skip indentation and terminate the value at its last meaningful
 *        byte.
 * @param text Writable, terminated line or substring.
 * @return A borrowed slice that expires when the line buffer is reused.
 */
static char *trim(char *text) {
	/* start may point inside text. The caller must use this returned
	 * address because trimming does not move the first meaningful byte. */
	char *start = skipWhitespace(text);

	trimRight(start);
	return start;
}

/**
 * @brief Copy the entire value, clearing a writable destination if it is too
 *        small.
 * @param value Terminated substring of the current line.
 * @param output Caller-owned destination for a terminated string.
 * @param outputSize Capacity in bytes including the final zero.
 * @return 1 on success, 0 for missing or insufficient storage.
 */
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

/**
 * @brief Read the first matching key in an INI section. Names are case
 *        sensitive. Blank lines and lines starting with # or a semicolon are
 *        ignored.
 * @param path Borrowed, zero-terminated settings file path.
 * @param section Section name without brackets.
 * @param key Name to the left of the equals sign.
 * @param output Caller-owned destination for a terminated string.
 * @param outputSize Capacity in bytes including the final zero.
 * @return 1 if copied, 0 for invalid arguments, an unreadable file, a missing
 *         key or insufficient space. With valid arguments a failed read
 *         leaves an empty string.
 */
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
