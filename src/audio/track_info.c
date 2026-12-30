/**
 * @file track_info.c
 * @brief Find the words and picture to show beside the selected song.
 *
 * Song information for LP4 uses the compressed packet length. A big
 * embedded cover increases file size but cannot change the music's rate.
 *
 * For MUSIC/Piano/01.mp3 we can immediately show 01.mp3 as the title and
 * Piano as the album. Later the file thread may find a better title, the
 * artist and the length stored inside the file. That information is called a
 * tag. Read text a frame at a time so labels after large embedded pictures
 * are reachable. Keep names in UTF-8 so the screen can draw Japanese without
 * changing the file path used by the audio thread.
 * Many MP3s omit the length tag. The same small packet summary used
 * by Song information can still give Now Playing an accurate clock.
 * The picture comes from cover.c. When no folder picture works, the
 * startup worker calls mp3_front_cover() here to locate the picture in the
 * tag. The sound and label readers never need to unpack its pixels.
 *
 * For M4A, WAV, WMA, Opus, Vorbis and FLAC, read the speed, duration and list of credits.
 * The worker opens each song separately from the sound decoder. Each open file
 * keeps its own place. Reading the title at the beginning here cannot send
 * the music back to the start. When START requests details, the caller
 * lends a second record for optional text and numbers. Skip cover.c then
 * so browsing another folder leaves the visible picture alone.
 */
#include "track_info.h"
#include "lib/music_text.h"
#include "artwork.h"
#include "m4a.h"
#include "matroska.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>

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
 * @brief Convert a tag into complete UTF-8 characters for the music renderer.
 *
 * An Eve artist field can start with 01 FF FE 45 00 76 00 65 00. The
 * first byte selects UTF-16. FF FE means the low byte comes first. Read
 * 45 00 together to get E. Treating that zero as the end of the name
 * would lose the v and e. A pair of zeros really does end the name.
 *
 * @param text Destination for one screen label, used immediately by the caller.
 * @param capacity Bytes available including the final zero. At least one.
 * @param data Frame payload including the first byte that names the encoding.
 * @param size Available payload bytes, at least one.
 */
static void decode_label(char *text, size_t capacity, const unsigned char *data, size_t size) {
    /* Start empty so a broken field cannot erase the filename or folder
     * fallback. IDs 0 and 3 mean Latin-1 and UTF-8, 1 and 2 mean UTF-16. */
    text[0] = 0;
    unsigned int encoding = data[0];
    /* A new encoding needs its own rules. Never guess at the byte order. */
    if (encoding > 3) return;

    size_t pos = 1;
    int little = 0;
    /* Encoding 1 stores a two-byte order mark. Encoding 2 always puts
     * the high byte first and starts the letters right after the ID. */
    if (encoding == 1) {
        /* Without both bytes the mark cannot tell us how to read a pair. */
        if (size < 3) return;
        little = data[1] == 0xff && data[2] == 0xfe;
        /* FE FF is the only other valid order mark. */
        if (!little && !(data[1] == 0xfe && data[2] == 0xff)) return;
        pos += 2;
    }

    /* Encodings 1 and 2 use two bytes at a time. Start with zero letters. */
    size_t step = encoding == 1 || encoding == 2 ? 2 : 1;
    size_t n = 0;
    /* Consume one whole letter each turn. UTF-16 needs pairs and the
     * UTF-8 reader advances pos by however many bytes it recognized. */
    while (pos + step <= size && n + 1 < capacity) {
        unsigned int ch = data[pos];
        /* UTF-8 tags can have three bytes for one letter, such as 勇.
         * A broken sequence consumes a byte and leaves one placeholder. */
        if (encoding == 3) {
            int code = music_next((const char *)data, size, &pos);
            ch = code < 0 ? '?' : (unsigned int)code;
        } else {
            /* Latin-1 already supplies a number. UTF-16 needs its high
             * byte shifted by eight places, even at an odd file address. */
            if (step == 2) ch = little ? ch | (data[pos + 1] << 8) : (ch << 8) | data[pos + 1];
            pos += step;
            /* A second surrogate belongs to the same unsupported symbol.
             * The first one already produced a question mark. */
            if (ch >= 0xdc00 && ch <= 0xdfff) continue;
        }
        /* A tag may contain several values. Use only the first. */
        if (!ch) break;
        size_t added = music_put(text + n, capacity - n, ch);
        /* Leave a narrow tail unused instead of splitting a Japanese letter. */
        if (!added) break;
        n += added;
    }
    /* All paths that produce text leave room for this final zero. */
    text[n] = 0;
    /* Even 01.mp3 can have a Japanese title. Only the file worker
     * decodes these labels, so a first font read cannot block drawing. */
    music_font_prepare(text);
}

/**
 * @brief Find the first byte of the JPEG or PNG after an attached picture's description.
 *
 * ID3 calls an attached picture APIC. Type 3 means the front cover. A
 * description can be empty or contain text like "Sleeve". In UTF-16 an
 * ordinary letter can contain a zero byte, so test whole pairs for the end.
 * Read only a bounded prefix even when the picture itself is several MiB.
 *
 * @param file Borrowed MP3 positioned just after the frame header.
 * @param size Bytes belonging to this frame, excluding its ten-byte header.
 * @param[out] slice Filled only for an image with a supported signature.
 * @return One if the reader can try the picture, zero to skip this frame.
 */
