#pragma once

#include <stddef.h>

/*
 * Maximum line length accepted by the simple INI reader.
 *
 * Settings should stay tiny and human-readable, so long lines are treated as
 * malformed instead of adding a heavier parser.
 */
#define STORE_LINE_MAX 256

/*
 * Reads one string value from an INI-style settings file.
 *
 * The parser supports sections like [theme] and simple key=value pairs. Empty
 * lines and lines starting with # or ; are ignored. Returns 1 when the value is
 * found and copied into output, otherwise returns 0.
 */
int storeReadString(
	const char *path,
	const char *section,
	const char *key,
	char *output,
	size_t outputSize
);
