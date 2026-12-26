/**
 * @file track_info.c
 * @brief Find the words and picture to show beside the selected song.
 *
 * For MUSIC/Piano/01.mp3 we can immediately show 01.mp3 as the title and
 * Piano as the album. Later the file thread may find a better title, the
 * artist and the length stored inside the file. That information is called a
 * tag. The picture comes from cover.c, which checks the song's folder.
 *
 * This code opens the MP3 separately from the sound decoder. Each open file
 * keeps its own place. Reading the title at the beginning here cannot send
 * the music back to the start.
 */
#include "track_info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Read four bytes of a tag as one length.
 *
 * Some tag versions use seven bits of each byte for a number and others use
 * all eight. Take the four bytes 0, 0, 1, 0. With seven bits per step they
 * mean 128. With eight bits they mean 256. Choosing the wrong rule would
 * land us in the middle of the next piece of text.
 *
 * @param bytes Pointer to four readable bytes.
 * @param bits Use 7 for tag sizes and v2.4 frames, 8 for v2.3 frames.
 * @return Byte count, or zero for an invalid high bit in a seven-bit group.
 */
static unsigned int read_size(const unsigned char *bytes, int bits) {
    /* Start at zero. We know the length occupies exactly four bytes, so i
     * takes the values 0 through 3. Each turn makes space for one more
     * group of bits on the right of the answer. */
    unsigned int value = 0;
    for (int i = 0; i < 4; ++i) {
        /* This validation applies only to seven-bit groups. An eight-bit
         * frame length can legitimately contain 0x80. */
        if (bits == 7 && bytes[i] > 127) return 0;
        /* The shift multiplies value by 128 or 256. The vertical bar puts
         * the new byte into the space the shift just cleared. */
        value = (value << bits) | bytes[i];
    }
    /* The complete value is a byte count. The frame reader treats zero as
     * the end of usable data. */
    return value;
}

/**
 * @brief Look for the title, artist, album and playing time near the start
 *        of an MP3.
 *
 * An ID3 tag is a group of small records called frames. Here a frame means a
 * named piece of information, such as the title. Each starts with a ten-byte
 * header that tells us its name and how much data follows.
 *
 * Imagine reading a title with five bytes of data. If its header starts at
 * byte 10, the data begins at 20 and the next header begins at 25. Follow
 * pos through the loop to see those two moves. We move past a frame even if
 * we cannot display its contents, so the following artist or album can still
 * be read.
 *
 * @param[in,out] info Selected track whose fallback labels can be replaced.
 * @param file File positioned at the start. The caller closes it.
 */