static int picture_range(FILE *file, unsigned int size, ArtworkSlice *slice) {
    /* Leave room for a description and the first eight signature bytes.
     * [encoding][MIME][0][type][description][terminator][image ...] */
    unsigned char prefix[1024];
    size_t take = size < sizeof(prefix) ? size : sizeof(prefix);
    long start = ftell(file);
    /* Stop before indexing an incomplete header or an unknown text encoding. */
    if (start < 0 || take < 5 || fread(prefix, 1, take, file) != take || prefix[0] > 3) return 0;
    size_t i = 1; /* The MIME name is always single-byte text. */
    /* Walk to the first zero without treating the file as a trusted C string. */
    while (i < take && prefix[i]) ++i;
    /* Require a type byte and skip pictures such as the back cover (4). */
    if (i + 1 >= take || prefix[i + 1] != 3) return 0;
    i += 2;
    size_t step = prefix[0] == 1 || prefix[0] == 2 ? 2 : 1;
    /* Stop at the first complete zero character. A missing terminator
     * reaches the prefix limit without a usable start address. */
    while (i + step <= take) {
        int end = !prefix[i] && (step == 1 || !prefix[i + 1]);
        i += step;
        /* An ordinary description character leaves another to inspect. */
        if (!end) continue;
        /* Check the bytes themselves. A linked URL or unknown image must
         * never cause a download or load a converter just for its name. */
        if (i + 8 > take || (memcmp(prefix + i, "\xff\xd8\xff", 3) &&
                             memcmp(prefix + i, "\x89PNG\r\n\x1a\n", 8))) return 0;
        slice->start = start + (long)i;
        slice->bytes = size - i;
        /* The image ends at the frame boundary, before the next label. */
        return 1;
    }
    /* A description beyond our bounded prefix is unsupported. */
    return 0;
}

/**
 * @brief Look for front artwork without reading the song into RAM.
 *
 * Picture frames and text frames share the same size rules. For example,
 * 00 00 01 00 means 256 bytes in version 3 and 128 in version 4.
 * Jump to each next header by its absolute position, even after looking
 * inside a back cover. A broken length cannot send us into the music.
 *
 * @param path Borrowed name of the file to inspect on the file worker.
 * @param size Length of the entire MP3 in bytes.
 * @param cancelled Stop at the next header if the user chooses another song.
 * @param[out] slice Start and byte count for the temporary converter.
 * @return One for a supported front picture, zero for a miss or read failure.
 */
int mp3_front_cover(const char *path, unsigned long long size,
                    const atomic_uint *cancelled, ArtworkSlice *slice) {
    FILE *file = fopen(path, "rb");
    /* The song could have been removed after the directory scan. */
    if (!file) return 0;
    unsigned char header[10]; /* Both the tag and its frames begin with ten bytes. */
    int found = 0;
    /* Reject altered bytes and extended headers, just like the text reader.
     * Check the declared tag against the actual file before any seeks. */
    if (fread(header, 1, 10, file) != 10 || memcmp(header, "ID3", 3) ||
        (header[3] != 3 && header[3] != 4) || (header[5] & 0xc0)) goto close_file;
    int bits = header[3] == 4 ? 7 : 8;
    unsigned int limit = 10 + read_size(header + 6, 7);
    /* Even a valid picture signature cannot rescue a truncated tag. */
    if (limit > size) goto close_file;
    unsigned int next = 10; /* Offset of the first frame, always within a 28-bit tag plus ten. */
    /* Cap work at 128 frames. Each pass advances by one header and its
     * declared payload. Padding or an incomplete final header ends the walk. */
    for (int i = 0; i < 128 && next + 10 <= limit; ++i) {
        /* No reliable next field after a short read, a failed seek or cancellation. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed) ||
            fseek(file, next, SEEK_SET) || fread(header, 1, 10, file) != 10 || !header[0]) break;
        next += 10;
        unsigned int bytes = read_size(header + 4, bits);
        /* Subtract first so a corrupt four-byte length cannot wrap an addition. */
        if (!bytes || bytes > limit - next) break;
        next += bytes;
        /* Keep compressed, encrypted or specially encoded frames out of
         * the ordinary JPEG and PNG readers. Text needs no payload reads. */
        if (!header[9] && !memcmp(header, "APIC", 4) && picture_range(file, bytes, slice)) {
            found = 1;
            break; /* The first supported front picture owns this song. */
        }
    }
close_file:
    fclose(file);
    /* A failed probe leaves the music and its text available as usual. */
    return found;
}

/**
 * @brief Read ID3 credits and duration on MP3, OMA and standalone AAC.
 *
 * Each ID3 frame has a ten-byte header giving its name and length. Read
 * those headers in order. An embedded picture can take hundreds of KiB.
 * Seek straight past it so artist text after the picture is still reachable
 * without holding an entire tag in memory. The audio decoder uses its own
 * file handle and never sees these changes of position.
 *
 * @param[in,out] info Selected track with fallback labels already in place.
 * @param file Stream at byte zero, opened and closed by track_info_load().
 * @param extra Optional empty credits supplied only for Song information.
 * @param cancelled File worker flag set when another track takes priority.
 */
