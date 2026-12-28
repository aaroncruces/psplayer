/**
 * @file store.c
 * @brief Look up one named setting in a text file.
 *
 * For the line active = blue under [theme] we want the word blue.
 * storeReadString() reads one line at a time, remembers which section it is
 * in and looks for the word active on the left of the equals sign. A
 * matching word in a different section is ignored. The same reader takes
 * path=ms0:/MUSIC/A=B/Song.mp3 from [session]. Only the first equals
 * sign separates the key, so the album name survives intact.
 *
 * The small helpers below remove spaces and split a line without making a
 * copy for each word. They all work on the same temporary array of
 * characters. Before the next read replaces that array, copy the answer into
 * the caller's memory. The settings code opens and closes the file so it
 * can distinguish a missing file from one with a missing key.
 */
#include "store.h"

#include <stdio.h>
#include <string.h>

/**
 * @brief Find the first character after any spaces or tabs.
 *
 * For a line starting with two spaces and the word active, start at the
 * first space. Advancing the pointer twice reaches the letter a. The two
 * spaces are still in the array. Returning the new address makes the next
 * reader start after them.
 *
 * @param text Start of the line to read, ending with a zero byte.
 * @return A pointer into text, possibly to its terminating zero.
 */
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

/**
 * @brief Remove spaces, tabs and line endings from the end of a string.
 *
 * Reading a line from a file can bring the newline along with it. Starting
 * at the last character lets us remove that newline and any spaces
 * immediately before it. Stop at the first ordinary character so a space in
 * the middle of a name is left alone.
 *
 * @param text Line to shorten. The function changes the original characters.
 */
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

/**
 * @brief Find the useful text between the blanks at both ends of a line.
 *
 * Two different things happen to the same array. We step over the spaces at
 * the front and write an earlier end marker at the back. For the line "
 * blue  " the returned pointer starts at b and the new zero byte follows e.
 * Use the returned address to see just "blue".
 *
 * @param text Start of the text to trim within the writable line.
 * @return The first useful character's address, valid until the next read.
 */
static char *trim(char *text) {
	/* start may point inside text. The caller must use this returned
	 * address because trimming does not move the first meaningful byte. */
	char *start = skipWhitespace(text);

	trimRight(start);
	/* start still points into the original line. Read it before that array
	 * gets reused. */
	return start;
}

/**
 * @brief Find a key inside the requested section and copy its value.
 *
 * Think of isInSection as the answer to "are we reading [theme] right now?"
 * Each header changes that answer. While it is true we look for an equals
 * sign on each ordinary line.
 *
 * For active=blue, replacing the equals sign with a zero turns the first
 * part of the array into the string active. The address one place past that
 * zero is the start of blue. We can compare one and copy the other without
 * allocating a separate array for each half.
 *
 * @param file Open file to read from its current position. The caller closes it.
 * @param section Section name without brackets.
 * @param key Name to the left of the equals sign.
 * @param output Array where we can write the answer and its final zero.
 * @param outputSize Capacity in bytes including the final zero.
 * @return 1 if copied, 0 for invalid arguments, a read error, a missing key
 *         or insufficient space. With valid arguments a failed search leaves
 *         an empty string.
 */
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
