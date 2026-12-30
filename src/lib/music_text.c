/**
 * @file music_text.c
 * @brief Keep Japanese names readable even when the disc and tags disagree on encoding.
 *
 * The PSP reports ア as the pair 83 41. A UTF-8 tag spells it E3 82 A2.
 * Translate only the displayed name so the file worker can still open the
 * exact original path. The renderer then looks up the same drawing for both.
 * The installation check streams short batches and keeps no glyphs.
 * The first Japanese name causes the file worker to retain the external
 * font. Main publishes the checked table between jobs. Both threads can
 * then read it until exit. No drawing function needs a file handle.
 */
#include "music_text.h"
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>

/* Each unsigned short holds two bytes, as on the little-endian PSP.
 *   [Shift JIS, Unicode] x 6879   [Unicode, 14 rows] x 6879   [checksum]
 * Only the first two parts stay in memory. See scripts/pack-japanese.py. */
enum { LETTERS = 6879, PAIR = 2, PICTURE = 15 };
static const unsigned short *music_font; /* Shared after main receives DONE. */
static unsigned short *pending; /* Private to the worker until the handoff. */
static int attempted; /* A missing file costs one failed open per launch. */

/**
 * @brief Check the two character tables, optionally copying them for drawing.
 *
 * For example, 83 41 in a PSP filename should lead to the drawing of ア.
 * Each mapping sets one bit for its Unicode letter. Each drawing clears
 * the corresponding bit. With equal table lengths and no duplicates,
 * success means every name has a drawing. Sorted keys let find_letter()
 * discard half the candidates in each step of its search.
 *
 * @verbatim
 * 65,536 possible letters / 8 bits = 8,192 bytes on the worker stack
 * 64 rows x 15 words x 2 bytes     = 1,920 bytes per read at most
 * @endverbatim
 * @param file Borrowed pack at byte zero. The caller closes it.
 * @param output Space for both tables, or NULL for a streaming check.
 * @return One for matching tables, correct length and checksum.
 */
static int check_tables(FILE *file, unsigned short *output) {
    unsigned char letters[8192] = {0}; /* One bit per 16-bit Unicode number. */
    unsigned short block[64 * PICTURE]; /* A name row takes only two words. */
    unsigned int hash = 2166136261u; /* Same starting value as pack-japanese.py. */
    /* Pass zero checks the filename map. Pass one checks its drawings. */
    for (int pictures = 0; pictures <= 1; ++pictures) {
        int stride = pictures ? PICTURE : PAIR;
        unsigned int previous = 0; /* Both tables start with a nonzero key. */
        /* Read up to 64 more complete rows until this table is exhausted. */
        for (int first = 0; first < LETTERS; first += 64) {
            int count = LETTERS - first < 64 ? LETTERS - first : 64;
            size_t bytes = count * stride * sizeof(*block);
            /* A truncated final row would shift the checksum into the image. */
            if (fread(block, 1, bytes, file) != bytes) return 0;
            const unsigned char *data = (const unsigned char *)block;
            /* Mix in each byte once. Unsigned wrap matches the packer's mask. */
            for (size_t i = 0; i < bytes; ++i) hash = (hash ^ data[i]) * 16777619u;
            /* Check one row at a time, never reading beyond this batch. */
            for (int i = 0; i < count; ++i) {
                const unsigned short *row = block + i * stride;
                unsigned int code = row[pictures ? 0 : 1];
                /* A repeated key, zero or UTF-16 surrogate cannot name one glyph. */
                if (row[0] <= previous || !code || (code >= 0xd800 && code <= 0xdfff)) return 0;
                previous = row[0];
                unsigned char *slot = &letters[code / 8];
                unsigned int bit = 1u << (code % 8); /* Letter 9 uses byte 1, bit 1. */
                int mapped = (*slot & bit) != 0;
                /* Pass zero needs a free bit. Pass one needs the previously marked name. */
                if (mapped != pictures) return 0;
                *slot ^= bit; /* First visit marks the name. Second consumes it. */
                if (pictures) {
                    /* Fourteen visible dots leave the low two bits empty.
                     * A set padding bit means the source used another layout. */
                    for (int y = 1; y < PICTURE; ++y) {
                        /* The mask 3 selects both unused bits of this row. */
                        if (row[y] & 3) return 0;
                    }
                } else {
                    /* Check both bytes of each Shift JIS key before accepting it. */
                    int lead = row[0] >> 8, trail = row[0] & 255;
                    /* The gap at 0x7f is never a valid trailing byte. */
                    if (!((lead >= 0x81 && lead <= 0x9f) || (lead >= 0xe0 && lead <= 0xef)) ||
                        trail < 0x40 || trail > 0xfc || trail == 0x7f) return 0;
                }
            }
            /* Only a real music label needs the two tables after this call. */
            if (output) {
                memcpy(output, block, bytes);
                output += count * stride;
            }
        }
    }
    unsigned int expected; /* Four final bytes, with no extra data after them. */
    return fread(&expected, 1, sizeof(expected), file) == sizeof(expected) &&
           expected == hash && fgetc(file) == EOF && !ferror(file);
}