static void read_tags(TrackInfo *info, FILE *file) {
    /* Keep just the first 4,096 bytes in reusable memory. A field that
     * starts farther into a large tag will be missing here. The audio
     * decoder can still skip the entire tag to reach the music. */
    static unsigned char tag[4096];
    /* Only the bytes returned by fread belong to this track. Require a full
     * header, ID3 signature and supported major version before indexing it. */
    size_t bytes = fread(tag, 1, sizeof(tag), file);
    /* Test the length first. A short read must never reach the version byte
     * at tag[3]. Only ID3v2.3 and v2.4 use the frame layouts below. */
    if (bytes < 10 || memcmp(tag, "ID3", 3) || (tag[3] != 3 && tag[3] != 4)) return;
    /* The mask 0xc0 picks out the two top bits of the tag's flags. Either
     * flag changes the way we would have to read the tag. Keep the
     * filename as the title instead of guessing where a field begins. */
    if (tag[5] & 0xc0) return;
    /* end is the first byte outside the tag. Clamp it to the bytes actually
     * read so a large tag cannot expose stale scratch data. */
    size_t end = 10 + read_size(tag + 6, 7);
    /* Clamp to this read. Bytes beyond it can still hold the previous
     * track's tag because the scratch array is static. */
    if (end > bytes) end = bytes;
    /* pos starts after the ten-byte tag header. There is no increment in
     * the for statement because each frame has a different byte length.
     * Stop when another complete frame header cannot fit. */
    for (size_t pos = 10; pos + 10 <= end;) {
        /* frame points at this field's four-letter name. The next four
         * bytes hold the length. Version 4 gives us seven useful bits per
         * byte and version 3 gives us eight. Move pos past all ten header
         * bytes. */
        const unsigned char *frame = tag + pos;
        unsigned int size = read_size(frame + 4, tag[3] == 4 ? 7 : 8);
        pos += 10;
        /* A size of zero can mark unused space. A size larger than the
         * bytes remaining means we do not have the complete field. Stop
         * here in either case to avoid reading outside the array. */
        if (!size || size > end - pos) break;
        /* Keep data pointing at the field while moving pos on to the next
         * header. A continue below jumps straight back to the loop test.
         * Without this move we could read the same unsupported field
         * forever. */
        const unsigned char *data = tag + pos;
        pos += size;
        /* We need at least an encoding byte and one character. Skip
         * special frame formats and text in unsupported encodings. The
         * size test comes before data[0] so C never reads a missing byte.
         * Values 0 and 3 indicate Latin-1 and UTF-8. */
        if (frame[9] || size < 2 || (data[0] != 0 && data[0] != 3)) continue;
        /* text is temporary space for this one field. n counts how many
         * bytes have already been placed in it. Keep one place for the
         * zero that ends a C string. */
        char text[96];
        unsigned int n = 0;
        /* n counts accepted characters. The source starts one byte later
         * because data[0] describes the encoding. Stop at the terminator
         * or either limit. */
        while (n + 1 < size && n + 1 < sizeof(text) && data[n + 1]) {
            /* Keep bytes 32 through 126, the printable ASCII range. Show
             * a question mark for any other byte. A single accented
             * letter stored in several bytes may therefore show up as
             * several question marks. The ++ moves to the next output
             * position after writing this one. */
            unsigned char ch = data[n + 1];
            text[n++] = ch >= 32 && ch < 127 ? ch : '?';
        }
        /* Reserve the last byte for a terminator. Each destination in
         * TrackInfo has the same 96-byte capacity as this scratch string. */
        text[n] = 0;
        /* Empty fields preserve defaults. Compare exactly four bytes
         * because these frame IDs have no C string terminator. */
        if (!n) continue;
        /* TIT2 means song title. memcmp returns zero when the four bytes
         * match, so ! turns a match into true. We use four bytes exactly
         * because no zero separates the name from its length. */
        if (!memcmp(frame, "TIT2", 4)) strcpy(info->title, text);
        /* TPE1 names the performing artist. */
        else if (!memcmp(frame, "TPE1", 4)) strcpy(info->artist, text);
        /* TALB supplies an album label in place of the folder name. */
        else if (!memcmp(frame, "TALB", 4)) strcpy(info->album, text);
        /* TLEN stores milliseconds as decimal text. The demo's 94200
         * becomes 94 whole seconds, displayed as 01:34. */
        else if (!memcmp(frame, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}

/**
 * @brief Show a useful name immediately, even before opening the MP3.
 *
 * Erase the previous song's details first. Otherwise a song without an
 * artist could appear to be by the previous singer. Looking for the last
 * slash gives us both a short title and a folder name without reading the
 * Memory Stick.
 *
 * @param[out] info Track to clear before filling in the two labels.
 * @param folder Directory supplying the default album name.
 * @param path Full path supplying the default title.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Install fallback strings before opening the file. A failed read
     * must never leave the old song's artist, duration or cover visible. */
    memset(info, 0, sizeof(*info));
    /* strrchr finds the last slash. For Piano/01.mp3, name points at the
     * slash and name + 1 points at the digit 0 at the start of 01.mp3. If
     * there is no slash, the question mark selects the original path
     * instead. */
    const char *name = strrchr(path, '/');
    snprintf(info->title, sizeof(info->title), "%s", name ? name + 1 : path);
    const char *album = strrchr(folder, '/');
    snprintf(info->album, sizeof(info->album), "%s", album ? album + 1 : folder);
}

/**
 * @brief Read the song's details and try to find a picture beside it.
 *
 * A playable MP3 can have no tag, no picture or both. Begin with the same
 * labels the screen can already show. Read any useful text, close this copy
 * of the song and then look for artwork. Only failure to open the MP3 makes
 * the function return zero.
 *
 * @param[out] info Place for the answer. It receives usable labels even on
 *        failure.
 * @param folder Directory to search for the cover and use as the album name.
 * @param path Full path to the MP3, including its filename.
 * @param cancelled Address of the number main sets to 1 when it no longer
 *        needs this song.
 * @return 1 when the file opened, 0 for fallback text only.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled) {
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    /* A NULL handle cannot be read or closed. Return zero to the startup
     * probe with the path-based defaults intact. */
    if (!file) return 0;
    read_tags(info, file);
    fclose(file);
    /* A new selection can arrive during tag parsing. Pass the same
     * cancellation word into the decoder so it can also stop between
     * rows. Main discards the entire result when that flag is set. */
    info->cover = cover_load(folder, cancelled);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
