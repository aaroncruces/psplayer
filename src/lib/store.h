/**
 * @file
 * @brief Read one INI value with a fixed line buffer. The caller owns the
 *        result and the reader closes its file before returning.
 */
#pragma once

#include <stddef.h>

/** Bytes per fgets buffer, including the terminator. Keep each INI line
 *  within 255 bytes including its newline. Longer lines can be split and
 *  interpreted as separate chunks. */
#define STORE_LINE_MAX 256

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
);