/* Both the background check and the title reader inspect this same file. */
#define FONT_PATH "language/fonts/shinonome14.bin"

/**
 * @brief Inspect the installed pack without keeping a second copy in RAM.
 *
 * The worker checks the first installation and repeats that work after
 * an edit or explicit rebuild. An unchanged launch can reuse a successful
 * check. A real title still verifies every byte before using the font.
 * @param force One to ignore a previous check even if size and time match.
 * @return One for a valid pack, zero if Settings should name this file.
 */
int music_font_check(int force) {
    struct stat info;
    /* A wrong size cannot contain both tables and the four-byte trailer. */
    if (stat(FONT_PATH, &info) || info.st_size != LETTERS * (PAIR + PICTURE) * 2 + 4) return 0;
    /* Version one identifies these rules. The last two words remember
     * the modification time and the packer's checksum for this copy. */
    unsigned int key[] = {1, (unsigned int)info.st_mtime, 0};
    FILE *font = fopen(FONT_PATH, "rb");
    /* A missing pack leaves music and the ordinary text font available. */
    if (!font) return 0;
    int stamped = !fseek(font, -4, SEEK_END) && fread(&key[2], 4, 1, font) == 1;
    unsigned int saved[3]; /* A short stamp must never qualify as a hit. */
    FILE *file = !force && stamped ? fopen("cache/font.key", "rb") : NULL;
    /* If caching is unavailable, the streaming check below is sufficient. */
    if (file) {
        int hit = fread(saved, 1, sizeof(saved), file) == sizeof(saved) &&
                  !memcmp(key, saved, sizeof(key)) && fgetc(file) == EOF && !ferror(file);
        fclose(file);
        /* A matching recorded check avoids reading 228 KiB on a warm start. */
        if (hit) {
            fclose(font);
            return 1;
        }
    }
    rewind(font);
    int valid = check_tables(font, NULL);
    fclose(font);
    /* A failed check invalidates any earlier success, even with the same date. */
    if (!valid) {
        remove("cache/font.key");
        return 0;
    }
    /* The library normally creates cache first. A read-only card simply
     * repeats the inspection next time. Never write into the font itself. */
    if (stamped && (file = fopen("cache/font.key", "wb"))) {
        fwrite(key, 1, sizeof(key), file);
        fclose(file);
    }
    return 1; /* Only the source's validity matters to the listener. */
}

/**
 * @brief Borrow heap space for the Japanese tables only when music needs them.
 *
 * The worker opens one known file beside the executable. Neither the
 * track name nor the chosen menu language can supply a filename here.
 * A short copy, damaged data or a replacement with a different layout
 * leaves the caller with the ordinary question mark and no allocation.
 *
 * @return The complete player-owned tables, or NULL if loading failed.
 */
