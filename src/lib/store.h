/**
 * @file store.h
 * @brief Read a preference or the saved song path from an INI file.
 *
 * Suppose a file contains [theme] on one line and active=blue on the next.
 * Pass "theme" as the section and "active" as the key. Provide a writable
 * character array and its size. On success that array now contains "blue"
 * even after you close the file. Open it for reading before calling and
 * close it yourself on both success and failure.
 *
 * C puts a zero byte after the last character of a string. Even this
 * four-letter value needs five bytes. Check the return value before using
 * the result, especially when keeping an existing default.
 */
#pragma once

#include <stdio.h>

/** The longest music path needs 1,280 bytes including its final zero.
 * Leave 32 more for a key, equals sign, spaces and line ending. Only
 * the current lookup uses this much stack space. */
#define STORE_LINE_MAX (1280 + 32)

/**
 * @brief Find a key inside the requested section and copy its value.
 *
 * Use a real output array and pass its capacity in bytes, including the
 * final zero. The first matching key ends the search. If its value is too
 * long or no match is found, keep your default. A line must fit in STORE_LINE_MAX bytes including
 * the final zero. A broken line ends the search, so the first part of
 * a long filename can never be mistaken for the whole song.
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
);