static void read_tags(TrackInfo *info, FILE *file, const atomic_uint *cancelled, SongCredits *extra) {
    /* The tag and its frame headers are both ten bytes. Keep the version
     * and remaining byte count before reusing this space for a frame. */
    unsigned char header[10];
    /* Missing tags and unsupported versions leave the initial labels alone.
     * The two high flag bits signal altered bytes or an extended header
     * that this reader does not interpret. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        (memcmp(header, "ID3", 3) && memcmp(header, "ea3", 3)) || (header[3] != 3 && header[3] != 4) ||
        (header[5] & 0xc0)) return;
    int bits = header[3] == 4 ? 7 : 8;
    unsigned int left = read_size(header + 6, 7);

    /* Only inspect complete headers. Limit the number of reads even if a
     * corrupt tag claims millions of tiny frames. Each turn consumes one
     * header and its payload, or ends the scan on a short read. */
    for (int i = 0; i < 128 && left >= sizeof(header); ++i) {
        /* A new selection makes any more file work for this song useless. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) break;
        /* Stop on a read failure or the zero padding after the last frame. */
        if (fread(header, 1, sizeof(header), file) != sizeof(header) || !header[0]) break;
        left -= sizeof(header);
        unsigned int size = read_size(header + 4, bits);
        /* Check before subtracting. A malformed length must never wrap
         * the unsigned counter around or carry us past the tag. */
        if (!size || size > left) break;
        left -= size;

        /* Frame names occupy exactly four bytes with no terminating zero.
         * Skip pictures and special formats such as compressed text. */
        char text[sizeof(info->title)];
        unsigned char data[4 * sizeof(text)];
        size_t take = 0;
        /* Four bytes per character cover the longest UTF-8 spelling.
         * Read only what could contribute to a label on the LCD. */
        int comment = extra && !memcmp(header, "COMM", 4);
        /* Ignore compressed or encrypted frames. A comment also carries
         * a language and a description before the text we want. */
        if ((header[0] == 'T' || comment) && !header[9]) {
            take = size < sizeof(data) ? size : sizeof(data);
            /* Never display text from a partial file read. */
            if (fread(data, 1, take, file) != take) break;
        }
        /* Move beyond the unread tail, including the whole picture if we
         * took zero bytes. A failed seek leaves no reliable next header. */
        if (size > take && fseek(file, (long)(size - take), SEEK_CUR)) break;
        /* Non-text frames are now behind us. Read the next header. */
        if (!take) continue;
        /* Some writers use a custom text key instead of COMM. In Latin-1
         * and UTF-8 the prefix is [encoding][comment][0]. Check all nine
         * bytes before borrowing the separator for the encoding. */
        if (extra && !memcmp(header, "TXXX", 4) && take > 9 &&
            (data[0] == 0 || data[0] == 3) && !strncasecmp((char *)data + 1, "comment", 7) && !data[8]) {
            data[8] = data[0];
            decode_label(extra->comment, sizeof(extra->comment), data + 8, take - 8);
            /* A named comment should never be mistaken for a normal title. */
            continue;
        }
        /* COMM contains encoding, three language bytes, then a terminated
         * description. For example [3][eng][0][Hi] leaves the word Hi. */
        if (comment) {
            size_t step = data[0] == 1 || data[0] == 2 ? 2 : 1;
            size_t pos = 4;
            /* Advance one complete letter until the description ends.
             * In UTF-16 both bytes must be zero to end a string. */
            while (pos + step <= take && (data[pos] || (step == 2 && data[pos + 1]))) pos += step;
            pos += step;
            /* A missing terminator or empty comment leaves the row hidden. */
            if (pos >= take) continue;
            data[pos - 1] = data[0];
            decode_label(extra->comment, sizeof(extra->comment), data + pos - 1, take - pos + 1);
            /* The next frame will have a fresh identifier and encoding. */
            continue;
        }
        decode_label(text, sizeof(text), data, take);
        /* An empty field should not erase a useful fallback. */
        if (!text[0]) continue;
        /* Keep the album artist even when a track names a guest singer.
         * Each destination has the same capacity as the decoded text. */
        if (extra) {
            /* These frame names describe credits, with two spellings for date. */
            if (!memcmp(header, "TPE2", 4)) strcpy(extra->album_artist, text);
            /* The writer need not be the performer named by TPE1. */
            else if (!memcmp(header, "TCOM", 4)) strcpy(extra->composer, text);
            /* Keep the genre string, including numeric ID3 codes. */
            else if (!memcmp(header, "TCON", 4)) strcpy(extra->genre, text);
            /* The slash in 3/12 carries the album length in songs. */
            else if (!memcmp(header, "TRCK", 4)) strcpy(extra->track, text);
            /* A disc position such as 1/2 is separate from the song. */
            else if (!memcmp(header, "TPOS", 4)) strcpy(extra->disc, text);
            /* Older tags have just a year, newer ones may have a full date. */
            else if (!memcmp(header, "TYER", 4) || !memcmp(header, "TDRC", 4)) strcpy(extra->date, text);
        }

        /* All three labels have the same capacity as text. A zero result
         * from memcmp means that all four frame-name bytes matched. */
        if (!memcmp(header, "TIT2", 4)) strcpy(info->title, text);
        /* Prefer the track artist even when the album artist came first. */
        else if (!memcmp(header, "TPE1", 4)) strcpy(info->artist, text);
        /* Some albums only name the band or album artist in TPE2. */
        else if (!memcmp(header, "TPE2", 4) && !info->artist[0]) strcpy(info->artist, text);
        /* An album name replaces the folder name on Now Playing. */
        else if (!memcmp(header, "TALB", 4)) strcpy(info->album, text);
        /* TLEN uses decimal milliseconds. 94200 means 94 whole seconds. */
        else if (!memcmp(header, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}

/**
 * @brief Read credits from a Vorbis or FLAC comment or a WAV list of labels.
 *
 * Vorbis and FLAC store a four-byte length then text such as ARTIST=Eve. WAV
 * puts the name IART before the length and stores Eve after it. In both
 * cases the size arrives low byte first. Keep only the bytes needed to
 * draw the text, giving decode_label its usual UTF-8 marker.
 *
 * @param info Selected track, with fallback labels already installed.
 * @param file Borrowed stream at the first text payload after the section header.
 * @param extra Optional empty credits supplied only for Song information.
 * @param left Bytes remaining inside that section, excluding outside padding.
 */
static void read_credits(TrackInfo *info, FILE *file, unsigned int left, SongCredits *extra) {
    /* Both WAV readers use the same RIFF credits, regardless of precision. */
    int wav = info->format == AUDIO_WAV || info->format == AUDIO_WAV_FFMPEG;
    unsigned char field[8];
    unsigned int count = 128; /* Bound work on damaged files with many tiny labels. */
    /* WAV needs a four-byte INFO signature. FLAC starts with the length
     * of the encoder's name, which is not a credit for the artist. */
    if (left < 4 || fread(field, 1, 4, file) != 4) return;
    left -= 4;
    if (wav) {
        /* LIST can describe other things, including timing cues. */
        if (memcmp(field, "INFO", 4)) return;
    } else {
        /* FLAC records the byte count before the encoder name. */
        unsigned int vendor = audio_little_word(field);
        /* Skip the vendor name and read the number of comments. Check
         * the space before subtracting to avoid an unsigned wrap. */
        if (left < 4 || vendor > left - 4 || fseek(file, vendor, SEEK_CUR) ||
            fread(field, 1, 4, file) != 4) return;
        left -= vendor + 4;
        /* Respect a short list without increasing the work limit. */
        if (audio_little_word(field) < count) count = audio_little_word(field);
    }
    /* A WAV item begins with four letters and its size. A FLAC item
     * has just the size. Consume both header and payload every turn. */
    unsigned int prefix = wav ? 8 : 4;
    for (unsigned int i = 0; i < count && left >= prefix; ++i) {
        /* No complete size means no reliable address for the next item. */
        if (fread(field, 1, prefix, file) != prefix) return;
        left -= prefix;
        unsigned int bytes = audio_little_word(field + prefix - 4);
        /* WAV rounds odd payloads up to an even number of bytes. */
        if (bytes > left || (wav && bytes == left && (bytes & 1))) return;
        unsigned int span = bytes + (wav && (bytes & 1));
        left -= span;
        /* Leave the first byte available for the encoding marker and
         * the last for a zero, even if the tag is unusually long. */
        unsigned char data[4 * sizeof(info->title) + 2];
        unsigned int take = bytes < sizeof(data) - 2 ? bytes : sizeof(data) - 2;
        /* A partial label or a failed skip makes the next size unreliable.
         * Keep the credits we have already read and stop here. */
        if (fread(data + 1, 1, take, file) != take ||
            (span > take && fseek(file, span - take, SEEK_CUR))) return;
        data[1 + take] = 0;
        /* Pair equivalent names for each format. All destination arrays
         * have the same capacity. Unknown keys leave every label intact. */
        static const char *const keys[][2] = {
            {"title=", "INAM"}, {"artist=", "IART"}, {"album=", "IPRD"},
            {"tracknumber=", "ITRK"}, {"discnumber=", "IDIS"}, {"genre=", "IGNR"},
            {"composer=", "IMUS"}, {"date=", "ICRD"}, {"comment=", "ICMT"},
            {"albumartist=", NULL}, {"album artist=", NULL}, {"description=", NULL},
            {"track=", "IPRT"} /* Some WAV writers use part number for the song position. */
        };
        /* The two columns name equivalent fields in Vorbis comments and
         * RIFF. Aliases share a destination. Only the first three entries
         * are examined while loading Now Playing. */
        char *labels[] = {info->title, info->artist, info->album,
            extra ? extra->track : NULL, extra ? extra->disc : NULL, extra ? extra->genre : NULL,
            extra ? extra->composer : NULL, extra ? extra->date : NULL, extra ? extra->comment : NULL,
            extra ? extra->album_artist : NULL, extra ? extra->album_artist : NULL, extra ? extra->comment : NULL,
            extra ? extra->track : NULL};
        size_t limit = extra ? sizeof(keys) / sizeof(keys[0]) : 3;
        /* Move down one row per attempt, stopping on a match or the last key. */
        for (size_t k = 0; k < limit; ++k) {
            const char *key = keys[k][wav];
            /* A missing WAV spelling cannot describe this field. */
            if (!key) continue;
            unsigned int offset = wav ? 0 : strlen(key);
            /* FLAC keys ignore case. WAV stores the four letters separately. */
            if (wav ? memcmp(field, key, 4) : strncasecmp((char *)data + 1, key, offset)) continue;
            /* Skip empty text so it cannot hide the fallback filename. */
            if (take > offset && data[offset + 1]) {
                /* Replace the equals sign or the spare byte with ID3's
                 * UTF-8 marker. The first actual letter stays in place. */
                data[offset] = 3;
                decode_label(labels[k], sizeof(info->title), data + offset, take - offset + 1);
            }
            /* One item can fill only one destination. */
            break;
        }
    }
}

/**
 * @brief Find the selected recording's length near the end of an Ogg file.
 *
 * Ogg stores a sample position on the last music page. At 48 kHz a count of
 * 144,000 means three seconds. Look backwards by 4 KiB at a time so
 * even a large final page fits on the file worker's stack. Browse
 * never needs this search for unselected songs.
 *
 * @param file Private file worker stream, repositioned during the search.
 * @param serial Stream number from the music identification page.
 * @return Total pairs, or zero if the last page cannot be identified.
 */
static uint64_t ogg_length(FILE *file, unsigned int serial) {
    /* The fixed header is 27 bytes. At most 255 entries describe up
     * to 255 bytes apiece, so a page cannot exceed 65,307 bytes.
     *
     * [start, end) candidates   [end, end + 26) overlap
     *  |<----- up to 4096 ---->|<-- rest of a split header -->|
     * A header beginning at end - 1 still fits in this window. */
    unsigned char window[4096 + 26];
    /* No reliable end means no safe place to start the search. */
    if (fseek(file, 0, SEEK_END)) return 0;
    long size = ftell(file);
    /* Reject a failed tell and files shorter than one page header. */
    if (size < 27) return 0;
    /* A video page may follow the music. Search up to four maximum
     * pages from the end, reading just one window at a time. A longer
     * video tail leaves the duration unknown instead of scanning it all. */
    long tail = 4 * 65307;
    long first = size > tail ? size - tail : 0;
    long end = size - 26; /* First excluded header position. */
    /* Each pass moves end to the start of the preceding window.
     * Stop once every possible final header position has been tried. */
    while (end > first) {
        long start = end - first > 4096 ? end - 4096 : first;
        size_t bytes = end - start + 26;
        /* Card removal must never turn leftover bytes into a length. */
        if (fseek(file, start, SEEK_SET) || fread(window, 1, bytes, file) != bytes) return 0;
        /* Walk candidate starts from right to left. Index zero is the
         * last check before fetching the previous window. */
        for (int i = end - start - 1; i >= 0; --i) {
            const unsigned char *h = window + i;
            /* Require an Ogg page of version zero, the end flag (4)
             * and the same recording. Skip unrelated compressed bytes. */
            if (memcmp(h, "OggS", 4) || h[4] || !(h[5] & 4) ||
                audio_little_word(h + 14) != serial) continue;
            /* Bytes 6..13 hold a low word followed by a high word.
             * The top bit marks a negative or unknown position. */
            if (h[13] & 128) return 0;
            return audio_little_word(h + 6) | ((uint64_t)audio_little_word(h + 10) << 32);
        }
        end = start;
    }
    /* A truncated recording may lack a final page. Keep the clock blank. */
    return 0;
}

/**
 * @brief Read the selected Ogg song's credits and length without a decoder.
 *
 * A video and its music have separate clocks. Use the stream number
 * from the music header for the end search, even when there are no
 * usable comments. Limit credits to complete fields in the first page
 * of the packet so a following video page cannot become part of a title.
 *
 * @param info Pending details owned by the file worker until DONE.
 * @param file Borrowed stream at the comment packet if bytes is nonzero.
 * @param extra Optional empty credits supplied only for Song information.
 * @param comments Music stream number and bytes available on this page.
 * @return Total pairs for the clock, or zero for an unavailable duration.
 */
static uint64_t ogg_details(TrackInfo *info, FILE *file, OggComments comments, SongCredits *extra) {
    /* OpusTags takes eight bytes. Vorbis uses type 3 plus six letters.
     * After either signature the FLAC comment reader can use the same
     * length-prefixed fields. Never read into a following video page. */
    unsigned char signature[8];
    int opus = info->format == AUDIO_OPUS;
    size_t prefix = opus ? 8 : 7;
    /* A missing or damaged comment leaves the filename visible. The
     * final audio page can still tell us how long the recording lasts. */
    if (comments.bytes >= prefix && fread(signature, 1, prefix, file) == prefix &&
        !memcmp(signature, opus ? "OpusTags" : "\3vorbis", prefix)) {
        read_credits(info, file, comments.bytes - prefix, extra);
    }
    /* For Opus, position 48,312 with a lead-in of 312 means exactly
     * one audible second. Guard against a missing or shorter end. */
    uint64_t end = ogg_length(file, comments.serial);
    return end > comments.skip ? end - comments.skip : 0;
}

/**
 * @brief Locate the credit list near the start of a selected WAV or FLAC.
 *
 * A picture can be much larger than a song title. Skip entire sections by
 * their declared size, reading at most 32 headers to find a comment list.
 * This runs only on selection, leaving album browsing cheap.
 *
 * @param info File worker's private result with the detected format.
 * @param extra Optional empty credits supplied only for Song information.
 * @param file Borrowed stream at byte zero, closed by track_info_load.
 */
static void find_credits(TrackInfo *info, FILE *file, SongCredits *extra) {
    /* Both WAV readers use the same RIFF credits, regardless of precision. */
    int wav = info->format == AUDIO_WAV || info->format == AUDIO_WAV_FFMPEG;
    unsigned char header[8];
    unsigned int width = wav ? 8 : 4;
    /* audio_probe already checked RIFF/WAVE or fLaC. Step over it. */
    if (fseek(file, wav ? 12 : 4, SEEK_SET)) return;
    /* Read one section at a time until sound starts, credits are found,
     * or the work limit prevents a long scan through malformed metadata. */
    for (int i = 0; i < 32; ++i) {
        /* Missing header bytes make the section length unknowable. */
        if (fread(header, 1, width, file) != width) return;
        /* FLAC writes a 24-bit size high byte first. In its first byte
         * the low seven bits name the section and bit seven means last. */
        unsigned int bytes = wav ? audio_little_word(header + 4) :
            (unsigned int)(header[1] << 16 | header[2] << 8 | header[3]);
        /* Leave room for padding in a signed PSP seek. */
        if (bytes >= INT32_MAX) return;
        /* FLAC type four and WAV LIST can carry our text. */
        if (wav ? !memcmp(header, "LIST", 4) : (header[0] & 127) == 4) {
            read_credits(info, file, bytes, extra);
            return;
        }
        /* Never search through the sound itself for text. */
        if (wav ? !memcmp(header, "data", 4) : (header[0] & 128)) return;
        /* Include any WAV pad byte before the next section header. */
        if (fseek(file, bytes + (wav && (bytes & 1)), SEEK_CUR)) return;
    }
}

/**
 * @brief Show a useful name immediately, even before opening the song.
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
    name = name ? name + 1 : path;
    /* Use display copies only. The firmware still needs the exact bytes
     * of the original Shift JIS filename when opening the song. */
    music_filename(info->title, sizeof(info->title), name, strlen(name));
    const char *album = strrchr(folder, '/');
    album = album ? album + 1 : folder;
    music_filename(info->album, sizeof(info->album), album, strlen(album));
}

/**
 * @brief Read an MP3 encoder's summary without playing the song.
 *
 * A variable-rate file can begin with a tiny packet. Multiplying that
 * packet's rate by the whole song length gives the wrong answer. Look for
 * the encoder's byte and frame counts instead. A single packet without a
 * summary only tells us the rate of that packet.
 *
 * Kotonoha at 48 kHz has 835 audio frames. Each describes 1,152
 * instants, so 835 × 1,152 / 48,000 rounds to 20 seconds. Read only
 * the tag header and the first 64 bytes of audio. The playback path
 * needs no SongProperties record or second pass through the music.
 *
 * @param file Borrowed MP3 stream, already checked by audio_probe.
 * @param info Supplies the sample clock and receives any missing duration.
 * @param extra Inspection record with file size, or NULL for Now Playing.
 */
static void mp3_properties(FILE *file, TrackInfo *info, SongProperties *extra) {
    /* One small window covers every offset below, even with a checksum.
     * [0,4) header | optional 2 bytes | 17 or 32 bytes | Xing + counts */
    unsigned char h[64];
    /* A short read leaves just the title and whatever ID3 told us. */
    if (fseek(file, 0, SEEK_SET) || fread(h, 1, 10, file) != 10) return;
    unsigned int start = 0;
    /* Skip the same tag and optional ten-byte footer as audio_probe. */
    if (!memcmp(h, "ID3", 3))
        start = 10 + read_size(h + 6, 7) + (h[3] == 4 && (h[5] & 16) ? 10 : 0);
    /* Require the first packet in full enough to inspect its counters. */
    if (fseek(file, start, SEEK_SET) || fread(h, 1, sizeof(h), file) != sizeof(h)) return;
    /* MPEG-1 Layer III uses the upper four bits of byte two as an index.
     * Zero and fifteen have no fixed rate in this table. */
    static const unsigned short rates[] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    unsigned int rate = rates[h[2] >> 4];
    unsigned int offset = 4 + (info->mono ? 17 : 32);
    /* Some writers count the checksum in their offset, others do not. */
    if (!(h[1] & 1) && memcmp(h + offset, "Xing", 4) && memcmp(h + offset, "Info", 4)) offset += 2;
    const unsigned char *summary = h + offset;
    unsigned int frames = 0, bytes = 0; /* Encoded packets and audio bytes, excluding ID3. */
    /* Info identifies constant rate. Xing allows packets of different sizes. */
    if (!memcmp(summary, "Info", 4) || !memcmp(summary, "Xing", 4)) {
        unsigned int flags = read_size(summary + 4, 8);
        /* Playback needs the count but has no bitrate field to fill. */
        if (extra) extra->mode = summary[0] == 'I' ? RATE_CONSTANT : RATE_VARIABLE;
        /* Bit zero puts a count at offset eight. Bit one adds total bytes. */
        if (flags & 1) frames = read_size(summary + 8, 8);
        /* Without the first count, bytes occupy its slot instead. */
        if (flags & 2) bytes = read_size(summary + ((flags & 1) ? 12 : 8), 8);
    } else if (!memcmp(h + 36, "VBRI", 4)) {
        /* This alternate summary uses fixed positions and reversed order. */
        if (extra) extra->mode = RATE_VARIABLE;
        bytes = read_size(h + 46, 8);
        frames = read_size(h + 50, 8);
    }
    /* The details panel already measured the file. For the clock alone,
     * check its size only when there is a count worth validating.
     * Seeking to the end reads no audio and this stream closes next. */
    unsigned int size = extra ? extra->bytes : 0;
    /* A seek failure leaves size zero and disqualifies the count below. */
    if (!extra && frames && !fseek(file, 0, SEEK_END)) {
        long end = ftell(file);
        /* Never turn a negative error into a huge unsigned file size. */
        if (end > 0) size = end;
    }
    /* Each packet yields 1,152 instants in both mono and stereo.
     * Reject totals that couldn't fit even at 32 kb/s (96 bytes per
     * frame at 48 kHz). Exclude any large ID3 artwork. Check the size
     * before subtracting so a failed size lookup cannot wrap around. */
    if (frames && size > start && frames <= (size - start) / 96) {
        uint64_t samples = (uint64_t)frames * 1152;
        /* Prefer an explicit duration over one that includes encoder padding. */
        if (!info->duration) info->duration = (samples + info->rate / 2) / info->rate;
        /* A valid byte count gives the average across different packet sizes.
         * 125 bytes per second equal one kilobit per second. */
        if (extra && extra->mode == RATE_VARIABLE && bytes && bytes <= size)
            extra->kbps = ((uint64_t)bytes * info->rate + samples * 62) / (samples * 125);
    }
    /* A missing or impossible count keeps the clock unknown. Leave
     * bitrate guesses to Song information, which has space for them. */
    if (!extra) return;
    /* Without an index, label the first packet's rate as an estimate.
     * A variable file without counts gives no dependable average. */
    if (extra->mode != RATE_VARIABLE) {
        extra->kbps = rate;
        /* For an unindexed file, neither constant nor variable is proven. */
        if (extra->mode == RATE_UNKNOWN) extra->mode = RATE_ESTIMATE;
    }
}

/**
 * @brief Record file properties without asking a decoder to produce audio.
 *
 * A 24-bit stereo WAV uses six bytes per instant. Its depth is six times
 * eight divided by two, even when output later uses only 16 bits. For a
 * compressed file omit unavailable fields instead of measuring the PSP.
 *
 * @param file Borrowed stream. Its position no longer matters to the caller.
 * @param info Song labels and source rate, possibly awaiting an MP3 length.
 * @param extra Empty numeric fields owned by the inspection request.
 * @param header Validated channel flag, sample clock and length in frames.
 * @param width Bytes across all channels in WAV, zero for compressed songs.
 * @param atrac Borrowed packet layout for a verified Sony recording, NULL otherwise.
 */
static void read_properties(FILE *file, TrackInfo *info, SongProperties *extra,
                            AudioHeader header, unsigned int width, const AtracLayout *atrac) {
    /* Seeking to the end obtains the size without reading the payload. */
    long size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    /* Preserve the size even for an unsupported or damaged sound header. */
    if (size > 0) extra->bytes = size;
    /* Without a verified header we cannot even distinguish mono from stereo. */
    if (!header.rate) return;
    /* Report the audible channels. Mono v1 stays mono while v2
     * reconstructs two channels from one core and stereo instructions. */
    if (header.mono) extra->channels = 1;
    /* The native and dedicated readers accept only mono or stereo.
     * The M4A reader and WMA probes enforce this for their fallbacks too. */
    else if (!audio_uses_ffmpeg(info->format) ||
             info->format == AUDIO_ALAC || info->format == AUDIO_WMA1 ||
             info->format == AUDIO_WMAPRO || info->format == AUDIO_WMAVOICE ||
             info->format == AUDIO_MP2 || info->format == AUDIO_WAV_FFMPEG) extra->channels = 2;
    /* MP3 has its own counters that exclude attached artwork. */
    if (info->format == AUDIO_MP3) {
        mp3_properties(file, info, extra);
        /* A file-wide average would overwrite the packet measurement. */
        return;
    }
    /* Only ATRAC3 has 1,024 pairs per packet in this family. Multiply
     * bytes by eight for bits and by ten to retain tenths of a bit/s.
     * Even 384 × 80 × 44,100 fits in an unsigned 32-bit integer. */
    if (atrac && atrac->pairs == 1024) {
        unsigned int tenths = atrac->bytes * 80 * header.rate / atrac->pairs;
        /* LP4 gives 661,500 tenths. Split into 66 whole kb/s and
         * 1500 ten-thousandths. The details panel owns both numbers. */
        extra->kbps = tenths / 10000;
        extra->kbps_fraction = tenths % 10000;
        extra->mode = RATE_CONSTANT;
        /* The estimate below would count tags and round the duration. */
        return;
    }
    /* Only PCM packets have a fixed byte count for every instant. */
    if (width) {
        extra->bits = width * 8 / extra->channels;
        extra->mode = RATE_CONSTANT;
        extra->kbps = (width * header.rate + 62) / 125;
        /* Container headers would distort this exact rate. */
        return;
    }
    /* STREAMINFO stores one less than the depth across two bytes.
     * [20] .......1 [21] 0111.... gives 16 + 7 + 1 = 24 bits. */
    if (info->format == AUDIO_FLAC) {
        unsigned char depth[2];
        /* A failed reread leaves depth unknown, without losing the tags. */
        if (!fseek(file, 20, SEEK_SET) && fread(depth, 1, 2, file) == 2)
            extra->bits = 1 + ((depth[0] & 1) << 4) + (depth[1] >> 4);
    }
    /* Estimate only for audio files. A movie can contain a much larger
     * video stream. The M4A reader already rejected multiple tracks. */
    if (info->duration && !extra->matroska && info->format != AUDIO_VORBIS &&
        info->format != AUDIO_OPUS) {
        extra->mode = RATE_ESTIMATE;
        extra->kbps = extra->bytes / 125 / info->duration;
    }
}

/**
 * @brief Read the song's details and try to find a picture beside it.
 *
 * A playable MP3 can have no tag, no picture or both. Begin with the same
 * labels the screen can already show. Read any useful text, close this copy
 * of the song and then look for artwork. Only playback requests a picture.
 * Inspection fills extra measurements before closing. Failure to open makes
 * the function return zero.
 *
 * @param[out] info Place for the answer. It receives usable labels even on
 *        failure.
 * @param folder Directory to search for the cover and use as the album name.
 * @param path Full path to the song, including its filename.
 * @param cancelled Address of the number main sets to 1 when it no longer
 *        needs this song.
 * @param extra Writable properties for inspection or NULL for playback.
 * @return 1 when the file opened, 0 for fallback text only.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled, SongProperties *extra) {
    /* A failed open must not carry over the previous song's properties. */
    if (extra) *extra = (SongProperties){0};
    SongCredits *credits = extra ? &extra->credits : NULL;
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    /* A NULL handle cannot be read or closed. Return zero to the startup
     * or inspection request with the path-based defaults intact. */
    if (!file) return 0;
    /* Read speed from the actual file. A duration of 96,000 pairs at
     * 48,000 per second is two seconds. Unknown rates must skip division. */
    info->format = audio_format(path);
    /* Matroska keeps its credits apart from the audio packets. Only
     * Ogg needs the separate comment and final-page search below. */
    int movie = info->format == AUDIO_CONTAINER && matroska_candidate(file);
    /* Only a selected track needs the text fields. Read them alongside
     * speed and duration so a single pass through the header suffices. */
    AudioTags tags = {.credits = credits};
    unsigned int width = 0; /* Bytes for one instant across all WAV channels. */
    /* A verified .aac song may become Main or LTP below. Remember its
     * wrapper now so the profile badge does not hide its ID3 credits. */
    int standalone_aac = info->format == AUDIO_ADTS;
    int tagged = movie || info->format == AUDIO_WMA || info->format == AUDIO_AAC;
    /* The file suffix cannot tell us which Sony format to draw. */
    AtracLayout layout;
    int atrac = info->format == AUDIO_AT3 || info->format == AUDIO_AT1;
    /* Browse needs the codec and speed. Here we also need to follow the
     * same stream past any video pages to its credits and last sample. */
    OggComments comments;
    int ogg = !movie && info->format == AUDIO_CONTAINER;
    AudioHeader header = atrac ? audio_atrac(file, &layout) :
                         info->format == AUDIO_AAC ? m4a_header(file, &tags, NULL, NULL) :
                         info->format == AUDIO_WMA ? audio_wma(file, &tags) :
                         movie ? matroska_header(file, &tags, NULL) :
                         ogg ? audio_ogg(file, &comments) :
                         info->format == AUDIO_WAV ? audio_wave(file, &width) :
                         audio_probe(file, info->format);
    /* Only a complete probe initializes the packet description. */
    if (header.rate && atrac) info->format = layout.format;
    /* Use the verified profile for the badge. For example, an M4A
     * carrying HE v2 must show the same stereo layout as Browse.
     * Unknown Ogg and Matroska tracks keep no badge. */
    if (movie || ogg || header.codec) info->format = header.codec;
    /* An identified Ogg stream supplies its own stream number and prefix. */
    if (ogg && header.rate) header.frames = ogg_details(info, file, comments, credits);
    /* A 44.1k Opus badge describes the recording. Its 48,000 decoded
     * pairs still last one second. Use header.rate below for the clock. */
    info->rate = audio_badge_rate(header);
    /* Next can play a song before Browse has probed its row. The
     * selected song owns its own answer even after a folder change. */
    info->mono = header.mono;
    /* Preserve zero for a missing rate. A missing count also yields zero. */
    if (header.rate) {
        /* M4A, Ogg, ATRAC and ASF durations include fractions of a second. Show 58.8 as
         * 00:59, matching the listening test and the nearest clock tick. */
        unsigned int rounding = (tagged || atrac || ogg) ? header.rate / 2 : 0;
        info->duration = (header.frames + rounding) / header.rate;
    }
    /* OMA can use lowercase ea3 in place of the ID3 signature. The other readers can look up
     * credits after audio_probe has verified their file signatures. */
    if (info->format == AUDIO_MP3 || standalone_aac ||
        (atrac && info->format != AUDIO_AT1)) {
        /* Keep the filename if we cannot rewind to the ID3 header. */
        if (!fseek(file, 0, SEEK_SET)) read_tags(info, file, cancelled, credits);
    } else if (header.rate && tagged) {
        /* Keep the filename and folder when either label is missing.
         * The artist starts empty so the screen can supply its fallback. */
        if (tags.title[0]) strcpy(info->title, tags.title);
        /* An empty artist keeps the Unknown artist label. */
        if (tags.artist[0]) strcpy(info->artist, tags.artist);
        /* Without an album tag the folder name still identifies this record. */
        if (tags.album[0]) strcpy(info->album, tags.album);
    /* Read credits only for a verified WAV or FLAC. A change of sample
     * precision affects the decoder but leaves the RIFF text intact. */
    } else if (header.rate && (info->format == AUDIO_FLAC || info->format == AUDIO_WAV ||
                               info->format == AUDIO_WAV_FFMPEG)) {
        /* Missing credits leave the existing filename and folder in place. */
        find_credits(info, file, credits);
    }
    /* The information panel can seek freely until this handle closes. */
    if (extra) {
        extra->matroska = movie;
        /* A damaged header leaves layout uninitialized. Lend its address
         * only for this call and only after a successful ATRAC probe. */
        read_properties(file, info, extra, header, width, atrac && header.rate ? &layout : NULL);
    /* For playback without TLEN, try Info, Xing or VBRI before closing.
     * Skip obsolete selections and never divide by an unknown rate. */
    } else if (info->format == AUDIO_MP3 && info->rate && !info->duration &&
               !atomic_load_explicit(cancelled, memory_order_relaxed)) {
        mp3_properties(file, info, NULL);
    }
    fclose(file);
    /* A skip during tag parsing cancels this cache read too. A miss
     * still leaves the title usable. The independent startup walk can
     * supply a folder picture or the picture belonging to this exact MP3. */
    if (!extra) info->cover = cover_load(folder, info->format == AUDIO_MP3 ? path : NULL, cancelled);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