static unsigned short *read_music_font(void) {
    FILE *file = fopen(FONT_PATH, "rb");
    /* A listener who only installed the player can still play the music. */
    if (!file) return NULL;
    const size_t bytes = LETTERS * (PAIR + PICTURE) * sizeof(unsigned short);
    unsigned short *table = malloc(bytes); /* One block for both searches. */
    /* A partial table is private until every lookup and checksum has passed. */
    int valid = table && check_tables(file, table);
    fclose(file);
    /* Main may publish both tables together after this job completes. */
    if (valid) return table;
    free(table);
    /* A damaged font is optional. No title or audio request has failed. */
    return NULL;
}

/**
 * @brief Check one incoming filename or tag before its row reaches the LCD.
 *
 * For "Café" the last character is still Latin, so keep the Japanese
 * tables off the heap. For ア the PSP might report a Shift JIS pair,
 * while an ID3 tag supplies UTF-8. Recognize either spelling before
 * requesting the file. Once a request has run, later names cost no scan.
 *
 * @param name Borrowed, terminated name or decoded tag on the file worker.
 * @return One after the first load attempt, zero if more names might need checking.
 */
int music_font_prepare(const char *name) {
    /* A failed load is retried on the next launch, never on every row. */
    if (attempted) return 1;
    size_t size = strlen(name), pos = 0;
    /* Each UTF-8 read advances by at least one byte. An invalid sequence
     * switches the entire name to the same PSP interpretation as music_filename. */
    while (pos < size) {
        int code = music_next(name, size, &pos);
        /* A malformed UTF-8 name can be perfectly valid Shift JIS.
         * Look for a possible two-byte character, ignoring ordinary ASCII. */
        if (code < 0) {
            /* Recheck from the beginning. Neither byte may cross the end. */
            for (size_t i = 0; i + 1 < size; ++i) {
                unsigned char lead = name[i], trail = name[i + 1];
                /* The seven-bit DEL code is a hole in the trail ranges. */
                if (((lead >= 0x81 && lead <= 0x9f) || (lead >= 0xe0 && lead <= 0xef)) &&
                    trail >= 0x40 && trail <= 0xfc && trail != 0x7f) goto needed;
            }
            /* No pair that the Japanese filename lookup could use. */
            return 0;
        }
        /* These ranges include kana, kanji, Japanese punctuation, full-width
         * symbols and the Greek and Cyrillic letters in JIS X 0208. Skip
         * Latin text and emoji which this pack cannot supply. */
        if ((code >= 0x370 && code <= 0x4ff) || (code >= 0x2100 && code <= 0x30ff) ||
            (code >= 0x4e00 && code <= 0x9fff) || (code >= 0xff01 && code <= 0xffef)) goto needed;
    }
    /* No candidate in this label. A later row can still request the pack. */
    return 0;

needed:
    attempted = 1;
    pending = read_music_font();
    /* Drawing continues with the old table until the job signals DONE. */
    return 1;
}

/**
 * @brief Make a completed font available before showing the new album.
 *
 * Main calls this after DONE, when the file worker is idle. The renderer
 * can finish measuring and drawing an entire line with the same table.
 * Once installed, both threads borrow it until the PSP releases the
 * player heap at exit, even if a file job is still winding down.
 */
void music_font_publish(void) {
    /* Most jobs bring no font. Keep any table already used by the screen. */
    if (!pending) return;
    music_font = pending;
    pending = NULL;
}

/**
 * @brief Find a row by its first number in either sorted font table.
 *
 * Start in the middle. If the requested number is larger, none of the
 * rows up to and including the middle can match. Each comparison removes
 * half the remaining rows, even when no character exists for that number.
 *
 * @param table First number in the chosen permanent table.
 * @param stride Numbers per record, including the key.
 * @param code Shift JIS pair or Unicode number to find.
 * @return Permanent data just after the key, or NULL on a miss.
 */
