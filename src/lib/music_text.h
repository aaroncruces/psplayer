/**
 * @file music_text.h
 * @brief Show the same Japanese title from a PSP filename and an MP3 tag.
 *
 * To show 勇者 in Browse, pass the original name to music_filename().
 * It puts a display copy in the caller's buffer. Keep the original bytes
 * for opening the file. The file worker also uses music_put() when a tag
 * gives it one Unicode number at a time. Both paths produce UTF-8, where
 * 勇 takes three bytes even though it occupies two small letters on screen.
 *
 * On the worker, call music_font_prepare() as names arrive. Main calls
 * music_font_publish() after the reply. A Latin-only collection needs
 * no lasting font storage. The installation check uses a small scratch buffer.
 *
 * Main uses music_next() to read those numbers and music_bitmap() to
 * locate their dots. The tables are read-only and available until exit.
 * Missing pictures are drawn as question marks. No caller needs to
 * allocate a font or open a file while drawing.
 */
#ifndef MUSIC_TEXT_H
#define MUSIC_TEXT_H

#include <stddef.h>

/**
 * @brief Check the Japanese pack on the worker without installing it.
 *
 * Call during startup and again during Force rebuild cache. For a Latin
 * library even a full verification discards the drawing rows as it goes.
 * @param force One to reread both tables despite a matching cache stamp.
 * @return One if usable, zero if missing, damaged or the wrong format.
 */
int music_font_check(int force);

/**
 * @brief Ask the file worker to prepare Japanese text only if this name needs it.
 *
 * Call while collecting display names or decoding tags. A plain album
 * needs no extra file. Stop checking the remaining rows after an attempt,
 * even if the font is missing. Never call from a drawing function.
 *
 * @param name Borrowed zero-terminated UTF-8 label or PSP filename.
 * @return One when a load has already been attempted, zero to check another name.
 */
int music_font_prepare(const char *name);

/**
 * @brief Accept a worker's complete font before measuring any new labels.
 *
 * Call from main after FILE_DONE and before issuing another job. The
 * accepted table lives until exit. A missing or damaged file leaves
 * playback and ordinary text available with question marks for kanji.
 */
void music_font_publish(void);

/**
 * @brief Append one complete character, leaving room for a final zero.
 *
 * The caller owns the buffer and writes the final zero after the last
 * successful append. With three spaces left, a three-byte letter must wait.
 *
 * @param out First unused byte in the caller's label.
 * @param space Remaining bytes including the eventual terminator.
 * @param code Unicode number. Unsupported planes and controls become '?'.
 * @return Bytes written, or zero if the character would not fit.
 */
size_t music_put(char *out, size_t space, unsigned int code);

/**
 * @brief Read one UTF-8 character without crossing a field boundary.
 *
 * Start with a byte position of zero. Each call consumes at least one
 * byte, including on bad data, so a damaged label cannot stall a loop.
 *
 * @param text Borrowed byte array with at least size bytes.
 * @param size Exclusive end, excluding the final zero for display strings.
 * @param pos Offset of an available byte, advanced past the character.
 * @return Unicode number or a negative value on malformed input.
 */
int music_next(const char *text, size_t size, size_t *pos);

/**
 * @brief Copy a file or folder name for display without changing its path.
 *
 * Pass just the stem to hide .mp3 or all the bytes for Song information.
 * The result always ends at a character boundary, even in a small buffer.
 *
 * @param out Caller-owned destination, separate from the source.
 * @param capacity Available bytes including the zero, at least one.
 * @param name Borrowed filename or path.
 * @param size Bytes to use before the terminator or extension.
 */
void music_filename(char *out, size_t capacity, const char *name, size_t size);

/**
 * @brief Count the whole characters fitting a line, in source bytes.
 *
 * For a budget of three small letters, A勇 fits exactly. Advance the
 * source four bytes to continue on the next line. No storage is borrowed
 * beyond this call.
 *
 * @param text UTF-8 label or an existing single-byte dictionary value.
 * @param cells Available width in seven-pixel steps.
 * @return Safe byte count for copying the visible prefix.
 */
size_t music_prefix(const char *text, int cells);

/**
 * @brief Find the fourteen dot rows of one Japanese letter.
 *
 * The graphics code copies these dots into a free slot before drawing.
 * No slot is needed for a missing letter because the small font has '?'.
 *
 * @param code Unicode number obtained from music_next().
 * @return Read-only rows valid until exit, or NULL if there is no picture.
 */
const unsigned short *music_bitmap(unsigned int code);

#endif