static const unsigned short *find_letter(const unsigned short *table, int stride, unsigned int code) {
    /* A Shift JIS name can arrive before a font becomes available. */
    if (!table) return NULL;
    int first = 0, end = LETTERS; /* The end itself is outside the table. */
    /* Each turn narrows the remaining interval until it is empty. */
    while (first < end) {
        int middle = (first + end) / 2;
        const unsigned short *row = table + stride * middle;
        /* A match leaves either one translated number or fourteen rows. */
        if (row[0] == code) return row + 1;
        /* Discard the smaller half along with the number we just checked. */
        if (row[0] < code) first = middle + 1;
        /* A larger key rules out the middle and everything after it. */
        else end = middle;
    }
    /* The caller can still use the ordinary question mark. */
    return NULL;
}

/**
 * @brief Give the renderer a pattern for one Unicode number.
 *
 * The second table begins after all the two-number filename records.
 * A missing character leaves the original tag intact for other readers.
 *
 * @param code Number from the displayed name.
 * @return Permanent bitmap rows or NULL when unavailable.
 */
const unsigned short *music_bitmap(unsigned int code) {
    /* Avoid even forming an offset from NULL when the file is absent. */
    if (!music_font) return NULL;
    /* Skip the translation pairs. Only the second table contains dots. */
    return find_letter(music_font + LETTERS * PAIR, PICTURE, code);
}

/**
 * @brief Write one Unicode number in the common display encoding.
 *
 * UTF-8 spreads a Japanese number across three bytes. Each trailing
 * byte stores six bits. Reserve all three bytes before writing even
 * the first, so clipping cannot leave half a letter on the next line.
 *
 * @param out Borrowed write position.
 * @param space Available bytes including the eventual zero.
 * @param code Number from a tag or filename.
 * @return Number of bytes appended, zero at the buffer limit.
 */
size_t music_put(char *out, size_t space, unsigned int code) {
    /* A lone UTF-16 half, control or character above our font's range
     * needs one visible placeholder rather than an invalid byte string. */
    if (code < 32 || code == 127 || (code >= 0xd800 && code <= 0xdfff) || code > 0xffff) code = '?';
    size_t length = code < 128 ? 1 : code < 2048 ? 2 : 3;
    /* Leave one position for the caller's terminating zero. */
    if (length >= space) return 0;
    /* Fill from the right. The low six bits go into each 10xxxxxx byte.
     * A one-byte letter skips this loop entirely. */
    for (size_t i = length - 1; i > 0; --i) {
        out[i] = 0x80 | (code & 63);
        code >>= 6;
    }
    out[0] = code | (length == 3 ? 0xe0 : length == 2 ? 0xc0 : 0);
    /* The next letter begins immediately after these bytes. */
    return length;
}

/**
 * @brief Read a whole letter, even when it will need a placeholder.
 *
 * For E3 82 A2 the first byte promises two more. Recover the number by
 * shifting six places and adding each continuation's low six bits.
 * Skip a complete four-byte character as one unit when drawing it.
 *
 * @param text Source valid up to size bytes.
 * @param size End of the field in bytes.
 * @param pos In-range position, advanced by one on failure.
 * @return Unicode number or minus one for a broken sequence.
 */
int music_next(const char *text, size_t size, size_t *pos) {
    unsigned char lead = text[(*pos)++]; /* Always advance past the first byte. */
    /* ASCII carries its entire number in one byte. */
    if (lead < 128) return lead;
    /* Reject stray continuation bytes and impossible starting values. */
    if (lead < 0xc2 || lead > 0xf4) return -1;
    size_t count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
    /* A fixed-size tag read may have stopped inside this letter. */
    if (count > size - *pos) return -1;
    unsigned int code = lead & (63 >> count); /* Five, four or three payload bits. */
    /* Inspect the promised bytes before committing the new position. */
    for (size_t i = 0; i < count; ++i) {
        unsigned char part = text[*pos + i];
        /* A new start byte belongs to the next character. */
        if ((part & 0xc0) != 0x80) return -1;
        code = (code << 6) | (part & 63);
    }
    /* Reject overlong spellings, UTF-16 halves and values beyond Unicode. */
    if ((count == 2 && code < 2048) || (count == 3 && code < 65536) ||
        (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return -1;
    *pos += count;
    /* Every byte in this character now belongs to the same number. */
    return (int)code;
}

/**
 * @brief Recognize a UTF-8 filename or translate the Japanese PSP spelling.
 *
 * Check the entire name first. A Shift JIS trail byte can look like an
 * ordinary letter. Deciding separately at each byte might turn 83 41
 * into a question mark followed by A. Valid UTF-8 wins ambiguous cases.
 *
 * @param out Separate display buffer owned by the caller.
 * @param capacity Bytes including the final zero, at least one.
 * @param name Original file bytes, unchanged on return.
 * @param size Name length before the final zero or hidden suffix.
 */
void music_filename(char *out, size_t capacity, const char *name, size_t size) {
    size_t pos = 0, used = 0;
    /* Ordinary Latin filenames take the common path. Skip both
     * conversion passes when the entire label is plain ASCII. */
    while (pos < size && (unsigned char)name[pos] < 128) ++pos;
    /* The first byte past this copy is always available for zero. */
    if (pos == size) {
        size_t take = size < capacity ? size : capacity - 1;
        memcpy(out, name, take);
        out[take] = 0;
        return; /* No multi-byte characters to split. */
    }
    int utf8 = 1;
    /* Stop on the first invalid sequence. All bytes must agree on one encoding. */
    while (pos < size) {
        /* Use the PSP table for the entire name on failure. */
        if (music_next(name, size, &pos) < 0) {
            utf8 = 0;
            break;
        }
    }
    pos = 0;
    /* Translate one character per pass until the name or output space ends. */
    while (pos < size) {
        unsigned int code = (unsigned char)name[pos];
        /* UTF-8 was checked above. Ordinary digits need no table lookup. */
        if (utf8) code = music_next(name, size, &pos);
        /* Shift JIS shares ASCII and uses two bytes for full-width letters. */
        else {
            ++pos;
            /* Only legal lead bytes can consume a second filename byte. */
            if ((code >= 0x81 && code <= 0x9f) || (code >= 0xe0 && code <= 0xef)) {
                unsigned int pair = code << 8;
                /* An incomplete last pair will miss the lookup safely. */
                if (pos < size) pair |= (unsigned char)name[pos++];
                const unsigned short *letter = find_letter(music_font, PAIR, pair);
                code = letter ? *letter : '?';
            }
            /* Half-width kana are outside this first font. */
            else if (code >= 128) code = '?';
        }
        size_t added = music_put(out + used, capacity - used, code);
        /* The output must end on the last complete character. */
        if (!added) break;
        used += added;
    }
    out[used] = 0;
}

/**
 * @brief Fit a mixed line into the space before a badge or panel edge.
 *
 * A Japanese drawing spans two seven-pixel steps. Unsupported symbols
 * use the single question mark. Legacy dictionary bytes also use one.
 *
 * @param text Borrowed terminated label.
 * @param cells Remaining seven-pixel steps.
 * @return Number of source bytes to use for the complete line.
 */
size_t music_prefix(const char *text, int cells) {
    size_t size = strlen(text), pos = 0;
    /* Every accepted character consumes at least one step. */
    while (pos < size && cells > 0) {
        size_t start = pos;
        int code = music_next(text, size, &pos);
        int width = code >= 128 && music_bitmap(code) ? 2 : 1;
        /* The next line starts with the whole character that failed to fit. */
        if (width > cells) return start;
        cells -= width;
    }
    /* A short line reaches its terminator without losing any bytes. */
    return pos;
}
